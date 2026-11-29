#include "nativewallet.h"
#include "altarcatalog.h"
#include "variablesymbol.h"
#include "cathnetwork.h"
#include "vendor/amount_format.h"
#include <QAuthenticator>
#include <QClipboard>
#include <QCoreApplication>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QSaveFile>
#include <QRegularExpression>
#include <QDateTime>
#include <algorithm>
#include <limits>
#include <QSet>
#include <QTcpServer>
#include <sodium.h>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif
#ifdef Q_OS_ANDROID
#include <QJniObject>
#endif

namespace {
void wipe(QByteArray &value) {
    if (!value.isEmpty()) sodium_memzero(value.data(), size_t(value.size()));
    value.clear();
}
QByteArray readPrivateLogin(const QString &path) {
#ifdef Q_OS_WIN
    // The native core keeps this file open with FILE_FLAG_DELETE_ON_CLOSE.
    HANDLE handle=CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()),GENERIC_READ,
        FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (handle==INVALID_HANDLE_VALUE) return {};
    QByteArray data(512,'\\0');
    DWORD received=0;
    const bool ok=ReadFile(handle,data.data(),DWORD(data.size()),&received,nullptr);
    CloseHandle(handle);
    if (!ok || received==512) return {};
    data.resize(received);
    return data;
#else
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.read(512) : QByteArray{};
#endif
}
QByteArray passwordTag(const QString &password, const QByteArray &key) {
    QByteArray pw = password.toUtf8();
    QByteArray result(crypto_auth_BYTES,'\0');
    crypto_auth(reinterpret_cast<unsigned char *>(result.data()),reinterpret_cast<const unsigned char *>(pw.constData()),
                static_cast<unsigned long long>(pw.size()),reinterpret_cast<const unsigned char *>(key.constData()));
    wipe(pw);
    return result;
}
QString amountText(qint64 amount) {
    if (amount < 0) return QStringLiteral("—");
    const QString value = QString::number(amount / 100000000) + "." + QStringLiteral("%1").arg(amount % 100000000,8,10,QChar('0'));
    return LkctAmount::formatCanonical(value,true);
}
qint64 parseAmount(const QString &text) {
    bool ok = false;
    auto canonical = LkctAmount::normalizeInput(text,&ok);
    if (!ok || canonical.size() > 28) return 0;
    auto integer = canonical.section('.',0,0);
    auto fraction = canonical.section('.',1,1).leftJustified(8,'0');
    auto value = (integer + fraction).toLongLong(&ok);
    return ok ? value : 0;
}
}

NativeWallet::NativeWallet(const QString &home,QObject *parent) : QObject(parent), dir(home) {
    if (sodium_init() < 0) qFatal("Cryptographic initialization failed");
    local.setProxy(QNetworkProxy::NoProxy);
    connect(&local,&QNetworkAccessManager::authenticationRequired,this,[this](QNetworkReply *reply,QAuthenticator *auth) {
        if (reply->url().host()=="127.0.0.1" && reply->url().port()==rpcPort && !loginPassword.isEmpty() &&
            !reply->property("supplied").toBool()) {
            reply->setProperty("supplied",true);
            auth->setUser(loginUser); auth->setPassword(loginPassword);
        }
    });
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    connect(&syncTimer, &QTimer::timeout, this, &NativeWallet::pollSync);
    secretTimer.setSingleShot(true);
    connect(&secretTimer,&QTimer::timeout,this,&NativeWallet::hideWords);
    connect(&process,&QProcess::finished,this,[this] {
        if (!session) return;
        lock();
        fail(tr("Místní jádro peněženky se ukončilo. Peněženku můžeš znovu odemknout."));
    });
}
NativeWallet::~NativeWallet() { lock(); }
qint64 NativeWallet::scannedBlocks() const
{
    return m_walletBlocks;
}
int NativeWallet::stakingHeight() const
{
    return cath_mainnet::staking_height;
}
bool NativeWallet::exists() const { return QFile::exists(dir.filePath("cath.keys")); }
QString NativeWallet::engine() const {
#ifdef Q_OS_ANDROID
    const QJniObject context=QNativeInterface::QAndroidApplication::context();
    const auto info=context.callObjectMethod("getApplicationInfo","()Landroid/content/pm/ApplicationInfo;");
    return QDir(info.getObjectField("nativeLibraryDir","Ljava/lang/String;").toString()).filePath("libcathwallet_rpc.so");
#elif defined(Q_OS_WIN)
    return QDir(QCoreApplication::applicationDirPath()).filePath("cath-wallet-rpc.exe");
#else
    return QDir(QCoreApplication::applicationDirPath()).filePath("cath-wallet-rpc");
#endif
}
void NativeWallet::finish(const QString &message) { m_busy=false; m_status=message; emit changed(); }
void NativeWallet::fail(const QString &message) { finish(message); }

void NativeWallet::start(std::function<void()> ready) {
    if (session && process.state()==QProcess::Running && !loginPassword.isEmpty()) { ready(); return; }
    if (!QFileInfo(engine()).isExecutable() || !QDir().mkpath(dir.absolutePath())) {
        fail(tr("Místní jádro CATH není dostupné.")); return;
    }
#ifndef Q_OS_WIN
    QFile::setPermissions(dir.absolutePath(),QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner);
#endif
    QTcpServer port;
    if (!bridge.start() || !port.listen(QHostAddress::LocalHost,0)) { fail(tr("Místní spojení se nepodařilo otevřít."));return; }
    rpcPort=port.serverPort();
    session=std::make_unique<QTemporaryDir>(dir.filePath(".session-XXXXXX"));
    if (!session->isValid()) { session.reset();fail(tr("Soukromou relaci nelze vytvořit."));return; }
    process.setWorkingDirectory(session->path());
    process.setProgram(engine());
    process.setArguments({"--wallet-dir",dir.absolutePath(),"--rpc-bind-ip","127.0.0.1","--rpc-bind-port",QString::number(rpcPort),
        "--daemon-address",QStringLiteral("127.0.0.1:%1").arg(bridge.serverPort()),"--rpc-ssl","disabled","--daemon-ssl","disabled",
        "--allow-mismatched-daemon-version","--log-file",QProcess::nullDevice(),"--log-level","0"});
#ifdef Q_OS_LINUX
    auto env=QProcessEnvironment::systemEnvironment();
#ifdef Q_OS_ANDROID
    const auto libs=QFileInfo(engine()).absolutePath();
#else
    const auto libs=QDir(QCoreApplication::applicationDirPath()).filePath("lib");
#endif
    auto prior=env.value("LD_LIBRARY_PATH");
    env.insert("LD_LIBRARY_PATH",prior.isEmpty()?libs:libs+":"+prior);
    process.setProcessEnvironment(env);
#endif
    port.close();
    process.start();
    auto *timer=new QTimer(this);
    timer->setInterval(100);
    const auto generation=epoch;
    connect(timer,&QTimer::timeout,this,[this,generation,ready=std::move(ready),timer,tries=0]() mutable {
        if (generation!=epoch) { timer->stop();timer->deleteLater();return; }
        const auto path=session->filePath(QStringLiteral("monero-wallet-rpc.%1.login").arg(rpcPort));
        auto data=readPrivateLogin(path).trimmed();
        auto pair=data.split(':');
        wipe(data);
        if (pair.size()!=2 || pair[0].isEmpty() || pair[1].size()<12) {
            if (++tries < 150 && process.state()!=QProcess::NotRunning) return;
            timer->stop();timer->deleteLater();lock();fail(tr("Místní jádro CATH se nepodařilo spustit."));return;
        }
        loginUser=QString::fromUtf8(pair[0]);loginPassword=QString::fromUtf8(pair[1]);wipe(pair[1]);
        timer->stop();timer->deleteLater();ready();
    });
    timer->start();
}
void NativeWallet::call(const QString &method,const QJsonObject &params,Result next,OnError onError) {
    QNetworkRequest req(QUrl(QStringLiteral("http://127.0.0.1:%1/json_rpc").arg(rpcPort)));
    req.setTransferTimeout(60000);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    req.setRawHeader("Content-Type","application/json");
    const QJsonObject message{{"jsonrpc","2.0"},{"id","book"},{"method",method},{"params",params}};
    auto *reply=local.post(req,QJsonDocument(message).toJson(QJsonDocument::Compact));
    const auto generation=epoch;
    connect(reply,&QNetworkReply::finished,this,[this,reply,generation,next=std::move(next),onError=std::move(onError)] {
        reply->deleteLater();
        if (generation!=epoch) return;
        const auto response=QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() || !response.value("result").isObject() || response.contains("error")) {
            if (onError) onError(); else fail(tr("Jádro CATH požadavek nedokončilo. Zkontroluj spojení a zkus to znovu."));
            return;
        }
        next(response.value("result").toObject());
    });
}
void NativeWallet::access(const QString &password,const QString &restoreWords) {
    if (m_busy || isOpen()) return;
    if (password.isEmpty() || (!exists() && password.size()<8)) { fail(tr("Pro novou peněženku zadej heslo alespoň o osmi znacích."));return; }
    if (exists() && !restoreWords.isEmpty()) { fail(tr("V tomto zařízení už je uložená nativní peněženka."));return; }
    m_busy=true;m_status=tr("Otevírám místní peněženku…");emit changed();
    start([this,password,restoreWords] {
        const bool existed=exists();
        QJsonObject p{{"filename","cath"},{"password",password}};
        QString method;
        if (existed) method="open_wallet";
        else if (restoreWords.trimmed().isEmpty()) { method="create_wallet";p["language"]="English"; }
        else { method="restore_deterministic_wallet";p["seed"]=restoreWords.simplified();p["restore_height"]=0; }
        call(method,p,[this,password](QJsonObject) {
            sessionKey.resize(crypto_auth_KEYBYTES);
            randombytes_buf(sessionKey.data(),size_t(sessionKey.size()));
            verifier=passwordTag(password,sessionKey);
            identity();
        },[this,existed]{ fail(existed?tr("Peněženku se nepodařilo odemknout. Zkontroluj heslo."):
                                        tr("Peněženku se nepodařilo vytvořit. Při obnově ověř všechna slova i jejich pořadí.")); });
    });
}
void NativeWallet::identity() {
    call("get_address",{{"account_index",0}},[this](QJsonObject r) {
        m_address=r.value("address").toString();
        if (m_address.isEmpty()) { lock();fail(tr("Jádro nevrátilo příjmovou adresu."));return; }
        QFile file(dir.filePath("relay.json"));
        if (file.exists()) {
            if (!file.open(QIODevice::ReadOnly) || file.size()>2097152) { lock();fail(tr("Záznam rozpracované platby nelze načíst."));return; }
            pending=QJsonDocument::fromJson(file.readAll()).object();
            if (pending["owner"].toString()!=m_address || pending["metadata"].toString().isEmpty()) {
                lock();fail(tr("Záznam rozpracované platby nelze ověřit."));return;
            }
            committed=true;
        }
        finish(tr("Peněženka je odemčená."));
        refresh();
    });
}
void NativeWallet::refresh()
{
    if (!isOpen()) return;
    m_forceBalance = true;
    pollSync();
}
void NativeWallet::pollSync()
{
    if (!isOpen() || busy() || m_syncRequest) return;
    m_syncRequest = true;
    const auto generation = epoch;
    bridge.blockCount([this, generation](qint64 count) {
        if (generation != epoch) return;
        m_networkBlocks = count;
        if (count < 1) {
            m_syncRequest = false;
            m_syncStatus = tr("Výška hlavní sítě není dostupná.");
            emit syncChanged();
            syncTimer.start(15000);
            return;
        }
        call("get_height", {}, [this](QJsonObject result) {
            m_syncRequest = false;
            m_walletBlocks = result.value("height").toInteger(-1);
            m_syncStatus = m_walletBlocks < 0 ? tr("Výška peněženky není dostupná.") : QString();
            emit syncChanged();
            const bool caughtUp = m_walletBlocks >= m_networkBlocks;
            syncTimer.start(caughtUp ? 15000 : 5000);
            if (busy() || m_walletBlocks < 1 || (!m_forceBalance && m_walletBlocks == m_balanceBlocks))
                return;
            // Refresh balances near the tip. During a rescan, leave the engine free to scan.
            if (caughtUp || m_forceBalance || m_balanceBlocks < 0) {
                m_busy = true;
                m_forceBalance = false;
                emit changed();
                balances();
            }
        }, [this] {
            m_syncRequest = false;
            m_walletBlocks = -1;
            m_syncStatus = tr("Výška peněženky není dostupná.");
            emit syncChanged();
            syncTimer.start(15000);
        });
    });
}
bool NativeWallet::stakingSynchronized() const
{
    return m_networkBlocks > stakingHeight() && m_walletBlocks >= m_networkBlocks;
}

void NativeWallet::loadStakes()
{
    if (!isOpen() || busy() || !stakingSynchronized()) return;
    m_busy = true;
    m_stakingReady = false;
    emit changed();
    call("cath_stakes", {}, [this](QJsonObject result) {
        m_stakes.clear();
        for (const auto &entry : result.value("positions").toArray()) {
            const auto row = entry.toObject();
            const auto id = row.value("deposit_txid").toString();
            const auto output = row.value("output_index").toInt(-1);
            const auto principal = row.value("principal").toInteger(-1);
            const auto days = row.value("term_days").toInt();
            if (id.size() != 64 || output < 0 || principal <= 0 || days <= 0)
                continue;
            m_stakes.append(QVariantMap{{"id", id}, {"output", output}, {"amount", amountText(principal)},
                                      {"days", days}, {"withdrawal", row.value("withdrawal_txid").toString()}});
        }
        m_stakingReady = result.value("active").toBool();
        finish(m_stakingReady ? QString() : tr("Uzel zatím nepotvrdil aktivaci stakingu."));
    }, [this] {
        fail(tr("Staking se nepodařilo načíst. Ověř synchronizaci a zkus to znovu."));
    });
}

void NativeWallet::prepareStake(const QString &amount, int days)
{
    if (!isOpen() || busy() || !pending.isEmpty() || !m_stakingReady || !stakingSynchronized()) return;
    const qint64 value = parseAmount(amount);
    if (value <= 0 || (days != 10 && days != 30 && days != 90 && days != 180 && days != 365)) {
        fail(tr("Zadej kladnou částku CATH a vyber dobu vkladu."));
        return;
    }
    prepareStakingTransaction("cath_prepare_stake", {{"amount", value}, {"term_days", days}},
                              {{"kind", "stake"}, {"amount", amountText(value)}, {"days", days}});
}

void NativeWallet::prepareWithdrawal(const QString &deposit, int output)
{
    if (!isOpen() || busy() || !pending.isEmpty() || !m_stakingReady || !stakingSynchronized()) return;
    const auto position = std::find_if(m_stakes.cbegin(), m_stakes.cend(), [&](const QVariant &entry) {
        const auto row = entry.toMap();
        return row.value("id").toString() == deposit && row.value("output").toInt() == output &&
               row.value("withdrawal").toString().isEmpty();
    });
    if (position == m_stakes.cend()) return;
    prepareStakingTransaction("cath_prepare_withdrawal", {{"deposit_txid", deposit}, {"output_index", output}},
                              {{"kind", "unstake"}, {"recipient", deposit},
                               {"amount", position->toMap().value("amount").toString()}});
}

void NativeWallet::prepareStakingTransaction(const QString &method, const QJsonObject &params, QJsonObject details)
{
    m_busy = true;
    m_status = tr("Připravuji stakingovou transakci a počítám poplatek…");
    emit changed();
    call(method, params, [this, details = std::move(details)](QJsonObject result) mutable {
        const auto id = result.value("tx_hash").toString();
        const auto metadata = result.value("tx_metadata").toString();
        const auto fee = result.value("fee").toInteger(-1);
        if (id.size() != 64 || metadata.isEmpty() || fee < 0) {
            fail(tr("Jádro nevrátilo úplné údaje transakce."));
            return;
        }
        details["id"] = id;
        details["metadata"] = metadata;
        details["owner"] = m_address;
        details["fee"] = amountText(fee);
        pending = std::move(details);
        finish(tr("Před odesláním ověř údaje stakingové transakce."));
    }, [this] {
        fail(tr("Stakingovou transakci se nepodařilo připravit. Ověř synchronizaci a dostupný zůstatek."));
    });
}

void NativeWallet::finishSync(bool loaded)
{
    if (loaded)
        m_balanceBlocks = m_walletBlocks;
    else
        m_forceBalance = true;
    m_busy = false;
    emit changed();
}
void NativeWallet::balances()
{
    const auto unavailable = [this] { finishSync(false); };
    call("get_balance", {{"account_index", 0}}, [this, unavailable](QJsonObject result) {
        m_balance = amountText(result.value("balance").toInteger(-1));
        m_unlocked = amountText(result.value("unlocked_balance").toInteger(-1));
        call("get_transfers", {{"in",true},{"out",true},{"pending",true},{"pool",true},{"account_index",0}},
             [this](QJsonObject entries) { manaBalances(entries); }, unavailable);
    }, unavailable);
}
QVariantList NativeWallet::transferHistory(const QJsonObject &transfers, const QJsonArray &outputs) {
    struct Event { qint64 timestamp; QVariantMap row; };
    QList<Event> recent;
    QVariantMap genesis;
    for (const auto &name : {"in", "out", "pending", "pool"}) {
        const QString category = QString::fromLatin1(name);
        const bool confirmed = category == "in" || category == "out";
        const auto kind = category == "in" ? tr("Příjem") : category == "out" ? tr("Odesláno") : tr("Čeká na potvrzení");
        for (const auto &value : transfers.value(category).toArray()) {
            const auto transfer = value.toObject();
            const auto height = confirmed ? transfer.value("height").toInteger(-1) : -1;
            const auto id = transfer.value("txid").toString();
            QVariantMap row{{"kind", kind}, {"height", height}, {"id", id},
                            {"amount", amountText(transfer.value("amount").toInteger())},
                            {"variableSymbol", cath_vs::decode(transfer.value("payment_id").toString())}};
            if (category == "in" && height == 0 && id == QLatin1String(cath_mainnet::genesis_transaction)) {
                row["kind"] = QStringLiteral("Genesis");
                genesis = row;
            } else {
                recent.append({transfer.value("timestamp").toInteger(), row});
            }
        }
    }
    // wallet2 uses an exclusive lower height bound for payment history.
    // Owned outputs include the genesis transaction even after it is spent.
    if (genesis.isEmpty()) {
        for (const auto &value : outputs) {
            const auto output = value.toObject();
            const auto id = output.value("tx_hash").toString();
            const qint64 amount = output.value("amount").toInteger(-1);
            if (output.value("block_height").toInteger(-1) == 0 &&
                id == QLatin1String(cath_mainnet::genesis_transaction) && amount > 0) {
                genesis = {{"kind", QStringLiteral("Genesis")}, {"height", qint64(0)}, {"id", id}, {"amount", amountText(amount)}, {"variableSymbol", QString()}};
                break;
            }
        }
    }
    std::stable_sort(recent.begin(), recent.end(), [](const Event &a, const Event &b) {
        return a.timestamp > b.timestamp;
    });
    QVariantList history;
    for (qsizetype i = 0; i < qMin(qsizetype(50), recent.size()); ++i)
        history.append(recent.at(i).row);
    if (!genesis.isEmpty()) history.append(genesis);
    return history;
}
void NativeWallet::manaBalances(const QJsonObject &transfers) {
    call("incoming_transfers",{{"transfer_type","all"},{"account_index",0}},[this,transfers](QJsonObject r){
        m_history = transferHistory(transfers, r.value("transfers").toArray());
        qint64 available=0,confirming=0;
        bool supported=true;
        for (const auto &entry:r.value("transfers").toArray()) {
            const auto row=entry.toObject();
            if (!row.contains("cath_mana")) {supported=false;continue;}
            if (!row.value("cath_mana").toBool() || row.value("spent").toBool()) continue;
            const auto value=row.value("amount").toInteger();
            if(row.value("unlocked").toBool() && !row.value("frozen").toBool()) available+=value;
            else confirming+=value;
        }
        m_manaAvailable=supported?amountText(available):QString();
        m_manaConfirmed=supported?amountText(confirming):QString();
        finishSync(true);
    },[this,transfers]{
        m_history = transferHistory(transfers, {});
        m_manaAvailable.clear();m_manaConfirmed.clear();
        finishSync(true);
    });
}
void NativeWallet::importParish(const QUrl &source) {
    if (!isOpen() || m_busy) return;
    if (!source.isLocalFile() && source.scheme()!=QStringLiteral("content")) return;
    QFile file(source.isLocalFile() ? source.toLocalFile() : source.toString());
    if (!file.open(QIODevice::ReadOnly)) { fail(tr("Záznam farnosti se nepodařilo otevřít."));return; }
    const auto payload=file.read(16385);
    const auto r=QJsonDocument::fromJson(payload).object();
    const auto aura=r.value("aura").toInteger(-1), guardians=r.value("guardians").toInteger(-1);
    const auto waiting=r.value("pending_count").toInteger(-1), stamp=r.value("observed").toInteger(-1);
    const auto room=r.value("budget").toObject().value("available_atoms").toInteger(-1);
    const auto karma=r.value("karma").toString();
    if (payload.size()>16384 || r.value("format").toString()!="CATH-PARISH-1" || r.value("address").toString()!=m_address ||
        r.value("genesis").toString()!=QLatin1String(cath_mainnet::genesis) ||
        aura<0 || aura>7 || guardians<0 || waiting<0 || stamp<=0 || stamp>QDateTime::currentSecsSinceEpoch()+120 ||
        room<0 || room>100000000000000LL || (karma!="normal" && karma!="warning" && karma!="purgatory")) {
        fail(tr("Záznam farnosti neodpovídá této peněžence nebo neobsahuje platný stav."));return;
    }
    m_parishStatus={{"aura",aura},{"guardians",guardians},{"waiting",waiting},{"room",amountText(room)},
        {"karma",karma=="normal"?tr("normální"):karma=="warning"?tr("varování"):tr("pozastavená")},
        {"observed",QDateTime::fromSecsSinceEpoch(stamp).toLocalTime().toString("d. M. yyyy hh:mm:ss")}};
    finish(tr("Záznam farnosti načten."));
}
void NativeWallet::signManaLogin(const QString &challenge) {
    if (m_busy || !isOpen()) return;
    const auto fields=challenge.split('|');
    static const QRegularExpression hex(QStringLiteral("^[0-9a-f]{64}$"));
    if (fields.size()!=4 || fields[0]!="CATH-MANA-POOL-LOGIN/1" ||
        fields[1]!=QLatin1String(cath_mainnet::genesis) ||
        fields[2]!=m_address || !hex.match(fields[3]).hasMatch()) {
        fail(tr("Výzva neodpovídá této adrese a síti CATH."));return;
    }
    m_busy=true;m_manaSignature.clear();emit changed();
    call("sign",{{"data",challenge},{"signature_type","spend"}},[this](QJsonObject r){
        m_manaSignature=r.value("signature").toString();
        finish(tr("Podpis je připraven pro přihlášení těžaře."));
    });
}
QString NativeWallet::genesisMessage() const {
    if (!isOpen()) return {};
    return QStringLiteral("CATH-GENESIS-ADDRESS-CONTROL/1|") + QLatin1String(cath_mainnet::genesis) + '|' + m_address;
}
bool NativeWallet::genesisFounder() const {
    return m_address == QLatin1String(cath_mainnet::founder);
}

void NativeWallet::signGenesisAddress(const QString &password) {
    if (m_genesisSigning || !isOpen()) return;
    m_genesisError.clear();
    if (!matchesPassword(password)) {
        m_genesisError = tr("Heslo nesouhlasí.");
        emit changed();
        return;
    }

    const auto message = genesisMessage();
    const auto address = m_address;
    m_genesisSigning = true;
    emit changed();
    auto failed = [this] {
        m_genesisSigning = false;
        m_genesisError = tr("Podpis se nepodařilo vytvořit a ověřit. Zkus to znovu.");
        emit changed();
    };
    call("sign", {{"data", message}, {"signature_type", "spend"}},
         [this, message, address, failed](QJsonObject signedMessage) {
        const auto signature = signedMessage.value("signature").toString();
        call("verify", {{"data", message}, {"address", address}, {"signature", signature}},
             [this, message, address, signature, failed](QJsonObject result) {
            if (!result.value("good").toBool() || result.value("version").toInt() != 2 ||
                result.value("signature_type").toString() != "spend") {
                failed();
                return;
            }
            const QJsonObject proof{{"message", message}, {"address", address}, {"signature", signature}};
            m_genesisProof = QString::fromUtf8(QJsonDocument(proof).toJson(QJsonDocument::Compact));
            m_genesisSigning = false;
            emit changed();
        }, failed);
    }, failed);
}

bool NativeWallet::copyGenesisProof() {
    auto *clipboard = QGuiApplication::clipboard();
    if (!isOpen() || m_genesisProof.isEmpty() || !clipboard) return false;
    clipboard->setText(m_genesisProof);
    return clipboard->text() == m_genesisProof;
}

bool NativeWallet::saveGenesisProof(const QUrl &destination) const {
    if (!isOpen() || m_genesisProof.isEmpty()) return false;
    const auto bytes = m_genesisProof.toUtf8();
    if (destination.isLocalFile()) {
        const auto path = destination.toLocalFile();
        if (!path.endsWith(".json", Qt::CaseInsensitive)) return false;
        QSaveFile file(path);
        return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
    }
#ifdef Q_OS_ANDROID
    if (destination.scheme() == QStringLiteral("content")) {
        QFile file(destination.toString(QUrl::FullyEncoded));
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
            file.write(bytes) != bytes.size() || !file.flush()) return false;
        file.close();
        return file.open(QIODevice::ReadOnly) && file.read(bytes.size() + 1) == bytes && file.atEnd();
    }
#endif
    return false;
}
void NativeWallet::changeDirectory(const QString &home) {
    lock(); dir.setPath(home); emit changed();
}
bool NativeWallet::matchesPassword(const QString &password) const {
    if (!isOpen() || verifier.isEmpty()) return false;
    auto supplied = passwordTag(password,sessionKey);
    const bool match = sodium_memcmp(supplied.constData(),verifier.constData(),crypto_auth_BYTES) == 0;
    wipe(supplied);
    return match;
}
void NativeWallet::reveal(const QString &password) { showWords(password,false); }
void NativeWallet::revealPersonal(const QString &password) { showWords(password,true); }
void NativeWallet::showWords(const QString &password, bool personal) {
    hideWords();
    if (!isOpen() || verifier.isEmpty()) return;
    if (!matchesPassword(password)) { m_status=tr("Heslo nesouhlasí. Boží slova zůstávají skrytá.");emit changed();return; }
    const auto request=secretEpoch;
    const QJsonObject args = personal ? QJsonObject{{"key","cath.personal.words.v1"}} : QJsonObject{{"key_type","mnemonic"}};
    call(personal ? "get_attribute" : "query_key",args,[this,request,personal](QJsonObject r){
        if (request!=secretEpoch || !isOpen()) return;
        m_words=r.value(personal ? "value" : "key").toString().simplified();
        if (m_words.isEmpty()) {m_status=tr("Tato peněženka nemá obnovovací frázi.");emit changed();return;}
        secretTimer.start(30000);emit wordsChanged();
    },[this,request]{if(request==secretEpoch){m_status=tr("Obnovovací frázi se nepodařilo načíst.");emit changed();}});
}
void NativeWallet::hideWords() {
    ++secretEpoch; secretTimer.stop();
    if (!m_words.isEmpty()) {m_words.fill(QChar(0));m_words.clear();emit wordsChanged();}
}
void NativeWallet::copyAddress() { if (isOpen()) QGuiApplication::clipboard()->setText(m_address); }
QVariantMap NativeWallet::review() const {
    if (pending.isEmpty() || !isOpen()) return {};
    return {{"recipient",pending.value("recipient").toString()},{"amount",pending.value("amount").toString()},
            {"fee",pending.value("fee").toString()},{"id",pending.value("id").toString()},{"committed",committed},{"variableSymbol",pending.value("variableSymbol").toString()},
            {"kind",pending.value("kind").toString()}, {"days",pending.value("days").toInt()},
            {"recipients",pending.value("recipients").toArray().toVariantList()},
            {"altarOffering",pending.value("altarOffering").toString()}};
}
void NativeWallet::clearInvoice() {
    ++invoiceRevision;
    if (!m_invoiceAddress.isEmpty()) {
        m_invoiceAddress.clear();
        emit changed();
    }
}
void NativeWallet::makeInvoice(const QString &symbol) {
    if (!isOpen() || m_busy) return;
    clearInvoice();
    const QString pid = cath_vs::encode(symbol.trimmed());
    if (pid.isEmpty()) { fail(tr("Variabilní symbol musí obsahovat 1 až 10 číslic.")); return; }
    const auto revision = invoiceRevision;
    m_busy = true;
    emit changed();
    call("make_integrated_address", {{"standard_address",m_address},{"payment_id",pid}},
         [this, revision, pid](QJsonObject result) {
             if (revision != invoiceRevision) { finish(QString()); return; }
             const QString address = result.value("integrated_address").toString();
             if (address.isEmpty() || result.value("payment_id").toString() != pid) {
                 fail(tr("Adresu s variabilním symbolem se nepodařilo vytvořit.")); return;
             }
             m_invoiceAddress = address;
             finish(tr("Adresa s variabilním symbolem je připravená."));
         }, [this]{ fail(tr("Adresu s variabilním symbolem se nepodařilo vytvořit.")); });
}
void NativeWallet::copyInvoice() {
    if (isOpen() && !m_invoiceAddress.isEmpty()) QGuiApplication::clipboard()->setText(m_invoiceAddress);
}
void NativeWallet::prepare(const QString &recipient,const QString &amount,const QString &symbol) {
    if (!isOpen() || m_busy || !pending.isEmpty()) return;
    const auto value=parseAmount(amount);
    const auto dest=recipient.trimmed();
    if (value<=0 || dest.isEmpty()) {fail(tr("Zadej nativní adresu příjemce a kladnou částku s nejvýše osmi desetinnými místy."));return;}
    preparePayment(dest, value, symbol, {});
}
void NativeWallet::prepareBatch(const QString &input) {
    if (!isOpen() || m_busy || !pending.isEmpty()) return;
    constexpr qsizetype maximumRecipients = 100;
    if (input.size() > maximumRecipients * 160) {
        fail(tr("Seznam hromadné platby je příliš dlouhý."));
        return;
    }

    static const QRegularExpression row(QStringLiteral(R"(^([1-9A-HJ-NP-Za-km-z]{95})\s*[;,]\s*(.+)$)"));
    QJsonArray destinations, recipients;
    QSet<QString> addresses;
    qint64 total = 0;
    const auto lines = input.split('\n');
    for (qsizetype i = 0; i < lines.size(); ++i) {
        const QString text = lines.at(i).trimmed();
        if (text.isEmpty()) continue;
        const auto match = row.match(text);
        const QString address = match.captured(1);
        const qint64 amount = parseAmount(match.captured(2));
        if (!match.hasMatch() || amount <= 0) {
            fail(tr("Řádek %1: zadej adresu CATH bez VS a kladnou částku s nejvýše osmi desetinnými místy.").arg(i + 1));
            return;
        }
        if (addresses.contains(address)) {
            fail(tr("Řádek %1: příjemce už je v seznamu.").arg(i + 1));
            return;
        }
        if (amount > std::numeric_limits<qint64>::max() - total) {
            fail(tr("Celková částka je příliš vysoká."));
            return;
        }
        if (destinations.size() == maximumRecipients) {
            fail(tr("Hromadná platba potřebuje 2 až 100 příjemců."));
            return;
        }
        total += amount;
        addresses.insert(address);
        destinations.append(QJsonObject{{"address", address}, {"amount", amount}});
        recipients.append(QJsonObject{{"address", address}, {"amount", amountText(amount)}});
    }
    if (destinations.size() < 2) {
        fail(tr("Hromadná platba potřebuje 2 až 100 příjemců."));
        return;
    }
    m_busy = true;
    m_status = tr("Ověřuji příjemce a počítám síťový poplatek…");
    emit changed();
    validateBatch(destinations, recipients, total, 0);
}

void NativeWallet::validateBatch(const QJsonArray &destinations, const QJsonArray &recipients, qint64 total, qsizetype index) {
    if (index == destinations.size()) {
        prepareTransfer(destinations, total, {{"kind", "batch"}, {"recipients", recipients}});
        return;
    }
    const QString address = destinations.at(index).toObject().value("address").toString();
    call("validate_address", {{"address", address}, {"any_net_type", false}, {"allow_openalias", false}},
         [this, destinations, recipients, total, index](QJsonObject result) {
             if (!result.value("valid").toBool() || result.value("integrated").toBool()) {
                 fail(tr("Příjemce %1 nemá platnou adresu CATH bez VS.").arg(index + 1));
                 return;
             }
             validateBatch(destinations, recipients, total, index + 1);
         }, [this] { fail(tr("Adresy příjemců se nepodařilo ověřit.")); });
}

bool NativeWallet::altarAvailable() const {
    return cath_altar::recipient[0] != '\0';
}
int NativeWallet::altarPrice(const QString &offering) const {
    const auto *item = cath_altar::find(offering.toStdString());
    return item ? item->price : 0;
}
void NativeWallet::prepareAltar(const QString &offering) {
    if (!altarAvailable() || !isOpen() || busy() || !pending.isEmpty()) return;
    const auto *item = cath_altar::find(offering.toStdString());
    if (!item) return;
    m_altarReceipt.clear();
    preparePayment(QString::fromLatin1(cath_altar::recipient), qint64(item->price) * 100000000,
                   QString::fromLatin1(item->symbol), offering);
}
void NativeWallet::preparePayment(const QString &dest, qint64 value, const QString &symbol, const QString &offering) {
    const QString vs = symbol.trimmed();
    const QString pid = cath_vs::encode(vs);
    if (!vs.isEmpty() && pid.isEmpty()) { fail(tr("Variabilní symbol musí obsahovat 1 až 10 číslic.")); return; }
    m_busy=true;m_status=tr("Připravuji platbu a počítám síťový poplatek…");emit changed();
    if (vs.isEmpty() && dest.size() == 95) {
        prepareTransfer(dest,dest,value,{},offering); return;
    }
    call("validate_address", {{"address",dest},{"any_net_type",false},{"allow_openalias",false}},
         [this,dest,value,vs,pid,offering](QJsonObject valid) {
        if (!valid.value("valid").toBool()) { fail(tr("Neplatná adresa CATH.")); return; }
        if (!offering.isEmpty() && (valid.value("integrated").toBool() || valid.value("subaddress").toBool())) {
            fail(tr("Oltář potřebuje hlavní příjmovou adresu CATH."));
            return;
        }
        if (valid.value("integrated").toBool()) {
            call("split_integrated_address",{{"integrated_address",dest}},[this,dest,value,vs,offering](QJsonObject info) {
                const QString embedded = cath_vs::decode(info.value("payment_id").toString());
                if (!vs.isEmpty() && vs != embedded) { fail(tr("Variabilní symbol nesouhlasí s adresou příjemce.")); return; }
                prepareTransfer(dest,dest,value,embedded,offering);
            });
        } else if (vs.isEmpty()) {
            prepareTransfer(dest,dest,value,{},offering);
        } else if (valid.value("subaddress").toBool()) {
            fail(tr("Pro platbu s variabilním symbolem použij hlavní adresu příjemce."));
        } else {
            call("make_integrated_address",{{"standard_address",dest},{"payment_id",pid}},[this,dest,value,vs,pid,offering](QJsonObject info) {
                const QString integrated = info.value("integrated_address").toString();
                if (integrated.isEmpty() || info.value("payment_id").toString() != pid) {
                    fail(tr("Adresu s variabilním symbolem se nepodařilo vytvořit.")); return;
                }
                prepareTransfer(integrated,dest,value,vs,offering);
            });
        }
    });
}
void NativeWallet::prepareTransfer(const QString &target, const QString &dest, qint64 value, const QString &vs, const QString &offering) {
    QJsonObject details{{"recipient", dest}, {"variableSymbol", vs}};
    if (!offering.isEmpty()) details.insert("altarOffering", offering);
    prepareTransfer(QJsonArray{QJsonObject{{"address", target}, {"amount", value}}}, value, details);
}

void NativeWallet::prepareTransfer(const QJsonArray &destinations, qint64 total, QJsonObject details) {
    const bool batch = details.value("kind").toString() == QStringLiteral("batch");
    call("transfer", {{"destinations", destinations}, {"account_index", 0}, {"do_not_relay", true}, {"get_tx_metadata", true}},
         [this, destinations, total, details, batch](QJsonObject result) mutable {
             const QString id = result.value("tx_hash").toString();
             const QString metadata = result.value("tx_metadata").toString();
             const qint64 fee = result.value("fee").toInteger(-1);
             if (id.size() != 64 || metadata.isEmpty() || result.value("amount").toInteger(-1) != total || fee < 0) {
                 fail(tr("Údaje připravené platby se neshodují."));
                 return;
             }
             if (batch) {
                 QList<qint64> expected, actual;
                 for (const auto &entry : destinations) expected.append(entry.toObject().value("amount").toInteger());
                 const auto amounts = result.value("amounts_by_dest").toObject().value("amounts").toArray();
                 for (const auto &entry : amounts) actual.append(entry.toInteger(-1));
                 std::sort(expected.begin(), expected.end());
                 std::sort(actual.begin(), actual.end());
                 if (expected != actual) {
                     fail(tr("Částky jednotlivých plateb vrácené jádrem se neshodují."));
                     return;
                 }
             }
             details.insert("id", id);
             details.insert("metadata", metadata);
             details.insert("owner", m_address);
             details.insert("amount", amountText(total));
             details.insert("fee", amountText(fee));
             pending = details;
             finish(batch ? tr("Zkontroluj všechny příjemce, částky a poplatek jedné transakce.")
                          : tr("Před odesláním ověř příjemce, částku a poplatek."));
         }, [this, batch] {
             fail(batch ? tr("Hromadnou platbu nelze sestavit jako jednu transakci. Zkontroluj dostupný zůstatek nebo zkrať seznam.")
                        : tr("Platbu se nepodařilo připravit. Ověř adresu, spojení a dostupný zůstatek včetně poplatku."));
         });
}
void NativeWallet::cancelReview() { if (!m_busy && !committed) {pending={};m_status.clear();emit changed();} }
void NativeWallet::send() {
    if (!isOpen() || pending.isEmpty() || m_busy) return;
    if (!committed) {
        QSaveFile f(dir.filePath("relay.json"));
        if (!f.open(QIODevice::WriteOnly)) {fail(tr("Platbu se nepodařilo bezpečně uložit."));return;}
        f.setPermissions(QFile::ReadOwner|QFile::WriteOwner);
        const auto bytes=QJsonDocument(pending).toJson(QJsonDocument::Compact);
        if (f.write(bytes)!=bytes.size() || !f.commit()) {fail(tr("Platbu se nepodařilo bezpečně uložit."));return;}
        committed=true;
    }
    m_busy=true;m_status=tr("Předávám podepsanou platbu uzlu…");emit changed();
    call("relay_tx",{{"hex",pending["metadata"]}},[this](QJsonObject r){
        if (r.value("tx_hash")!=pending["id"]) {recoverRelay();return;} accepted();
    },[this]{recoverRelay();});
}
void NativeWallet::recoverRelay() {
    call("get_transfer_by_txid",{{"txid",pending.value("id")}},[this](QJsonObject r) {
        const auto t=r.value("transfer").toObject();const auto type=t.value("type").toString();
        if (t.value("txid")==pending["id"] && (type=="out" || type=="pending")) accepted();
        else fail(tr("Výsledek odeslání zatím není potvrzený. Můžeš zopakovat stejnou platbu."));
    },[this]{fail(tr("Výsledek odeslání zatím není potvrzený. Můžeš zopakovat stejnou platbu."));});
}
void NativeWallet::accepted() {
    m_lastTx=pending.value("id").toString();
    if (!QFile::remove(dir.filePath("relay.json"))) { fail(tr("Platba byla předána. Záznam o předání se nepodařilo uzavřít."));return; }
    m_altarReceipt=pending.value("altarOffering").toString();
    pending={};committed=false;
    finish(tr("Transakce předána uzlu. Čeká na potvrzení v bloku."));
    refresh();
}
void NativeWallet::lock() {
    ++epoch;hideWords();
    syncTimer.stop();
    m_walletBlocks = m_networkBlocks = m_balanceBlocks = -1;
    m_syncRequest = m_forceBalance = false;
    m_syncStatus.clear();
    m_stakingReady = false;
    m_stakes.clear();
    emit syncChanged();
    const bool wasOpen=isOpen();
    m_genesisProof.clear(); m_genesisError.clear(); m_genesisSigning = false;
    ++invoiceRevision; m_invoiceAddress.clear();
    m_parishStatus.clear();m_manaSignature.clear();m_manaAvailable.clear();m_manaConfirmed.clear();m_address.clear();m_balance.clear();m_unlocked.clear();m_history.clear();pending={};committed=false;
    wipe(verifier);wipe(sessionKey);m_lastTx.clear();m_altarReceipt.clear();m_busy=false;m_status.clear();
    auto old=std::move(session);
    if (process.state()!=QProcess::NotRunning) {
        process.terminate();
        if (!process.waitForFinished(3500)) {process.kill();process.waitForFinished(1500);}
    }
    local.clearAccessCache();loginUser.clear();loginPassword.fill(QChar(0));loginPassword.clear();
    bridge.stop();if (wasOpen) m_status=tr("Kniha je zavřená. Peněženka je zamčená.");emit changed();
}
