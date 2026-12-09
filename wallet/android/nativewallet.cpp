#include "nativewallet.h"
#include "splitpayment.h"
#include "voicelimits.h"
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
#include <QSettings>
#include <QRegularExpression>
#include <QDateTime>
#include <algorithm>
#include <limits>
#include <QSet>
#include <QHash>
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
    QByteArray data(512,'\0');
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
// These are display/receipt metadata checks, not address validation. Sending
// always uses the native wallet's network and cryptographic checksum check.
bool historyAddress(const QString &address) {
    static const QRegularExpression base58(QStringLiteral(R"(\A[1-9A-HJ-NP-Za-km-z]{95}(?:[1-9A-HJ-NP-Za-km-z]{11})?\z)"));
    return base58.match(address).hasMatch();
}
bool historyId(const QString &id) {
    static const QRegularExpression hex(QStringLiteral(R"(\A[0-9a-f]{64}\z)"));
    return hex.match(id).hasMatch();
}
QJsonArray historyDestinations(const QJsonArray &input) {
    QJsonArray out;
    for (const auto &value : input) {
        const auto d=value.toObject();
        const auto address=d.value("address").toString();
        const auto amount=d.value("amount").toInteger(-1);
        if (!historyAddress(address) || amount<0) continue;
        out.append(QJsonObject{{"address",address},{"amount",amount}});
    }
    return out;
}
QVariantList displayDestinations(const QJsonArray &input) {
    QVariantList out;
    for (const auto &value:input) {
        const auto d=value.toObject();
        out.append(QVariantMap{{"address",d.value("address").toString()},
                              {"amount",amountText(d.value("amount").toInteger(-1))}});
    }
    return out;
}
const QString receiptAttribute=QStringLiteral("cath.payment.receipts.v1");
constexpr qsizetype receiptLimit=4*1024*1024;

}

NativeWallet::NativeWallet(const QString &home,QObject *parent) : QObject(parent), dir(home) {
    if (sodium_init() < 0) qFatal("Cryptographic initialization failed");
    m_autoVoice=QSettings().value(QStringLiteral("voice/automatic"),true).toBool();
    local.setProxy(QNetworkProxy::NoProxy);
    connect(&bridge, &NodeBridge::localTransactionQueued, this, &NativeWallet::localTransactionQueued);
    connect(&bridge, &NodeBridge::routeChanged, this, [this] {
        m_forceScan = m_forceBalance = true;
        m_balanceBlocks = m_networkBlocks = -1;
        m_syncStatus = tr("Ověřuji spojení a stav peněženky…");
        emit syncChanged();
        if (isOpen()) QTimer::singleShot(0, this, &NativeWallet::pollSync);
    });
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
    QString daemonAddress=QStringLiteral("127.0.0.1:%1").arg(bridge.serverPort());
#ifdef CATH_WALLET_PQ_MIGRATION_LAB
    const auto verified=bridge.verifiedLocalEndpoint();
    if(verified.isEmpty() || verified.host()!=QStringLiteral("127.0.0.1") || verified.port()<1) {
        session.reset();fail(tr("Místní spojení se nepodařilo otevřít."));return;
    }
    daemonAddress=QStringLiteral("127.0.0.1:%1").arg(verified.port());
#endif
    process.setArguments({"--wallet-dir",dir.absolutePath(),"--rpc-bind-ip","127.0.0.1","--rpc-bind-port",QString::number(rpcPort),
        "--daemon-address",daemonAddress,"--rpc-ssl","disabled","--daemon-ssl","disabled",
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
void NativeWallet::call(const QString &method,const QJsonObject &params,Result next,OnError onError,RpcError rpcError) {
    QNetworkRequest req(QUrl(QStringLiteral("http://127.0.0.1:%1/json_rpc").arg(rpcPort)));
    req.setTransferTimeout(method == QStringLiteral("transfer_split") || method == QStringLiteral("transfer") ? 600000 :
                           method == QStringLiteral("refresh") || method == QStringLiteral("rescan_blockchain") || method == QStringLiteral("scan_tx") ? 180000 : 60000);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    req.setRawHeader("Content-Type","application/json");
    const QJsonObject message{{"jsonrpc","2.0"},{"id","book"},{"method",method},{"params",params}};
    auto *reply=local.post(req,QJsonDocument(message).toJson(QJsonDocument::Compact));
    const auto generation=epoch;
    connect(reply,&QNetworkReply::finished,this,[this,reply,generation,method,next=std::move(next),onError=std::move(onError),rpcError=std::move(rpcError)] {
        reply->deleteLater();
        if (generation!=epoch) return;
        const auto response=QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() || !response.value("result").isObject() || response.contains("error")) {
#ifdef CATH_WALLET_PQ_MIGRATION_LAB
            if(method==QStringLiteral("cath_prepare_pq_sweep")) {
                const auto errorObject=response.value("error").toObject();
                const QString why=errorObject.value("message").toString();
                // Diagnostic categories only. Wallet RPC can include addresses or secrets in arbitrary text.
                const QStringList categories={"budget","activated","wallet is required","network","daemon","balance","fee","unlocked","mature","decoy","outs to mix","account","eligible","subaddress","proof"};
                QString category="other";for(const auto &x:categories)if(why.contains(x,Qt::CaseInsensitive)){category=x;break;}
                qInfo().noquote()<<"CATH LAB3 sweep"<<errorObject.value("code").toInt()<<"category"<<category;
            }
#endif

            if (rpcError) rpcError(response.value("error").toObject().value("code").toInt());
            else if (onError) onError(); else fail(tr("Jádro CATH požadavek nedokončilo. Zkontroluj spojení a zkus to znovu."));
            return;
        }
        next(response.value("result").toObject());
    });
}
void NativeWallet::access(const QString &password,const QString &restoreWords) {
    accessInternal(password,restoreWords,{});
}
void NativeWallet::accessInternal(const QString &password,const QString &restoreWords,const QString &newlyCreatedAddress) {
    if (m_busy || isOpen()) return;
    if (password.isEmpty() || (!exists() && password.size()<8)) { fail(tr("Pro novou peněženku zadej heslo alespoň o osmi znacích."));return; }
    if (exists() && !restoreWords.isEmpty()) { fail(tr("V tomto zařízení už je uložená nativní peněženka."));return; }
    m_busy=true;m_status=tr("Otevírám místní peněženku…");emit changed();
    start([this,password,restoreWords,newlyCreatedAddress] {
        const bool existed=exists();
        QJsonObject p{{"filename","cath"},{"password",password}};
        QString method;
        if (existed) method="open_wallet";
        else if (restoreWords.trimmed().isEmpty()) { method="create_wallet";p["language"]="English"; }
        else { method="restore_deterministic_wallet";p["seed"]=restoreWords.simplified();p["restore_height"]=0; }
        const bool created=method=="create_wallet";
        call(method,p,[this,password,created,newlyCreatedAddress](QJsonObject) {
            sessionKey.resize(crypto_auth_KEYBYTES);
            randombytes_buf(sessionKey.data(),size_t(sessionKey.size()));
            verifier=passwordTag(password,sessionKey);
            identity(created,newlyCreatedAddress);
        },[this,existed]{ fail(existed?tr("Peněženku se nepodařilo odemknout. Zkontroluj heslo."):
                                        tr("Peněženku se nepodařilo vytvořit. Při obnově ověř všechna slova i jejich pořadí.")); });
    });
}
void NativeWallet::identity(bool created,const QString &newlyCreatedAddress) {
    call("get_address",{{"account_index",0}},[this,created,newlyCreatedAddress](QJsonObject r) {
        m_address=r.value("address").toString();
        if (m_address.isEmpty()) { lock();fail(tr("Jádro nevrátilo příjmovou adresu."));return; }
        QFile file(dir.filePath("relay.json"));
        if (file.exists()) {
            if (!file.open(QIODevice::ReadOnly) || file.size()>cath_split::journalLimit) { lock();fail(tr("Záznam rozpracované platby nelze načíst."));return; }
            pending=QJsonDocument::fromJson(file.readAll()).object();
            if (pending["owner"].toString()!=m_address || pending["metadata"].toString().isEmpty() ||
                (pending.contains("parts") && !cath_split::validJournal(pending))) {
                lock();fail(tr("Záznam rozpracované platby nelze ověřit."));return;
            }
            committed=true;
        }
        finish(tr("Peněženka je odemčená."));
        if (created || (!newlyCreatedAddress.isEmpty() && newlyCreatedAddress==m_address))
            emit newWalletCreated(m_address);
        refresh();
    });
}
bool NativeWallet::syncReady() const
{
    return isOpen() && m_networkBlocks > 0 && m_walletBlocks == m_networkBlocks &&
           m_balanceBlocks == m_walletBlocks && m_syncStatus.isEmpty() &&
           !m_forceScan && !m_syncOwnsBusy;
}
void NativeWallet::refresh()
{
    if (!isOpen()) return;
    m_forceScan = m_forceBalance = true;
    m_syncStatus = tr("Synchronizuji peněženku…");
    emit syncChanged();
    if (!syncTimer.isActive()) syncTimer.start(5000);
    pollSync();
}
void NativeWallet::syncFailed(const QString &message)
{
    m_syncRequest = false;
    m_forceScan = m_forceBalance = true;
    m_balanceBlocks = -1;
    m_syncStatus = message;
    if (m_syncOwnsBusy) { m_syncOwnsBusy = false; m_busy = false; }
    emit syncChanged();
    emit changed();
    if (isOpen()) syncTimer.start(5000);
}
void NativeWallet::pollSync()
{
    if (!isOpen() || busy() || m_syncRequest) return;
    m_syncRequest = true;
    const auto generation = epoch;
    bridge.blockCount([this, generation](qint64 count) {
        if (generation != epoch) return;
        syncAtCount(count);
    });
}
void NativeWallet::syncAtCount(qint64 count)
{
    m_networkBlocks = count;
    if (count < 1) {
        syncFailed(tr("Výška hlavní sítě není dostupná.")); return;
    }
    if (busy()) {
        m_syncRequest = false;
        if (m_walletBlocks != count) m_syncStatus = tr("Synchronizace pokračuje…");
        emit syncChanged();
        syncTimer.start(5000);
        return;
    }
    if (m_walletBlocks != count || m_forceScan || m_forceBalance || m_balanceBlocks != count)
        m_syncStatus = tr("Synchronizuji peněženku…");
    emit syncChanged();
    call("get_height", {}, [this](QJsonObject result) {
        m_walletBlocks = result.value("height").toInteger(-1);
        if (m_walletBlocks < 1) {
            syncFailed(tr("Výška peněženky není dostupná.")); return;
        }
        if (busy()) {
            m_syncRequest = false;
            emit syncChanged();
            syncTimer.start(5000);
            return;
        }
        if (m_forceScan || m_walletBlocks != m_networkBlocks) {
            m_forceScan = false;
            m_forceBalance = true;
            m_syncOwnsBusy = m_busy = true;
            m_syncStatus = tr("Synchronizuji peněženku…");
            emit syncChanged();
            emit changed();
            // The refresh RPC scans new blocks; reading get_height alone does not.
            // start_height 0 uses the existing wallet cache and does not reset keys or rescan from genesis.
            call("refresh", {{"start_height", 0}}, [this](QJsonObject result) {
                if (result.value("blocks_fetched").toInteger(-1) < 0) {
                    syncFailed(tr("Jádro nevrátilo výsledek synchronizace.")); return;
                }
                readSyncedHeight();
            }, {}, [this](int code) {
                syncFailed(tr("Synchronizace jádra selhala.") + (code ? QStringLiteral(" (RPC %1)").arg(code) : QString()));
            });
            return;
        }
        if (!m_forceBalance && m_walletBlocks == m_balanceBlocks) {
            m_syncRequest = false;
            m_syncStatus.clear();
            emit syncChanged();
            syncTimer.start(15000);
            QTimer::singleShot(0,this,[this]{maybeRecoverPayment();refreshVoiceIndex();});
            return;
        }
        m_syncOwnsBusy = m_busy = true;
        m_forceBalance = false;
        m_syncStatus = tr("Ověřuji zůstatek peněženky…");
        emit syncChanged();
        emit changed();
        balances();
    }, [this] {
        m_walletBlocks = -1;
        syncFailed(tr("Výška peněženky není dostupná."));
    });
}
void NativeWallet::readSyncedHeight()
{
    call("get_height", {}, [this](QJsonObject result) {
        m_walletBlocks = result.value("height").toInteger(-1);
        if (m_walletBlocks < 1) {
            syncFailed(tr("Výška peněženky není dostupná.")); return;
        }
        // A new block may have appeared while refreshing. Never label mismatched
        // heights 100%; the next timer tick obtains a fresh network count.
        if (m_walletBlocks != m_networkBlocks) {
            m_syncRequest = false;
            m_syncOwnsBusy = m_busy = false;
            m_syncStatus = tr("Synchronizace pokračuje…");
            emit syncChanged();
            emit changed();
            syncTimer.start(5000);
            return;
        }
        m_forceBalance = false;
        m_syncStatus = tr("Ověřuji zůstatek peněženky…");
        emit syncChanged();
        balances();
    }, [this] {
        m_walletBlocks = -1;
        syncFailed(tr("Výška peněženky není dostupná."));
    });
}
bool NativeWallet::stakingSynchronized() const
{
    return syncReady() && m_networkBlocks > stakingHeight();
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

bool NativeWallet::pqStakeExclusive()const
{
#ifdef CATH_WALLET_PQ_STAKE_SUPPORT
    const QFileInfo f(dir.filePath("pq-stake-pending.json"));
    return m_pqStakeOperation||f.exists()||f.isSymLink();
#else
    return false;
#endif
}

void NativeWallet::prepareWithdrawal(const QString &deposit, int output)
{
    if (pqStakeExclusive()) {
        fail(tr("Nejprve dokonči postkvantovou stakingovou transakci."));
        return;
    }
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
    if (!loaded || m_walletBlocks < 1 || m_walletBlocks != m_networkBlocks) {
        syncFailed(tr("Zůstatek se nepodařilo ověřit.")); return;
    }
    m_balanceBlocks = m_walletBlocks;
    m_syncRequest = false;
    m_syncOwnsBusy = m_busy = false;
    m_syncStatus = m_forceScan ? tr("Synchronizace pokračuje…") : QString();
    emit syncChanged();
    emit changed();
    syncTimer.start(m_forceScan ? 5000 : 15000);
    QTimer::singleShot(0,this,[this]{maybeRecoverPayment();refreshVoiceIndex();});
}
void NativeWallet::balances()
{
    const auto unavailable = [this] { finishSync(false); };
    call("get_balance", {{"account_index", 0}}, [this, unavailable](QJsonObject result) {
        const auto balance = result.value("balance").toInteger(-1);
        const auto unlocked = result.value("unlocked_balance").toInteger(-1);
        if (balance < 0 || unlocked < 0 || unlocked > balance) { unavailable(); return; }
        m_balance = amountText(balance);
        m_unlocked = amountText(unlocked);
        call("get_transfers", {{"in",true},{"out",true},{"pending",true},{"pool",true},{"failed",true},{"account_index",0}},
             [this](QJsonObject entries) { mergeHistoryReceipts(entries,[this,entries]{manaBalances(entries);}); }, unavailable);
    }, unavailable);
}
void NativeWallet::readHistoryReceipts(std::function<void()> next, OnError failed) {
    call("get_attribute",{{"key",receiptAttribute}},[this,next,failed](QJsonObject result) {
        const auto value=result.value("value").toString().toUtf8();
        if (value.isEmpty()) {m_historyReceipts={};next();return;}
        QJsonParseError err;
        const auto parsed=QJsonDocument::fromJson(value,&err);
        if (value.size()>receiptLimit || err.error!=QJsonParseError::NoError || !parsed.isObject()) {failed();return;}
        m_historyReceipts=parsed.object();
        next();
    },{},[this,next,failed](int code) {
        if (code==-45) {m_historyReceipts={};next();}
        else failed();
    });
}

void NativeWallet::mergeHistoryReceipts(const QJsonObject &transfers,std::function<void()> next) {
    // Migrate only actual native wallet data. Never invent addresses from
    // blockchain ring members. The attribute resides in the encrypted wallet cache.
    readHistoryReceipts([this,transfers,next] {
        auto updated=m_historyReceipts;
        for (const auto &category:{"out","pending"}) {
            for (const auto &value:transfers.value(category).toArray()) {
                const auto row=value.toObject();
                const auto id=row.value("txid").toString(), owner=row.value("address").toString();
                const auto dest=historyDestinations(row.value("destinations").toArray());
                if (!historyId(id) || !historyAddress(owner) || dest.isEmpty() || updated.contains(id)) continue;
                updated.insert(id,QJsonObject{{"owner",owner},{"destinations",dest}});
            }
        }
        if (updated==m_historyReceipts) {next();return;}
        const auto bytes=QJsonDocument(updated).toJson(QJsonDocument::Compact);
        if (bytes.size()>receiptLimit) {next();return;}
        call("set_attribute",{{"key",receiptAttribute},{"value",QString::fromUtf8(bytes)}},
             [this,updated,next](QJsonObject){m_historyReceipts=updated;next();},next);
    },next);
}

void NativeWallet::saveAcceptedHistory(std::function<void()> next) {
    const auto id=pending.value("id").toString(), owner=pending.value("owner").toString();
    if (!historyId(id) || owner!=m_address || !historyAddress(owner)) {next();return;}
    auto destinations=historyDestinations(pending.value("historyDestinations").toArray());
    const auto parts=pending.value("parts").toArray();
    if (!parts.isEmpty()) {
        const auto partIndex=pending.value("partIndex").toInt(-1);
        if (partIndex<0 || partIndex>=parts.size() || destinations.size()!=1) {next();return;}
        auto d=destinations.first().toObject();
        const auto atoms=parts.at(partIndex).toObject().value("atoms").toInteger(-1);
        if (atoms<=0) {next();return;}
        d["amount"]=atoms;destinations=QJsonArray{d};
    }
    if (destinations.isEmpty()) {next();return;}
    const QJsonObject receipt{{"owner",owner},{"destinations",destinations}};
    const auto failed=[this,next]{
        // Do not block an already accepted payment merely because its optional
        // duplicate history index is unavailable. The native cache must still store.
        m_historyReceiptWarning=tr("Záložní záznam příjemce nelze uložit. Historie používá údaje nativního jádra.");
        emit changed();next();
    };
    readHistoryReceipts([this,id,receipt,next,failed] {
        if (m_historyReceipts.value(id).toObject()==receipt) {next();return;}
        auto updated=m_historyReceipts;
        updated.insert(id,receipt);
        const auto bytes=QJsonDocument(updated).toJson(QJsonDocument::Compact);
        // Keep the existing durable relay record on any persistence failure.
        if (bytes.size()>receiptLimit) {failed();return;}
        call("set_attribute",{{"key",receiptAttribute},{"value",QString::fromUtf8(bytes)}},
             [this,updated,next](QJsonObject){m_historyReceipts=updated;next();},failed);
    },failed);
}

QVariantList NativeWallet::transferHistory(const QJsonObject &transfers, const QJsonArray &outputs,
                                           qint64 scannedBlocks,const QJsonObject &receipts) {
    struct Event { qint64 timestamp; QVariantMap row; };
    QList<Event> recent;
    QVariantMap genesis;
    QHash<QString,QString> ownSources;
    for (const auto &category:{"out","pending"}) {
        for (const auto &value:transfers.value(category).toArray()) {
            const auto t=value.toObject();
            const auto id=t.value("txid").toString(), address=t.value("address").toString();
            if (historyId(id) && historyAddress(address)) ownSources.insert(id,address);
        }
    }
    const auto genesisRow=[scannedBlocks](const QString &id,qint64 amount,qint64 timestamp) {
        return QVariantMap{{"kind",QStringLiteral("Genesis")},{"category",QStringLiteral("genesis")},
            {"height",qint64(0)},{"id",id},{"timestamp",timestamp},{"amount",amountText(amount)},
            {"variableSymbol",QString()},{"incoming",false},{"failed",false},{"mining",false},
            {"sourceAddress",QString()},{"accountAddress",QString()},{"destinations",QVariantList()},
            {"destinationSource",QString()},{"fee",QString()},{"note",QString()},{"doubleSpendSeen",false},
            {"confirmations",scannedBlocks>0?scannedBlocks:qint64(-1)},{"maturityRemaining",qint64(-1)},{"additionalLock",false}};
    };
    for (const auto &name:{"in","out","pending","pool","failed"}) {
        const QString category=QString::fromLatin1(name);
        const bool confirmed=category=="in" || category=="out";
        const bool incoming=category=="in" || category=="pool";
        for (const auto &value:transfers.value(category).toArray()) {
            const auto transfer=value.toObject();
            const auto height=confirmed?transfer.value("height").toInteger(-1):-1;
            const auto id=transfer.value("txid").toString();
            const auto timestamp=transfer.value("timestamp").toInteger();
            const auto atoms=transfer.value("amount").toInteger(-1);
            if (category=="in" && height==0 && id==QLatin1String(cath_mainnet::genesis_transaction)) {
                genesis=genesisRow(id,atoms,timestamp);continue;
            }
            const bool mined=transfer.value("type").toString()=="block";
            const QString kind=mined?tr("Těžební odměna"):category=="in"?tr("Příjem"):
                category=="out"?tr("Odesláno"):category=="failed"?tr("Platba selhala"):tr("Čeká na potvrzení");
            auto account=transfer.value("address").toString();
            if (!historyAddress(account)) account.clear();
            auto destinations=historyDestinations(transfer.value("destinations").toArray());
            QString source=QStringLiteral("native");
            const auto receipt=receipts.value(id).toObject();
            if (incoming) {
                destinations={};
                if (!account.isEmpty() && atoms>=0)
                    destinations.append(QJsonObject{{"address",account},{"amount",atoms}});
            } else {
                if (account.isEmpty() && historyAddress(receipt.value("owner").toString())) account=receipt.value("owner").toString();
                if (destinations.isEmpty()) {
                    destinations=historyDestinations(receipt.value("destinations").toArray());
                    source=QStringLiteral("local");
                }
            }
            if (destinations.isEmpty()) source.clear();
            const auto fee=transfer.value("fee").toInteger(-1);
            QVariantMap row{{"kind",kind},{"category",category},{"height",height},{"id",id},{"timestamp",timestamp},
                {"amount",amountText(atoms)},{"variableSymbol",cath_vs::decode(transfer.value("payment_id").toString())},
                {"incoming",incoming},{"failed",category=="failed"},{"mining",mined},
                {"sourceAddress",incoming?ownSources.value(id):account},{"accountAddress",account},
                {"destinations",displayDestinations(destinations)},{"destinationSource",source},
                {"fee",fee>=0?amountText(fee):QString()},{"note",transfer.value("note").toString()},
                {"doubleSpendSeen",transfer.value("double_spend_seen").toBool()}};
            const qint64 count=!confirmed?0:scannedBlocks<1 || height<0?-1:qMax(qint64(0),scannedBlocks-height);
            row["confirmations"]=count;
            const qint64 maturity=mined?60:10;
            row["maturityRemaining"]=(category=="failed" || count<0)?-1:qMax(qint64(0),maturity-count);
            row["additionalLock"]=confirmed && count>=maturity && transfer.value("locked").toBool();
            recent.append({timestamp,row});
        }
    }
    if (genesis.isEmpty()) {
        for (const auto &value:outputs) {
            const auto output=value.toObject();
            const auto id=output.value("tx_hash").toString();
            const qint64 amount=output.value("amount").toInteger(-1);
            if (output.value("block_height").toInteger(-1)==0 && id==QLatin1String(cath_mainnet::genesis_transaction) && amount>0) {
                genesis=genesisRow(id,amount,0);break;
            }
        }
    }
    std::stable_sort(recent.begin(),recent.end(),[](const Event &a,const Event &b){return a.timestamp>b.timestamp;});
    QVariantList history;
    history.reserve(recent.size()+1);
    for (const auto &event:recent) history.append(event.row);
    if (!genesis.isEmpty()) history.append(genesis);
    return history;
}
void NativeWallet::manaBalances(const QJsonObject &transfers) {
    call("incoming_transfers",{{"transfer_type","all"},{"account_index",0}},[this,transfers](QJsonObject r){
        m_history = transferHistory(transfers, r.value("transfers").toArray(),m_walletBlocks,m_historyReceipts);
        emit historyLoaded();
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
        const auto saveVerified=[this] {
            call("store", {}, [this](QJsonObject){ finishSync(true); }, [this]{ finishSync(false); });
        };
        // A founder cache can falsely show the old 150M output as spendable
        // even at the current block count. Check that specific output on-chain.
        if (genesisFounder()) {
            for (const auto &entry:r.value("transfers").toArray()) {
                const auto o=entry.toObject();
                if (o.value("tx_hash").toString()!=QLatin1String(cath_mainnet::genesis_transaction) ||
                    o.value("block_height").toInteger(-1)!=0 || o.value("spent").toBool(true)) continue;
                checkGenesisInput(o.value("key_image").toString(),[this,saveVerified](int status) {
                    if (status==0) saveVerified();
                    else if (status==1) {
                        syncFailed(tr("Genesis už je utracený. Oprav historii peněženky."));
                        syncTimer.start(15000);
                    } else syncFailed(tr("Stav Genesis v blockchainu nelze ověřit."));
                });
                return;
            }
        }
        saveVerified();
    },[this,transfers]{
        m_history = transferHistory(transfers, {},m_walletBlocks,m_historyReceipts);
        m_manaAvailable.clear();m_manaConfirmed.clear();
        finishSync(false);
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
            {"fee",pending.value("fee").toString()},{"id",pending.value("id").toString()},{"committed",committed},{"partCount",pending.value("parts").toArray().size()},
            {"partNumber",pending.value("partIndex").toInt()+1},{"variableSymbol",pending.value("variableSymbol").toString()},
            {"kind",pending.value("kind").toString()}, {"days",pending.value("days").toInt()},
            {"recipients",pending.value("recipients").toArray().toVariantList()},
            {"altarOffering",pending.value("altarOffering").toString()},
            {"hasVoice",pending.contains("hasAudio") ? pending.value("hasAudio").toBool() : pending.value("voice").isObject()},
            {"hasMessage",pending.value("hasMessage").toBool()}};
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
void NativeWallet::prepare(const QString &recipient,const QString &amount,const QString &symbol,const QString &message) {
    if (!isOpen() || m_busy || !pending.isEmpty()) return;
    m_lastTx.clear();
    const auto value=parseAmount(amount);
    const auto dest=recipient.trimmed();
    if (value<=0 || dest.isEmpty()) {fail(tr("Zadej nativní adresu příjemce a kladnou částku s nejvýše osmi desetinnými místy."));return;}
    preparePayment(dest, value, symbol, {}, message.isEmpty() ? QJsonObject{} : QJsonObject{{"text",message}});
}
void NativeWallet::prepareBatch(const QString &input) {
    if (!isOpen() || m_busy || !pending.isEmpty()) return;
    if (!syncReady()) { fail(tr("Nejprve dokonči synchronizaci peněženky.")); return; }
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
             if ((!result.value("valid").toBool() || result.value("nettype").toString()!="mainnet") || result.value("integrated").toBool()) {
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
void NativeWallet::prepareWithVoice(const QString &recipient, const QString &amount, const QString &symbol,
                                    const QByteArray &data, const QString &format, const QString &message) {
    if (!isOpen() || busy() || !pending.isEmpty()) return;
    const auto value = parseAmount(amount);
    const auto dest = recipient.trimmed();
    if (value <= 0 || dest.isEmpty()) { fail(tr("Zadej adresu příjemce a kladnou částku.")); return; }
    if (!cath_voice::validMedia(data,format)) {
        fail(tr("Nahrávku nelze přiložit. Nahraj ji znovu nebo ji odeber.")); return;
    }
    preparePayment(dest, value, symbol, {}, {{"data", QString::fromLatin1(data.toBase64())}, {"format", format}, {"text",message}});
}
void NativeWallet::preparePayment(const QString &dest, qint64 value, const QString &symbol, const QString &offering,
                                  const QJsonObject &voice) {
    if (!syncReady()) { fail(tr("Nejprve dokonči synchronizaci peněženky.")); return; }
    const QString vs = symbol.trimmed();
    const QString pid = cath_vs::encode(vs);
    if (!vs.isEmpty() && pid.isEmpty()) { fail(tr("Variabilní symbol musí obsahovat 1 až 10 číslic.")); return; }
    m_busy=true;m_status=tr("Připravuji platbu a počítám síťový poplatek…");emit changed();
    call("validate_address", {{"address",dest},{"any_net_type",false},{"allow_openalias",false}},
         [this,dest,value,vs,pid,offering,voice](QJsonObject valid) {
        if (!valid.value("valid").toBool() || valid.value("nettype").toString()!="mainnet") { fail(tr("Neplatná adresa CATH.")); return; }
        if (!offering.isEmpty() && (valid.value("integrated").toBool() || valid.value("subaddress").toBool())) {
            fail(tr("Oltář potřebuje hlavní příjmovou adresu CATH."));
            return;
        }
        if (!voice.isEmpty() && valid.value("subaddress").toBool()) {
            fail(tr("Pro zprávu nebo zvuk použij hlavní příjmovou adresu CATH.")); return;
        }
        if (valid.value("integrated").toBool()) {
            call("split_integrated_address",{{"integrated_address",dest}},[this,dest,value,vs,offering,voice](QJsonObject info) {
                const QString embedded = cath_vs::decode(info.value("payment_id").toString());
                if (!vs.isEmpty() && vs != embedded) { fail(tr("Variabilní symbol nesouhlasí s adresou příjemce.")); return; }
                if (voice.isEmpty()) prepareTransfer(dest,dest,value,embedded,offering);
                else attachVoice(dest, dest, info.value("standard_address").toString(), value, embedded, voice);
            });
        } else if (vs.isEmpty()) {
            if (voice.isEmpty()) prepareTransfer(dest,dest,value,{},offering);
            else attachVoice(dest, dest, dest, value, {}, voice);
        } else if (valid.value("subaddress").toBool()) {
            fail(tr("Pro platbu s variabilním symbolem použij hlavní adresu příjemce."));
        } else {
            call("make_integrated_address",{{"standard_address",dest},{"payment_id",pid}},[this,dest,value,vs,pid,offering,voice](QJsonObject info) {
                const QString integrated = info.value("integrated_address").toString();
                if (integrated.isEmpty() || info.value("payment_id").toString() != pid) {
                    fail(tr("Adresu s variabilním symbolem se nepodařilo vytvořit.")); return;
                }
                if (voice.isEmpty()) prepareTransfer(integrated,dest,value,vs,offering);
                else attachVoice(integrated, dest, dest, value, vs, voice);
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
    details["historyDestinations"]=destinations;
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
         }, {}, [this, destinations, total, details, batch](int code) {
              // A normal transfer is always prepared without relay. Only the native size error
              // permits a second preparation, with the original destination and payment ID.
              if (code == -18 && !batch && destinations.size()==1 && !details.contains("altarOffering") && !details.contains("voice")) {
                  prepareSplitPayment(destinations,total,details);
                  return;
              }
              if (code == -19 && genesisFounder()) {
                  fail(tr("Genesis potřebuje nejprve převod na vlastní adresu. Použij Připravit převod Genesis."));
                  return;
              }
              fail((batch ? tr("Hromadnou platbu nelze sestavit jako jednu transakci. Zkontroluj dostupný zůstatek nebo zkrať seznam.")
                          : tr("Platbu se nepodařilo připravit. Ověř adresu, spojení a dostupný zůstatek včetně poplatku."))
                   + (code ? QStringLiteral(" (RPC %1)").arg(code) : QString()));
          });
}
void NativeWallet::prepareSplitPayment(const QJsonArray &destinations, qint64 total, QJsonObject details) {
    details["historyDestinations"]=destinations;
    m_status=tr("Připravuji části velké platby a počítám celkový poplatek…");
    emit changed();
    call("transfer_split",{{"destinations",destinations},{"account_index",0},{"do_not_relay",true},{"get_tx_metadata",true}},
         [this,total,details](QJsonObject result) mutable {
             qint64 fees=0;
             const auto parts=cath_split::decode(result,total,fees);
             if (parts.isEmpty()) { fail(tr("Údaje připravené platby se neshodují.")); return; }
             details["owner"]=m_address;
             details["totalAtoms"]=total;
             details["feeAtoms"]=fees;
             details["amount"]=amountText(total);
             details["fee"]=amountText(fees);
             details["parts"]=parts;
             cath_split::selectPart(details,0);
             if (QJsonDocument(details).toJson(QJsonDocument::Compact).size()>cath_split::journalLimit) {
                 fail(tr("Platba je pro místní záznam příliš velká. Zkus menší částku.")); return;
             }
             pending=details;
             finish(tr("Před odesláním ověř příjemce, částku a poplatek."));
         },{},[this](int code){
             fail(tr("Velkou platbu se nepodařilo připravit.")+QStringLiteral(" (RPC %1)").arg(code));
         });
}

bool NativeWallet::writeRelayJournal(const QJsonObject &record) {
    const auto bytes=QJsonDocument(record).toJson(QJsonDocument::Compact);
    QSaveFile file(dir.filePath("relay.json"));
    if (bytes.size()>cath_split::journalLimit || !file.open(QIODevice::WriteOnly) ||
        !file.setPermissions(QFile::ReadOwner|QFile::WriteOwner)) return false;
    return file.write(bytes)==bytes.size() && file.commit();
}

// Prepare only the original unspent genesis output. Broadcast requires the
// existing explicit send confirmation, just like every other payment.
void NativeWallet::prepareGenesisMigration() {
    if (!isOpen() || busy() || !pending.isEmpty() || !genesisFounder()) return;
    if (!syncReady()) {
        fail(tr("Nejprve dokonči synchronizaci peněženky.")); return;
    }
    constexpr qint64 genesisAmount = 15000000000000000LL;
    const QRegularExpression hex64(QStringLiteral("^[0-9a-fA-F]{64}$"));
    m_busy = true;
    m_status = tr("Ověřuji původní výstup Genesis…");
    emit changed();
    call("incoming_transfers", {{"transfer_type","available"},{"account_index",0}},
         [this, hex64](QJsonObject owned) {
        QString genesisImage;
        for (const auto &entry : owned.value("transfers").toArray()) {
            const auto o = entry.toObject();
            if (o.value("tx_hash").toString() != QLatin1String(cath_mainnet::genesis_transaction)) continue;
            const QString image = o.value("key_image").toString();
            if (!genesisImage.isEmpty() || o.value("amount").toInteger(-1) != genesisAmount ||
                o.value("block_height").toInteger(-1) != 0 ||
                o.value("spent").toBool(true) || o.value("frozen").toBool(true) ||
                !o.value("unlocked").toBool() || !hex64.match(image).hasMatch()) {
                fail(tr("Výstup Genesis není možné bezpečně převést.")); return;
            }
            genesisImage = image;
        }
        if (genesisImage.isEmpty()) {
            fail(tr("Žádný původní dostupný výstup Genesis. Další převod není potřeba.")); return;
        }
        checkGenesisInput(genesisImage,[this,genesisImage](int status) {
            if (status == 0) { sweepGenesis(genesisImage); return; }
            if (status == 1) {
                finish(tr("Genesis už je potvrzeně utracený. Použij Opravit historii peněženky."));
                m_balanceBlocks=-1;
                m_forceScan=m_forceBalance=true;
                m_syncStatus=tr("Historie Genesis vyžaduje opravu.");
                emit syncChanged();
            } else fail(tr("Stav původního výstupu Genesis nelze ověřit. Nic nebylo připraveno."));
        });
    });
}

void NativeWallet::sweepGenesis(const QString &genesisImage) {
    constexpr qint64 genesisAmount=15000000000000000LL;
    const QRegularExpression hex64(QStringLiteral("^[0-9a-f]{64}$"));
    call("sweep_dust", {{"do_not_relay",true},{"get_tx_metadata",true},{"get_tx_keys",false},{"get_tx_hex",false}},
             [this, genesisImage, hex64](QJsonObject result) {
            const auto ids = result.value("tx_hash_list").toArray();
            const auto metas = result.value("tx_metadata_list").toArray();
            const auto amounts = result.value("amount_list").toArray();
            const auto fees = result.value("fee_list").toArray();
            const auto spent = result.value("spent_key_images_list").toArray();
            if (ids.size()!=1 || metas.size()!=1 || amounts.size()!=1 || fees.size()!=1 || spent.size()!=1) {
                fail(tr("Genesis: jádro nevrátilo přesně jednu bezpečnou transakci.")); return;
            }
            const auto inputs = spent.at(0).toObject().value("key_images").toArray();
            const QString id = ids.at(0).toString();
            const QString metadata = metas.at(0).toString();
            const qint64 amount = amounts.at(0).toInteger(-1), fee = fees.at(0).toInteger(-1);
            // sweep_dust routes to this wallet's own primary address.
            // Reject additional inputs, split transactions and mismatched sums.
            if (inputs.size()!=1 || inputs.at(0).toString()!=genesisImage ||
                !hex64.match(id).hasMatch() || metadata.isEmpty() ||
                metadata.size()%2 || !QRegularExpression(QStringLiteral("^[0-9a-fA-F]+$")).match(metadata).hasMatch() ||
                amount<=0 || amount>genesisAmount || fee<0 || fee!=genesisAmount-amount) {
                fail(tr("Genesis: nesouhlasí vstup, částka nebo síťový poplatek.")); return;
            }
            pending = {{"kind","genesis-migration"},{"recipient",m_address},{"owner",m_address},
                       {"id",id},{"metadata",metadata},{"amount",amountText(amount)},{"fee",amountText(fee)}};
            finish(tr("Převod Genesis na vlastní adresu. Ověř částku a poplatek; nic zatím nebylo odesláno."));
        }, {}, [this](int code) {
            fail(tr("Převod Genesis nelze připravit.") + QStringLiteral(" (RPC %1)").arg(code));
        });
}

void NativeWallet::publicRead(const QString &route, const QJsonObject &body, Result next) {
    const auto generation=epoch;
    auto guarded=[this,generation,next=std::move(next)](QJsonObject result) {
        if (generation==epoch && isOpen()) next(result);
    };
    if (m_testPublicRead) m_testPublicRead(route,body,std::move(guarded));
    else bridge.publicRead(route,body,std::move(guarded));
}

void NativeWallet::checkGenesisInput(const QString &image, std::function<void(int)> next) {
    if (!QRegularExpression(QStringLiteral("^[0-9a-f]{64}$")).match(image).hasMatch()) {
        next(-1); return;
    }
    publicRead("is_key_image_spent",{{"key_images",QJsonArray{image}}},
        [next=std::move(next)](QJsonObject result) {
            const auto spent=result.value("spent_status").toArray();
            const int status=spent.size()==1 ? spent.at(0).toInt(-1) : -1;
            next(result.value("status").toString()=="OK" && status>=0 && status<=2 ? status : -1);
        });
}

void NativeWallet::recoverGenesisMigration() {
    if (!isOpen() || busy() || !committed || !genesisFounder() ||
        pending.value("kind").toString()!="genesis-migration" ||
        pending.value("owner").toString()!=m_address || pending.value("recipient").toString()!=m_address) return;
    const QString id=pending.value("id").toString();
    const QRegularExpression hex64(QStringLiteral("^[0-9a-f]{64}$"));
    if (!hex64.match(id).hasMatch()) { fail(tr("Záznam Genesis nelze ověřit.")); return; }
    m_busy=true;
    m_status=tr("Ověřuji převod Genesis v blockchainu…");
    emit changed();
    publicRead("get_transactions",{{"txs_hashes",QJsonArray{id}},{"decode_as_json",false}},
        [this,id,hex64](QJsonObject result) {
            if (result.value("status").toString()!="OK") { fail(tr("Stav převodu Genesis nelze ověřit.")); return; }
            const auto txs=result.value("txs").toArray();
            if (txs.size()==1 && txs.at(0).toObject().value("tx_hash").toString()==id) {
                const auto t=txs.at(0).toObject();
                if (t.value("in_pool").toBool(true) || t.value("confirmations").toInteger(0)<1 ||
                    t.value("double_spend_seen").toBool(true)) {
                    fail(tr("Převod Genesis zatím čeká na potvrzení.")); return;
                }
                finishRecoveredGenesis(true); return;
            }
            const auto missed=result.value("missed_tx").toArray();
            if (!txs.isEmpty() || missed.size()!=1 || missed.at(0).toString()!=id) {
                fail(tr("Stav převodu Genesis nelze ověřit.")); return;
            }
            // Only a missing founder migration may be archived, and only if its
            // sole original genesis output is independently confirmed spent.
            call("incoming_transfers",{{"transfer_type","all"},{"account_index",0}},
                 [this,hex64](QJsonObject owned) {
                    QString image;
                    for (const auto &entry:owned.value("transfers").toArray()) {
                        const auto o=entry.toObject();
                        if (o.value("tx_hash").toString()!=QLatin1String(cath_mainnet::genesis_transaction)) continue;
                        const auto candidate=o.value("key_image").toString();
                        if (!image.isEmpty() || o.value("amount").toInteger(-1)!=15000000000000000LL ||
                            o.value("block_height").toInteger(-1)!=0 || !hex64.match(candidate).hasMatch()) {
                            fail(tr("Záznam Genesis nelze ověřit.")); return;
                        }
                        image=candidate;
                    }
                    if (image.isEmpty()) { fail(tr("Původní výstup Genesis nebyl nalezen. Záznam zůstává zachován.")); return; }
                    checkGenesisInput(image,[this](int status) {
                        if (status==1) finishRecoveredGenesis(false);
                        else fail(tr("Původní výstup není potvrzeně utracený. Záznam zůstává zachován."));
                    });
                 });
        });
}

void NativeWallet::finishRecoveredGenesis(bool sameTransaction) {
    const auto id=pending.value("id").toString();
    const auto archive=dir.filePath("relay-genesis-"+id+".json");
    const auto original=dir.filePath("relay.json");
    // Preserve the signed local journal; never re-broadcast it or delete it.
    if (QFileInfo::exists(archive) || !QFile::rename(original,archive)) {
        fail(tr("Záznam převodu Genesis nelze bezpečně archivovat.")); return;
    }
    if (sameTransaction) m_lastTx=id;
    pending={};committed=false;
    startHistoryRepair();
}

void NativeWallet::repairHistory() {
    if (!isOpen() || busy()) return;
    if (committed && pending.value("kind").toString()=="genesis-migration") {
        recoverGenesisMigration(); return;
    }
    if (!pending.isEmpty()) { fail(tr("Nejprve vyřeš rozpracovanou platbu.")); return; }
    startHistoryRepair();
}

void NativeWallet::startHistoryRepair() {
    m_busy=true;
    m_balanceBlocks=-1;
    m_syncStatus=tr("Opravuji historii peněženky…");
    m_status=m_syncStatus;
    emit syncChanged();
    emit changed();
    if (genesisFounder()) {repairFounderHistory();return;}
    startSoftHistoryRepair();
}

void NativeWallet::historyRepairFailed(const QString &message) {
    m_balanceBlocks=-1;
    m_syncStatus=message;
    m_forceScan=m_forceBalance=true;
    emit syncChanged();
    fail(message);
}

bool NativeWallet::matchesFounderMigration(const QJsonObject &tx,const QString &image,qint64 &amount) {
    constexpr qint64 principal=15000000000000000LL;
    if (tx.value("tx_hash").toString()!=QLatin1String(cath_mainnet::founder_migration) ||
        tx.value("in_pool").toBool(true) || tx.value("double_spend_seen").toBool(true) ||
        tx.value("confirmations").toInteger(0)<10 || tx.value("block_height").toInteger(-1)!=1485) return false;
    const auto decoded=QJsonDocument::fromJson(tx.value("as_json").toString().toUtf8()).object();
    const auto vin=decoded.value("vin").toArray();
    const auto key=vin.size()==1?vin.at(0).toObject().value("key").toObject():QJsonObject{};
    const auto fee=decoded.value("rct_signatures").toObject().value("txnFee").toInteger(-1);
    if (decoded.value("version").toInt()!=2 || decoded.value("vout").toArray().size()!=2 ||
        key.value("amount").toInteger(-1)!=principal || key.value("k_image").toString()!=image ||
        key.value("key_offsets").toArray().size()!=1 || fee<0 || fee>=principal) return false;
    amount=principal-fee;
    return true;
}

bool NativeWallet::verifiedFounderOutputs(const QJsonArray &outputs,const QString &image,qint64 amount) {
    bool genesisSpent=false;
    qint64 received=0;
    for (const auto &entry:outputs) {
        const auto o=entry.toObject();
        const auto id=o.value("tx_hash").toString();
        if (id==QLatin1String(cath_mainnet::genesis_transaction)) {
            if (o.value("key_image").toString()!=image || o.value("block_height").toInteger(-1)!=0 ||
                o.value("amount").toInteger(-1)!=15000000000000000LL || !o.value("spent").toBool()) return false;
            genesisSpent=true;
        }
        if (id==QLatin1String(cath_mainnet::founder_migration)) {
            const auto part=o.value("amount").toInteger(-1);
            if (o.value("block_height").toInteger(-1)!=1485 || part<0 || part>amount-received) return false;
            received+=part;
        }
    }
    return genesisSpent && received==amount && amount>0;
}

void NativeWallet::repairFounderHistory() {
    call("incoming_transfers",{{"transfer_type","all"},{"account_index",0}},[this](QJsonObject owned) {
        QString image;
        for (const auto &entry:owned.value("transfers").toArray()) {
            const auto o=entry.toObject();
            if (o.value("tx_hash").toString()!=QLatin1String(cath_mainnet::genesis_transaction)) continue;
            const auto candidate=o.value("key_image").toString();
            if (!image.isEmpty() || o.value("amount").toInteger(-1)!=15000000000000000LL ||
                o.value("block_height").toInteger(-1)!=0 ||
                !QRegularExpression(QStringLiteral("^[0-9a-f]{64}$")).match(candidate).hasMatch()) {
                historyRepairFailed(tr("Původní výstup Genesis nelze ověřit."));return;
            }
            image=candidate;
        }
        if (image.isEmpty()) {historyRepairFailed(tr("Původní výstup Genesis nebyl nalezen. Záznam zůstává zachován."));return;}
        checkGenesisInput(image,[this,image](int status) {
            if (status==0) {startSoftHistoryRepair();return;}
            if (status!=1) {historyRepairFailed(tr("Stav Genesis v blockchainu nelze ověřit."));return;}
            scanFounderMigration(image);
        });
    },[this]{historyRepairFailed(tr("Původní výstup Genesis nelze ověřit."));});
}

void NativeWallet::scanFounderMigration(const QString &image) {
    const QString id=QString::fromLatin1(cath_mainnet::founder_migration);
    m_status=tr("Načítám potvrzenou Genesis transakci…");
    m_syncStatus=m_status;emit syncChanged();emit changed();
    publicRead("get_transactions",{{"txs_hashes",QJsonArray{id}},{"decode_as_json",true}},
        [this,image,id](QJsonObject result) {
            const auto txs=result.value("txs").toArray();
            qint64 amount=0;
            if (result.value("status").toString()!="OK" || txs.size()!=1 ||
                !matchesFounderMigration(txs.at(0).toObject(),image,amount)) {
                historyRepairFailed(tr("Potvrzenou Genesis transakci nelze bezpečně ověřit."));return;
            }
            // Store and preserve a private encrypted cache backup before the
            // native scan detaches and reprocesses its local transaction history.
            call("store",{},[this,image,id,amount](QJsonObject) {
                const auto cache=dir.filePath("cath");
                const QFileInfo original(cache);
                const auto backup=dir.filePath("cath.before-genesis-scan-"+QString::number(QDateTime::currentMSecsSinceEpoch()));
                if (!original.isFile() || original.isSymLink() || !QFile::copy(cache,backup)) {
                    historyRepairFailed(tr("Před opravou se nepodařilo zálohovat historii peněženky."));return;
                }
                call("scan_tx",{{"txids",QJsonArray{id}}},[this,image,id,amount](QJsonObject) {
                    // Native key ownership and exact atomic amount, not the
                    // public transaction ID, determine whether recovery worked.
                    call("incoming_transfers",{{"transfer_type","all"},{"account_index",0}},
                        [this,image,id,amount](QJsonObject owned) {
                            if (!verifiedFounderOutputs(owned.value("transfers").toArray(),image,amount)) {
                                historyRepairFailed(tr("Jádro zatím neověřilo vlastnictví převedených Genesis mincí."));return;
                            }
                            call("store",{},[this,id](QJsonObject) {
                                m_lastTx=id;
                                m_walletBlocks=m_balanceBlocks=-1;
                                finish(tr("Genesis transakce byla ověřena a načtena. Ověřuji zůstatek."));
                                refresh();
                            },[this]{historyRepairFailed(tr("Opravenou historii nelze uložit."));});
                        },[this]{historyRepairFailed(tr("Opravenou historii nelze ověřit."));});
                },{},[this](int code) {
                    historyRepairFailed(tr("Přímé načtení Genesis selhalo.")+QStringLiteral(" (RPC %1)").arg(code));
                });
            },[this]{historyRepairFailed(tr("Před opravou se nepodařilo uložit peněženku."));});
        });
}

void NativeWallet::startSoftHistoryRepair() {
    // Preserve the existing soft native rescan for an unmigrated wallet.
    call("store",{},[this](QJsonObject) {
        call("rescan_blockchain",{{"hard",false}},[this](QJsonObject) {
            call("store",{},[this](QJsonObject) {
                finish(tr("Historie byla znovu načtena. Ověřuji zůstatek."));
                m_walletBlocks=m_balanceBlocks=-1;
                refresh();
            },[this]{ fail(tr("Opravenou historii nelze uložit.")); });
        },{},[this](int code){
            fail(tr("Oprava historie selhala.")+QStringLiteral(" (RPC %1)").arg(code));
            m_forceScan=m_forceBalance=true;
            emit syncChanged();
        });
    },[this]{ fail(tr("Před opravou se nepodařilo uložit peněženku.")); });
}


void NativeWallet::cancelReview() { if (!m_busy && !committed) {pending={};m_status.clear();emit changed();} }
void NativeWallet::send() {
    if (!isOpen() || pending.isEmpty() || m_busy) return;
    if (committed && pending.value("kind").toString()=="genesis-migration") { recoverGenesisMigration(); return; }
    if (!committed) {
        if (!writeRelayJournal(pending)) {fail(tr("Platbu se nepodařilo bezpečně uložit."));return;}
        committed=true;
    }
    relayPendingPayment();
}
void NativeWallet::relayPendingPayment() {
    if (!isOpen() || !committed || pending.isEmpty()) return;
    // Only the bytes already approved and journaled by the user are retried.
    // A new transfer is never constructed by the recovery worker.
    m_busy=true;m_status=tr("Předávám podepsanou platbu uzlu…");emit changed();
    m_nextPendingCheck=QDateTime::currentSecsSinceEpoch()+30;
    call("relay_tx",{{"hex",pending["metadata"]}},[this](QJsonObject r){
        if (r.value("tx_hash")!=pending["id"]) {recoverRelay();return;} accepted();
    },{},[this](int code){
        ++m_relayFailures;
        m_nextRelayAttempt=QDateTime::currentSecsSinceEpoch()+qMin(300,30*(1<<qMin(m_relayFailures,3)));
        recoverRelay(code);
    });
}
int NativeWallet::verifiedPendingState(const QString &id,const QJsonObject &response) {
    static const QRegularExpression hex(QStringLiteral("\\A[0-9a-f]{64}\\z"));
    if (!hex.match(id).hasMatch() || response.value("status").toString()!="OK") return -1;
    const auto txs=response.value("txs").toArray();
    if (txs.size()==1) {
        if (!response.value("missed_tx").toArray().isEmpty()) return -1;
        const auto tx=txs.first().toObject();
        if (tx.value("tx_hash").toString()!=id || !tx.value("in_pool").isBool() ||
            !tx.value("double_spend_seen").isBool() || tx.value("double_spend_seen").toBool()) return -1;
        if (tx.value("in_pool").toBool()) return tx.value("confirmations").toInteger(0)==0 ? 1 : -1;
        if (tx.value("confirmations").toInteger(-1)>0 && tx.value("block_height").toInteger(-1)>=0) return 2;
        return -1;
    }
    if (txs.isEmpty() && response.value("missed_tx").toArray()==QJsonArray{id}) return 0;
    return -1;
}
bool NativeWallet::hasOutgoingTransfer(const QString &id, const QJsonObject &response, bool confirmedOnly) {
    if (!QRegularExpression(QStringLiteral("\\A[0-9a-f]{64}\\z")).match(id).hasMatch()) return false;
    const auto matches = [&](const QJsonValue &value) {
        const auto tx = value.toObject();
        const auto type = tx.value("type").toString();
        return tx.value("txid").toString() == id &&
            (type == QStringLiteral("out") || (!confirmedOnly && type == QStringLiteral("pending")));
    };
    if (matches(response.value("transfer"))) return true;
    // Native RPC puts incoming self-payment rows before the outgoing row.
    // Check all native-owned entries before deciding that the payment is unknown.
    for (const auto &entry : response.value("transfers").toArray())
        if (matches(entry)) return true;
    return false;
}

void NativeWallet::setLocalNodeEndpoint(const QString &endpoint) {
    bridge.setLocalEndpoint(endpoint);
}

void NativeWallet::recoverRelay(int code,bool retryWhenMissing) {
    const auto id=pending.value("id").toString();
    publicRead("get_transactions",{{"txs_hashes",QJsonArray{id}},{"decode_as_json",false}},
               [this,id,code,retryWhenMissing](QJsonObject response) {
        if (pending.value("id").toString()!=id) return;
        const int state=verifiedPendingState(id,response);
        if (state>0) {
            // Seeing a transaction at the gateway is not enough to release the
            // local payment barrier: the native cache must know its spent inputs.
            const auto stillPending=[this] {
                fail(tr("Síť transakci eviduje. Peněženka ověřuje místní záznam a použití mincí; kontrola pokračuje automaticky."));
            };
            const auto refreshKnown=[this,id,state,stillPending] {
                if (state!=2) { stillPending(); return; }
                call("scan_tx",{{"txids",QJsonArray{id}}},[this,id,stillPending](QJsonObject) {
                    call("get_transfer_by_txid",{{"txid",id}},[this,id,stillPending](QJsonObject r) {
                        if (hasOutgoingTransfer(id,r,true)) accepted();
                        else stillPending();
                    },stillPending);
                },stillPending);
            };
            call("get_transfer_by_txid",{{"txid",id}},[this,id,refreshKnown](QJsonObject r) {
                if (hasOutgoingTransfer(id,r)) accepted();
                else refreshKnown();
            },refreshKnown);
            return;
        }
        if (state==0 && retryWhenMissing && QDateTime::currentSecsSinceEpoch()>=m_nextRelayAttempt) {
            relayPendingPayment(); return;
        }
        fail((state==0 ? tr("Uzel platbu zatím neeviduje. Stejnou podepsanou transakci peněženka znovu předá automaticky.")
                      : tr("Stav platby zatím nelze ověřit. Záznam zůstává uložený a kontrola pokračuje automaticky."))
             +(code ? QStringLiteral(" (RPC %1)").arg(code) : QString()));
    });
}
void NativeWallet::checkPendingPayment() {
    if (!isOpen() || busy() || !committed || pending.isEmpty()) return;
    if (pending.value("kind").toString()=="genesis-migration") { recoverGenesisMigration(); return; }
    m_busy=true;
    m_status=tr("Ověřuji stav původní transakce v síti…");
    m_nextPendingCheck=QDateTime::currentSecsSinceEpoch()+30;
    emit changed();
    recoverRelay();
}
void NativeWallet::maybeRecoverPayment() {
    const auto now=QDateTime::currentSecsSinceEpoch();
    if (!syncReady() || busy() || !committed || pending.isEmpty() || now<m_nextPendingCheck) return;
    m_nextPendingCheck=now+30;
    if (pending.value("kind").toString()=="genesis-migration") { recoverGenesisMigration(); return; }
    m_busy=true; emit changed();
    recoverRelay(0,true);
}
void NativeWallet::copyHistoryAddress(const QString &address) {
    if (isOpen() && historyAddress(address)) QGuiApplication::clipboard()->setText(address);
}
void NativeWallet::checkRecipient(const QString &input) {
    if (!isOpen() || busy()) return;
    const auto address=input.trimmed();
    m_recipientValidation={{"address",address},{"state",QStringLiteral("invalid")}};
    if (!historyAddress(address)) {emit changed();return;}
    m_busy=true;
    m_recipientValidation["state"]=QStringLiteral("checking");
    emit changed();
    const auto failed=[this,address]{
        m_recipientValidation={{"address",address},{"state",QStringLiteral("unavailable")}};
        m_busy=false;emit changed();
    };
    call("validate_address",{{"address",address},{"any_net_type",false},{"allow_openalias",false}},
        [this,address](QJsonObject result){
            const bool valid=result.value("valid").toBool() && result.value("nettype").toString()=="mainnet";
            m_recipientValidation={{"address",address},{"state",valid?QStringLiteral("valid"):QStringLiteral("invalid")}};
            m_busy=false;emit changed();
        },failed);
}
void NativeWallet::copyTransactionId(const QString &id) {
    static const QRegularExpression hex(QStringLiteral("\\A[0-9a-f]{64}\\z"));
    if (isOpen() && hex.match(id).hasMatch()) QGuiApplication::clipboard()->setText(id);
}
void NativeWallet::accepted() {
    // Retain relay.json until the native cache and attachment outbox are durable.
    saveAcceptedHistory([this]{
        call("store",{},[this](QJsonObject){finishAccepted();},[this]{
            fail(tr("Uzel platbu přijal. Uložení peněženky ještě není potvrzené; ověření se zopakuje automaticky."));
        });
    });
}
void NativeWallet::finishAccepted() {
    const auto parts=pending.value("parts").toArray();
    const int next=pending.value("partIndex").toInt()+1;
    if (!parts.isEmpty() && next<parts.size()) {
        // The native wallet cache was stored before entering this function. Advance the
        // on-disk cursor before relaying the next signed transaction.
        auto record=pending;
        cath_split::selectPart(record,next);
        if (!writeRelayJournal(record)) {fail(tr("Platbu se nepodařilo bezpečně uložit."));return;}
        pending=record;
        m_relayFailures=0;
        m_nextRelayAttempt=0;
        relayPendingPayment();
        return;
    }
    if (!saveAcceptedVoice()) {
        fail(tr("Platba byla předána. Uložení zprávy nebo zvuku se dokončí automaticky; původní záznam zůstává zachovaný.")); return;
    }
    QJsonObject voice = pending.value("voice").toObject();
    voice.insert("id", pending.value("id"));
    m_lastTx=pending.value("id").toString();
    if (!QFile::remove(dir.filePath("relay.json"))) { fail(tr("Platba byla předána. Záznam o předání se nepodařilo uzavřít."));return; }
    m_altarReceipt=pending.value("altarOffering").toString();
    pending={};committed=false;
    m_relayFailures=0;m_nextPendingCheck=m_nextRelayAttempt=0;
    finish(tr("Transakce předána uzlu. Čeká na potvrzení v bloku."));
    refresh();
    if (voice.contains("ciphertext")) uploadAcceptedVoice(voice);
}
void NativeWallet::lock() {
    ++epoch;hideWords();
    emit closed();
    syncTimer.stop();
    m_walletBlocks = m_networkBlocks = m_balanceBlocks = -1;
    m_syncRequest = m_forceBalance = m_forceScan = m_syncOwnsBusy = false;
    m_syncStatus.clear();
    m_voiceIds.clear();m_remoteVoiceIds.clear();m_voiceAttempted.clear();
    m_voiceIndexPending=false;m_nextVoiceIndex=0;
    m_nextAttachmentRetry=m_nextVoiceRegistration=0;m_attachmentRetryFailures=0;
    m_nextPendingCheck=m_nextRelayAttempt=0;m_relayFailures=0;
    m_contacts.clear();m_contactsStatus.clear();m_contactsPendingSuccess.clear();
    m_contactsBusy=m_contactsSavePending=false;emit contactsChanged();
    m_stakingReady = false;
    m_stakes.clear();
    emit syncChanged();
    const bool wasOpen=isOpen();
    m_genesisProof.clear(); m_genesisError.clear(); m_genesisSigning = false;
    ++invoiceRevision; m_invoiceAddress.clear();
    m_parishStatus.clear();m_manaSignature.clear();m_manaAvailable.clear();m_manaConfirmed.clear();m_address.clear();m_balance.clear();m_unlocked.clear();m_history.clear();m_historyReceipts={};m_recipientValidation.clear();m_historyReceiptWarning.clear();pending={};committed=false;
    wipe(verifier);wipe(sessionKey);m_lastTx.clear();m_altarReceipt.clear();m_busy=false;m_status.clear();
    auto old=std::move(session);
    if (process.state()!=QProcess::NotRunning) {
        process.terminate();
        if (!process.waitForFinished(3500)) {process.kill();process.waitForFinished(1500);}
    }
    local.clearAccessCache();loginUser.clear();loginPassword.fill(QChar(0));loginPassword.clear();
    bridge.stop();if (wasOpen) m_status=tr("Kniha je zavřená. Peněženka je zamčená.");emit changed();
}
