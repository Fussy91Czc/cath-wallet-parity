#include "embedded_miner.h"
#include "classicwork.h"
#include <QSet>
#include "randomx_mobile.h"
#include "cathnetwork.h"

#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QMutex>
#include <QRandomGenerator>
#include <QtEndian>
#include <QJsonArray>
#include <QMutexLocker>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QTimer>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <thread>
#include <vector>

#include "randomx.h"

namespace
{
constexpr int kNonceOffset = 39;

QByteArray fromHexStrict(const QString &hex, int expectedBytes = -1)
{
    if ((hex.size() % 2) != 0)
        return {};
    static const QRegularExpression re(QStringLiteral("^[0-9A-Fa-f]*$"));
    if (!re.match(hex).hasMatch())
        return {};
    const QByteArray out = QByteArray::fromHex(hex.toLatin1());
    if (expectedBytes >= 0 && out.size() != expectedBytes)
        return {};
    return out;
}

quint32 readLe32(const char *p)
{
    const auto *b = reinterpret_cast<const unsigned char *>(p);
    return quint32(b[0]) | (quint32(b[1]) << 8) | (quint32(b[2]) << 16) | (quint32(b[3]) << 24);
}

void writeLe32(char *p, quint32 value)
{
    p[0] = char(value & 0xff);
    p[1] = char((value >> 8) & 0xff);
    p[2] = char((value >> 16) & 0xff);
    p[3] = char((value >> 24) & 0xff);
}

struct MiningJob
{
    QByteArray blob;
    QByteArray seed;
    cath_classic::Work classic;
    QString jobId;
    quint64 target = 0;
    quint64 height = 0;
    bool valid = false;
};


}

class EmbeddedMiner::Impl
{
public:
    explicit Impl(EmbeddedMiner *owner)
        : q(owner)
    {
        preparation = std::make_unique<mobile_rx::Preparation>(q,
            [this](quint64 token, std::shared_ptr<mobile_rx::Resources> state, const QString &detail) {
                prepared(token, std::move(state), detail);
            },
            [this](quint64 token, int percent, const QString &text) {
                if (token != preparationToken || stopping.load()) return;
                emit q->preparationChanged(true, percent);
                emit q->status(text);
            });
        safetyTimer.setInterval(1000);
        QObject::connect(&safetyTimer, &QTimer::timeout, q, [this] { checkSafety(); });
        QObject::connect(&socket, &QTcpSocket::connected, q, [this] { onConnected(); });
        QObject::connect(&socket, &QTcpSocket::readyRead, q, [this] { onReadyRead(); });
        QObject::connect(&socket, &QTcpSocket::disconnected, q, [this] { onDisconnected(); });
        QObject::connect(&socket, &QTcpSocket::errorOccurred, q,
                         [this](QAbstractSocket::SocketError) {
            if (!stopping.load()) {
                emit q->error(QStringLiteral("V cestě ti stojí peklo. Obnovuji spojení…"));
                reconnectTimer.start();
            }
        });

        reconnectTimer.setSingleShot(true);
        reconnectTimer.setInterval(3000);
        QObject::connect(&reconnectTimer,&QTimer::timeout,q,[this]{connectPool();});
        feedbackTimer.setInterval(30000);
        QObject::connect(&feedbackTimer, &QTimer::timeout, q, [this] {
            if (!workerId.isEmpty() && socket.state() == QAbstractSocket::ConnectedState)
                sendJson({{"id",2},{"jsonrpc","2.0"},{"method","keepalived"},{"params",QJsonObject{{"id",workerId}}}});
        });
        statsTimer.setInterval(3000);
        QObject::connect(&statsTimer, &QTimer::timeout, q, [this] { publishStats(); });
    }

    ~Impl()
    {
        stop();
    }

    bool start(const QString &newHost,
               quint16 newPort,
               const QString &newLogin,
               const QString &newPassword,
               int newThreadCount,
               int newCpuLimitPercent,
               int newMobileProfile, cath_classic::Algorithm selected)
    {
        if (newHost.trimmed().isEmpty() || newPort == 0 || newLogin.trimmed().isEmpty())
            return false;

        stop();

        algorithm = selected;
        host = newHost.trimmed();
        port = newPort;
        login = newLogin.trimmed();
        password = newPassword;
        threadCount = qMax(1, newThreadCount);
        cpuLimitPercent = qBound(10, newCpuLimitPercent, 100);
        profile = mobile_rx::Profile(newMobileProfile >= 0 && newMobileProfile <= 4 ? newMobileProfile : 0);
        forceLight = false;
        activeFull = false;
        effectiveDuty = cpuLimitPercent;
        if (mobile) safetyTimer.start();
        emit q->deviceStateChanged(mobile_rx::readDeviceState().thermal);

        stopping = false;
        stopWorkers = false;
        sharePending = false;
        generation = 0;
        hashes = 0;
        accepted = 0;
        rejected = 0;
        lastHashes = 0;
        workerId.clear();
        rxBuffer.clear();
        startedEmitted = false;
        nextRequestId = 1000;

        startWorkers();
        statsElapsed.start();
        currentHashRate = 0;
        statsTimer.start();

        emit q->status(QStringLiteral("Připojuji se k poolu…"));
        connectPool();
        return true;
    }

    void stop()
    {
        const bool hadActivity = !workers.empty() ||
                                 socket.state() != QAbstractSocket::UnconnectedState ||
                                 startedEmitted;

        stopping = true;
        safetyTimer.stop();
        statsTimer.stop();
        feedbackTimer.stop();
        reconnectTimer.stop();
        invalidateJob();
        stopWorkers = true;

        if (socket.state() != QAbstractSocket::UnconnectedState)
            socket.abort();

        for (auto &worker : workers) {
            if (worker.joinable())
                worker.join();
        }
        workers.clear();

        {
            QMutexLocker locker(&jobMutex);
            job = {};
            rxState.reset();
        }

        workerId.clear();
        rxBuffer.clear();
        sharePending = false;
        startedEmitted = false;
        emit q->preparationChanged(false, 0);
        emit q->runtimeChanged({}, false, 0, 0, {});

        if (hadActivity) {
            emit q->stats(0.0, accepted.load(), rejected.load());
            emit q->stopped();
        }
    }

private:
    void connectPool()
    {
        if (stopping.load() || socket.state()!=QAbstractSocket::UnconnectedState)
            return;
        socket.connectToHost(host, port);
    }

    void onConnected()
    {
        if (stopping.load())
            return;

        emit q->status(QStringLiteral("Přihlašuji miner do poolu…"));

        if (classic()) {
            extra1.clear(); extraSize = 0; nextExtra = 0;
            difficulty = 0; lastClassicId.clear(); pendingClassic.clear();
            sendJson({{"id",1},{"method","mining.subscribe"},{"params",QJsonArray{"CATH-Wallet/" CATH_WALLET_VERSION}}});
            return;
        }
        QJsonObject params;
        params.insert(QStringLiteral("login"), login);
        params.insert(QStringLiteral("pass"), password);
        params.insert(QStringLiteral("algo"), QJsonArray{QStringLiteral("rx/0")});
        params.insert(QStringLiteral("agent"), QStringLiteral("CATH-Wallet/" CATH_WALLET_VERSION));

        QJsonObject request;
        request.insert(QStringLiteral("id"), 1);
        request.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
        request.insert(QStringLiteral("method"), QStringLiteral("login"));
        request.insert(QStringLiteral("params"), params);
        sendJson(request);
    }

    void onDisconnected()
    {
        feedbackTimer.stop();
        invalidateJob();
        workerId.clear();
        pendingClassic.clear();

        if (stopping.load())
            return;

        rxBuffer.clear();
        sharePending = false;
        pendingId = -1;
        emit q->status(QStringLiteral("V cestě ti stojí peklo. Obnovuji spojení…"));
        reconnectTimer.start();
    }

    void sendJson(const QJsonObject &object)
    {
        if (socket.state() != QAbstractSocket::ConnectedState)
            return;

        QByteArray line = QJsonDocument(object).toJson(QJsonDocument::Compact);
        line.append('\n');
        socket.write(line);
    }

    void onReadyRead()
    {
        rxBuffer += socket.readAll();
        if (rxBuffer.size()>131072) { socket.abort(); return; }

        for (;;) {
            const qsizetype nl = rxBuffer.indexOf('\n');
            if (nl < 0)
                break;

            const QByteArray line = rxBuffer.left(nl).trimmed();
            rxBuffer.remove(0, nl + 1);
            if (!line.isEmpty())
                handleMessage(line);
        }
    }

    void poolFeedback(const QJsonObject &feedback)
    {
        if (feedback.isEmpty()) return;
        const auto announce = [this](const QJsonObject &event, const QString &message, QString &previous) {
            const auto hash = event.value("hash").toString();
            const qint64 height = event.value("height").toInteger(-1);
            static const QRegularExpression hashPattern(QStringLiteral("^[0-9a-fA-F]{64}$"));
            if (height < 0 || !hashPattern.match(hash).hasMatch() || hash == previous || message.isEmpty()) return;
            previous = hash;
            emit q->notice(message, QStringLiteral("#%1").arg(height));
        };
        const auto block = feedback.value("confirmed_block").toObject();
        announce(block,block.value("message").toString().simplified().left(160),lastBlock);
        const auto holiday = feedback.value("holiday_event").toObject();
        announce(holiday,holiday.value("messages").toObject().value("cs").toString().simplified().left(160),lastHoliday);
        const QString message = feedback.value("message").toString().simplified().left(160);
        const auto receipts = feedback.value("receipts").toObject();
        const QString receiptKey = message + '|' + QString::number(receipts.value("confirmed").toInteger())
                + '|' + QString::number(receipts.value("pending").toInteger() + receipts.value("queued").toInteger());
        if (!message.isEmpty() && receiptKey != lastReceipt)
            emit q->notice(message, {});
        lastReceipt = receiptKey;
    }

    void handleMessage(const QByteArray &line)
    {
        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(line, &parseError);
        if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
            emit q->error(QStringLiteral("Pool poslal neplatnou odpověď."));
            return;
        }

        const QJsonObject root = doc.object();
        const int id = root.value(QStringLiteral("id")).toInt(-1);

        if (classic()) { handleClassic(root,id); return; }

        if (root.contains(QStringLiteral("error")) && !root.value(QStringLiteral("error")).isNull()) {


            if (id >= 1000 && id == pendingId) {
                pendingId = -1;
                sharePending = false;
                ++rejected;
                emit q->stats(currentHashRate, accepted.load(), rejected.load());
                const auto err = root.value("error");
                const QString reason = err.isObject() ? err.toObject().value("message").toString()
                        : err.isArray() ? err.toArray().at(1).toString() : err.toString();
                emit q->notice(QStringLiteral("Podíl odmítnut."),reason.simplified().left(160));
            } else {
                const auto err = root.value("error");
                const QString reason = err.isObject() ? err.toObject().value("message").toString()
                        : err.isArray() ? err.toArray().at(1).toString() : err.toString();
                emit q->notice(QStringLiteral("Pool odmítl požadavek."),reason.simplified().left(160));
            }
            return;
        }

        const QString method = root.value(QStringLiteral("method")).toString();
        if (method == QStringLiteral("job")) {
            handleJob(root.value(QStringLiteral("params")).toObject());
            return;
        }

        const QJsonObject result = root.value(QStringLiteral("result")).toObject();

        if (id == 2 && !workerId.isEmpty()) {
            poolFeedback(result.value("cath").toObject());
            return;
        }
        if (id == 1 && !result.isEmpty()) {
            workerId = result.value(QStringLiteral("id")).toString();
            if (workerId.isEmpty()) {
                emit q->error(QStringLiteral("Pool nevrátil worker ID."));
                return;
            }

            if (!startedEmitted) {
                startedEmitted = true;
                emit q->started();
            }
            emit q->status(QStringLiteral("Těžba běží"));

            feedbackTimer.start();
            poolFeedback(result.value("cath").toObject());
            handleJob(result.value(QStringLiteral("job")).toObject());
            return;
        }

        if (id >= 1000 && id == pendingId) {
            pendingId = -1;
            sharePending = false;
            if (result.value(QStringLiteral("status")).toString()==QStringLiteral("OK")) {
                ++accepted;
                emit q->notice(QStringLiteral("Podíl přijat."), QStringLiteral("#%1").arg(accepted.load()));
            } else {
                ++rejected;
                emit q->notice(QStringLiteral("Podíl odmítnut."), {});
            }
            poolFeedback(result.value("cath").toObject());
            emit q->stats(currentHashRate, accepted.load(), rejected.load());
        }
    }

    bool classic() const { return algorithm != cath_classic::Algorithm::RandomX; }

    void handleClassic(const QJsonObject &r,int id)
    {
        const auto method=r.value("method").toString();
        const auto params=r.value("params").toArray();
        const bool failed=!r.value("error").isNull() && !r.value("error").isUndefined();
        if (pendingClassic.remove(id)) {
            if (!failed && r.value("result").toBool()) {
                ++accepted;
                emit q->notice(QStringLiteral("Podíl přijat."),QString::number(accepted.load()));
            } else {
                ++rejected;
                emit q->notice(QStringLiteral("Podíl odmítnut."),r.value("error").toArray().at(1).toString().left(160));
            }
            emit q->stats(currentHashRate,accepted.load(),rejected.load());
            return;
        }
        if (failed && (id==1 || id==2)) { socket.abort(); return; }
        if (id==1) {
            const auto sub=r.value("result").toArray();
            extra1=fromHexStrict(sub.at(1).toString());
            extraSize=sub.at(2).toInt();
            if (extra1.isEmpty() || extra1.size()>32 || extraSize<1 || extraSize>8) {socket.abort();return;}
            sendJson({{"id",2},{"method","mining.authorize"},{"params",QJsonArray{login,password}}});
        } else if (id==2) {
            if (!r.value("result").toBool()) {socket.abort();return;}
            workerId=login;
            emit q->started(); emit q->status(QStringLiteral("Těžba běží"));
        } else if (method=="mining.set_difficulty") {
            difficulty=params.at(0).toDouble();
        } else if (method=="mining.notify" && !workerId.isEmpty()) {
            const QString idValue=params.at(0).toString();
            if (!idValue.isEmpty() && idValue==lastClassicId) return;
            quint64 encoded=qToBigEndian(++nextExtra);
            QByteArray extra(reinterpret_cast<const char*>(&encoded)+8-extraSize,extraSize);
            MiningJob next;
            if (!cath_classic::makeWork(params,extra1,extra,cath_classic::shareTarget(algorithm,difficulty),next.classic)) {
                invalidateJob(); emit q->error(QStringLiteral("Pool poslal neplatný mining job.")); return;
            }
            lastClassicId=idValue;
            next.jobId=idValue; next.valid=true;
            QMutexLocker lock(&jobMutex); job=std::move(next); ++generation;
        }
    }

    void classicLoop(int index)
    {
        quint64 seen=0,nonce=0;
        cath_classic::Work work;
        const bool sha = algorithm == cath_classic::Algorithm::Sha256d;
        cath_classic::Sha256dWork shaWork;
        while (!stopWorkers.load()) {
            const auto current=generation.load();
            if (current!=seen) {
                QMutexLocker lock(&jobMutex);
                work=job.valid?job.classic:cath_classic::Work{};
                seen=current; nonce=quint32(index);
                if (sha && !shaWork.prepare(work.header)) work = {};
            }
            if (work.header.isEmpty() || nonce>UINT32_MAX) {
                std::this_thread::sleep_for(std::chrono::milliseconds(30));continue;
            }
            const auto started=std::chrono::steady_clock::now();
            const int batch = sha ? 256 : 2;
            unsigned char proof[32];
            quint64 completed = 0;
            for (int k=0;k<batch && nonce<=UINT32_MAX && !stopWorkers.load() && generation.load()==seen;++k,nonce+=threadCount) {
                if (!sha) qToLittleEndian(quint32(nonce),work.header.data()+76);
                if (!(sha ? shaWork.hash(quint32(nonce), proof) : cath_classic::hash(algorithm,work.header,proof))) {
                    hashes.fetch_add(completed, std::memory_order_relaxed);
                    QMetaObject::invokeMethod(q,[this,sha]{
                        if (stopping.load()) return;
                        stop();
                        emit q->safetyStopped(sha
                            ? QStringLiteral("Výpočet SHA-256d selhal.")
                            : QStringLiteral("Výpočet Scrypt selhal (příčina není ověřena)."));
                    },Qt::QueuedConnection);
                    return;
                }
                ++completed;
                if (cath_classic::meetsTarget(proof,work.target) && queuedClassic.load()<64) {
                    ++queuedClassic;
                    const QString submitNonce=QStringLiteral("%1").arg(nonce,8,16,QChar('0'));
                    QMetaObject::invokeMethod(q,[this,seen,id=work.id,extra=work.extra,time=work.time,submitNonce]{
                        --queuedClassic;
                        if (stopping.load() || generation.load()!=seen || workerId.isEmpty() || socket.state()!=QTcpSocket::ConnectedState || pendingClassic.size()>=64) return;
                        const int request=nextRequestId++;
                        pendingClassic.insert(request);
                        sendJson({{"id",request},{"method","mining.submit"},{"params",QJsonArray{login,id,extra,time,submitNonce}}});
                    },Qt::QueuedConnection);
                }
            }
            // Avoid contention on the global counter for each fast SHA hash.
            hashes.fetch_add(completed, std::memory_order_relaxed);
            const int duty=effectiveDuty.load();
            if (duty<100) {
                auto duration=(std::chrono::steady_clock::now()-started)*(100-duty)/duty;
                auto until=std::chrono::steady_clock::now()+duration;
                while (!stopWorkers.load() && seen==generation.load() && std::chrono::steady_clock::now()<until)
                    std::this_thread::sleep_for(std::min(std::chrono::microseconds(10000),
                        std::chrono::duration_cast<std::chrono::microseconds>(until-std::chrono::steady_clock::now())));
            }
        }
    }

    void handleJob(const QJsonObject &object)
    {
        if (stopping.load()) return;
        const QString algo = object.value(QStringLiteral("algo")).toString();
        if (!algo.isEmpty() && algo != QStringLiteral("rx/0")) {
            emit q->error(QStringLiteral("Pool poslal nepodporovaný algoritmus."));
            return;
        }

        MiningJob next;
        next.blob = fromHexStrict(object.value(QStringLiteral("blob")).toString());
        next.seed = fromHexStrict(object.value(QStringLiteral("seed_hash")).toString(), 32);
        next.jobId = object.value(QStringLiteral("job_id")).toString();
        next.height = object.value(QStringLiteral("height")).toVariant().toULongLong();

        const QByteArray target = fromHexStrict(object.value(QStringLiteral("target")).toString());
        if (next.blob.size() <= kNonceOffset + 3 ||
            next.seed.toHex() != cath_mainnet::genesis ||
            (target.size() != 8 && target.size() != 4) ||
            next.jobId.isEmpty()) {
            emit q->error(QStringLiteral("Pool poslal neplatný mining job."));
            return;
        }

        next.target = target.size()==8 ? qFromLittleEndian<quint64>(target.constData())
                                       : (quint64(readLe32(target.constData())) << 32) | 0xffffffffULL;
        if (next.target == 0) {
            emit q->error(QStringLiteral("Pool poslal nulový target."));
            return;
        }

        next.valid = true;
        {
            QMutexLocker lock(&jobMutex);
            if (job.valid && job.jobId==next.jobId && job.seed==next.seed && job.blob==next.blob && job.target==next.target) return;
        }

        {
            QMutexLocker locker(&jobMutex);
            if (rxState && job.seed == next.seed) {
                job = next;
                ++generation;
                return;
            }
        }
        if (preparing && pendingJob.seed == next.seed) {
            pendingJob = next; // New block/target while the same seed is initializing.
            return;
        }
        prepareJob(next);
    }

    void prepareJob(const MiningJob &next)
    {
        invalidateJob();
        pendingJob = next;
        preparing = true;
        emit q->preparationChanged(true, 0);
        preparation->request(preparationToken, next.seed, profile,
                             threadCount, cpuLimitPercent, forceLight, mobile);
    }

    void prepared(quint64 token, std::shared_ptr<mobile_rx::Resources> state, const QString &detail)
    {
        if (token != preparationToken || stopping.load() || !pendingJob.valid || workerId.isEmpty()) return;
        preparing = false;
        emit q->preparationChanged(false, state ? 100 : 0);
        if (!state) {
            stop();
            emit q->safetyStopped(detail.isEmpty() ? QStringLiteral("Příprava RandomX selhala.") : detail);
            return;
        }
        effectiveDuty = state->selection.duty;
        activeFull = state->selection.full;
        if (mobile && !activeFull && (profile == mobile_rx::Profile::Fast || profile == mobile_rx::Profile::Turbo))
            forceLight = true;
        {
            QMutexLocker locker(&jobMutex);
            job = pendingJob;
            rxState = state;
        }
        ++generation;
        emit q->runtimeChanged(activeFull ? QStringLiteral("full") : QStringLiteral("light"),
                               state->jit, state->selection.duty, state->selection.threads, detail);
        emit q->status(QStringLiteral("Těžba běží"));
    }

    void checkSafety()
    {
        if (!mobile || stopping.load()) return;
        const auto device = mobile_rx::readDeviceState();
        emit q->deviceStateChanged(device.thermal);
        const bool rx = !classic();
        if (device.thermal >= 3 || (rx ? mobile_rx::pressure(device) : mobile_rx::classicPressure(device))) {
            const auto code = device.thermal >= 3 ? mobile_rx::Reason::Thermal
                : rx && !device.valid() ? mobile_rx::Reason::MemoryUnavailable
                : rx && !device.lowMemory && device.available >= device.threshold
                    ? mobile_rx::Reason::InsufficientMemory : mobile_rx::Reason::LowMemory;
            const QString reason = mobile_rx::reasonText(code);
            stop();
            emit q->safetyStopped(reason);
            return;
        }
        if (device.thermal >= 2 && activeFull && !preparing) {
            MiningJob next;
            { QMutexLocker locker(&jobMutex); next = job; }
            forceLight = true;
            if (next.valid) prepareJob(next);
        } else if (device.thermal >= 1) {
            const int cap = device.thermal >= 2 ? 25 : 40;
            const int old = effectiveDuty.load();
            if (old > cap) {
                effectiveDuty = cap;
                std::shared_ptr<mobile_rx::Resources> state;
                { QMutexLocker locker(&jobMutex); state = rxState; }
                if (state) emit q->runtimeChanged(activeFull ? QStringLiteral("full") : QStringLiteral("light"),
                    state->jit, cap, state->selection.threads, QStringLiteral("Výkon byl snížen kvůli teplotě."));
            }
        }
    }

    void invalidateJob()
    {
        preparation->cancel();
        ++preparationToken;
        preparing = false;
        pendingJob = {};
        {
            QMutexLocker locker(&jobMutex);
            job.valid = false;
            rxState.reset();
        }
        ++generation;
    }

    void startWorkers()
    {
        workers.reserve(size_t(threadCount));
        for (int i = 0; i < threadCount; ++i)
            workers.emplace_back([this, i] { workerLoop(i); });
    }

    void workerLoop(int index)
    {
        if (classic()) { classicLoop(index); return; }
        quint64 localGeneration = 0;
        MiningJob localJob;
        std::shared_ptr<mobile_rx::Resources> localState;
        randomx_vm *vm = nullptr;
        quint32 nonce = quint32(index);

        while (!stopWorkers.load(std::memory_order_relaxed)) {
            const quint64 currentGeneration = generation.load(std::memory_order_acquire);
            if (currentGeneration == 0 || currentGeneration != localGeneration) {
                if (vm) {
                    randomx_destroy_vm(vm);
                    vm = nullptr;
                }

                {
                    QMutexLocker locker(&jobMutex);
                    localJob = job;
                    localState = rxState;
                }

                localGeneration = currentGeneration;
                nonce = QRandomGenerator::global()->generate();

                if (!localJob.valid || !localState || index >= localState->selection.threads) {
                    localJob.valid = false;
                    std::this_thread::sleep_for(std::chrono::milliseconds(50));
                    continue;
                }

                vm = localState->createVm();
                if (!vm) {
                    localJob.valid = false;
                    QMetaObject::invokeMethod(q, [this] {
                        if (stopping.load()) return;
                        stop();
                        emit q->safetyStopped(QStringLiteral("RandomX VM se nepodařilo vytvořit."));
                    }, Qt::QueuedConnection);
                    std::this_thread::sleep_for(std::chrono::milliseconds(250));
                    continue;
                }
            }

            if (!localJob.valid || !vm) {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }

            QByteArray blob = localJob.blob;
            writeLe32(blob.data() + kNonceOffset, nonce);

            std::array<char, 32> hash {};
            const auto hashStarted = std::chrono::steady_clock::now();
            randomx_calculate_hash(vm, blob.constData(), size_t(blob.size()), hash.data());
            ++hashes;

            const int duty = effectiveDuty.load();
            if (duty < 100) {
                const auto now = std::chrono::steady_clock::now();
                const auto activeUs = std::chrono::duration_cast<std::chrono::microseconds>(
                    now - hashStarted).count();
                if (activeUs > 0) {
                    const qint64 sleepUs = (activeUs * (100 - duty)) / duty;
                    const auto until=now+std::chrono::microseconds(sleepUs);
                    while (!stopWorkers.load() && generation.load()==localGeneration && std::chrono::steady_clock::now()<until)
                        std::this_thread::sleep_for(std::min(std::chrono::microseconds(20000), std::chrono::duration_cast<std::chrono::microseconds>(until-std::chrono::steady_clock::now())));
                }
            }

            const quint64 hashHigh = qFromLittleEndian<quint64>(hash.data() + 24);

            if (generation.load(std::memory_order_acquire) != localGeneration)
                continue;

            if (hashHigh <= localJob.target && !sharePending.exchange(true)) {
                if (generation.load(std::memory_order_acquire) != localGeneration) {
                    sharePending = false;
                    continue;
                }

                const QByteArray nonceBytes(blob.constData() + kNonceOffset, 4);
                const QString nonceHex = QString::fromLatin1(nonceBytes.toHex());
                const QString hashHex = QString::fromLatin1(
                    QByteArray(hash.data(), qsizetype(hash.size())).toHex());
                const QString jobId = localJob.jobId;
                const quint64 shareGeneration = localGeneration;

                QMetaObject::invokeMethod(q, [this, shareGeneration, jobId, nonceHex, hashHex] {
                    submitShare(shareGeneration, jobId, nonceHex, hashHex);
                }, Qt::QueuedConnection);
            }

            nonce += quint32(localState->selection.threads);
        }

        if (vm)
            randomx_destroy_vm(vm);
    }

    void submitShare(quint64 shareGeneration,
                     const QString &jobId,
                     const QString &nonce,
                     const QString &hash)
    {
        if (stopping.load() ||
            workerId.isEmpty() ||
            socket.state() != QAbstractSocket::ConnectedState) {
            sharePending = false;
            return;
        }

        if (generation.load(std::memory_order_acquire) != shareGeneration) {
            sharePending = false;
            return;
        }

        {
            QMutexLocker locker(&jobMutex);
            if (!job.valid || job.jobId != jobId) {
                sharePending = false;
                return;
            }
        }

        QJsonObject params;
        params.insert(QStringLiteral("id"), workerId);
        params.insert(QStringLiteral("job_id"), jobId);
        params.insert(QStringLiteral("nonce"), nonce);
        params.insert(QStringLiteral("result"), hash);

        QJsonObject request;
        pendingId=nextRequestId++;
        request.insert(QStringLiteral("id"), pendingId);
        request.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
        request.insert(QStringLiteral("method"), QStringLiteral("submit"));
        request.insert(QStringLiteral("params"), params);
        sendJson(request);
    }

    void publishStats()
    {
        const quint64 total = hashes.load();
        const quint64 delta = total - lastHashes;
        const qint64 elapsedMs = qMax<qint64>(1, statsElapsed.restart());
        currentHashRate = (double(delta) * 1000.0) / double(elapsedMs);
        lastHashes = total;

        emit q->stats(currentHashRate, accepted.load(), rejected.load());


    }

    EmbeddedMiner *q = nullptr;

    cath_classic::Algorithm algorithm=cath_classic::Algorithm::RandomX;
    QByteArray extra1;
    QString lastClassicId;
    quint64 nextExtra=0;
    int extraSize=0;
    double difficulty=0;
    QSet<int> pendingClassic;
    std::atomic<int> queuedClassic{0};
    QString host;
    quint16 port = 0;
    QString login;
    QString password;
    int threadCount = 1;
    int cpuLimitPercent = 100;

    QTcpSocket socket;
    QByteArray rxBuffer;
    QString workerId;
    int nextRequestId = 1000;
    int pendingId = -1;

    QMutex jobMutex;
    MiningJob job;
    std::shared_ptr<mobile_rx::Resources> rxState;
    std::atomic<quint64> generation {0};

    std::vector<std::thread> workers;
    std::atomic<bool> stopWorkers {false};
    std::atomic<bool> stopping {true};
    std::atomic<quint64> hashes {0};
    std::atomic<int> accepted {0};
    std::atomic<int> rejected {0};
    std::atomic<bool> sharePending {false};

    std::unique_ptr<mobile_rx::Preparation> preparation;
    quint64 preparationToken = 0;
    MiningJob pendingJob;
    mobile_rx::Profile profile = mobile_rx::Profile::Auto;
    bool preparing = false, forceLight = false, activeFull = false;
#ifdef Q_OS_ANDROID
    const bool mobile = true;
#else
    const bool mobile = false;
#endif
    std::atomic<int> effectiveDuty {100};
    QTimer safetyTimer;
    QTimer statsTimer;
    QTimer feedbackTimer;
    QString lastBlock, lastHoliday, lastReceipt;
    QElapsedTimer statsElapsed;
    QTimer reconnectTimer;
    quint64 lastHashes = 0;
    double currentHashRate = 0.0;
    bool startedEmitted = false;
};

EmbeddedMiner::EmbeddedMiner(QObject *parent)
    : QObject(parent)
    , m_impl(std::make_unique<Impl>(this))
{
}

EmbeddedMiner::~EmbeddedMiner() = default;

bool EmbeddedMiner::start(const QString &host,
                          quint16 port,
                          const QString &login,
                          const QString &password,
                          int threadCount,
                          int cpuLimitPercent,
                          int mobileProfile, cath_classic::Algorithm algorithm)
{
    return m_impl->start(host, port, login, password, threadCount, cpuLimitPercent, mobileProfile, algorithm);
}

void EmbeddedMiner::stop()
{
    m_impl->stop();
}
