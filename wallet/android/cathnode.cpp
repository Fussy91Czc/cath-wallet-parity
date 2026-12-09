#include "cathnode.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QLockFile>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QProcessEnvironment>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTcpServer>
#if defined(Q_OS_ANDROID) && defined(CATH_ANDROID_EMBEDDED_NODE_SHA256)
#include <QJniObject>
#endif

namespace {
const QUrl manifestUrl(QStringLiteral("https://raw.githubusercontent.com/Fussy91Czc/cath-wallet-parity/main/node-updates/cath-node-updates-v1.json"));
const QString releaseBase(QStringLiteral("https://github.com/Fussy91Czc/cath-wallet-parity/releases/download/cath-node-v%1/"));
QString daemonName() {
#ifdef Q_OS_WIN
    return QStringLiteral("cathd.exe");
#else
    return QStringLiteral("cathd");
#endif
}
QString tarProgram() {
#ifdef Q_OS_WIN
    const auto p = QDir(qEnvironmentVariable("SystemRoot", "C:/Windows")).filePath("System32/tar.exe");
    return QFileInfo(p).isExecutable() ? p : QString();
#else
    for (const auto *p : {"/usr/bin/tar", "/bin/tar"}) if (QFileInfo(QString::fromLatin1(p)).isExecutable()) return QString::fromLatin1(p);
    return {};
#endif
}
QByteArray readFile(const QString &path, qint64 limit = 65536) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > limit) return {};
    return f.readAll();
}
bool writeFile(const QString &path, const QByteArray &data) {
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit();
}
QString fileHash(const QString &path) {
    QFile file(path); QCryptographicHash hash(QCryptographicHash::Sha256);
    return file.open(QIODevice::ReadOnly) && hash.addData(&file) ? QString::fromLatin1(hash.result().toHex()) : QString();
}
#if defined(Q_OS_ANDROID) && defined(CATH_ANDROID_EMBEDDED_NODE_SHA256)
QString embeddedDaemon() {
    const QJniObject context=QNativeInterface::QAndroidApplication::context();
    if (!context.isValid()) return {};
    const auto info=context.callObjectMethod("getApplicationInfo","()Landroid/content/pm/ApplicationInfo;");
    if (!info.isValid()) return {};
    const auto dir=info.getObjectField("nativeLibraryDir","Ljava/lang/String;").toString();
    if(dir.isEmpty() || !QDir::isAbsolutePath(dir))return {};
    return QDir(dir).filePath("libcathd_mainnet.so");
}
bool verifiedEmbeddedDaemon(const QString &program) {
    const QFileInfo info(program);
    return !program.isEmpty() && info.isFile() && info.isExecutable() && !info.isSymLink() &&
        info.size()>0 && info.size()<100*1024*1024 &&
        fileHash(program)==QLatin1String(CATH_ANDROID_EMBEDDED_NODE_SHA256);
}
#endif
QNetworkRequest downloadRequest(const QUrl &url) {
    QNetworkRequest req(url);
    req.setRawHeader("User-Agent", "CATH-Wallet-Node-Installer/1");
    req.setRawHeader("Accept", "application/octet-stream");
    // GitHub release assets redirect to its HTTPS object storage. The signed
    // manifest and payload hash remain authoritative across transport redirects.
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(30000);
    return req;
}
bool httpOk(QNetworkReply *reply) {
    return reply->error() == QNetworkReply::NoError
        && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200;
}
QProcessEnvironment runtimeEnvironment(const QString &bundle) {
    auto env = QProcessEnvironment::systemEnvironment();
#ifdef Q_OS_WIN
    const auto local = QDir::toNativeSeparators(QDir(bundle).filePath("bin"));
    env.insert("PATH", local + ";" + QDir::toNativeSeparators(QCoreApplication::applicationDirPath()) + ";" + env.value("PATH"));
#else
#ifdef Q_OS_ANDROID
    const auto libs = bundle;
#else
    const auto libs = QDir(bundle).filePath("lib");
#endif
    env.insert("LD_LIBRARY_PATH", libs + (env.value("LD_LIBRARY_PATH").isEmpty() ? QString() : ":" + env.value("LD_LIBRARY_PATH")));
#endif
    return env;
}
}

CathNodeHost::CathNodeHost(QObject *parent, const QString &isolatedStorage) : QObject(parent), m_isolatedStorage(isolatedStorage) {
    m_localNetwork.setProxy(QNetworkProxy::NoProxy);
    m_autoStart = QSettings().value("node/runAtWalletStartup", false).toBool();
    const QStringList bootstrap{
        QStringLiteral("https://lajkto.eu/cath/mainnet/native-peer.php?node=a"),
        QStringLiteral("https://lajkto.eu/cath/mainnet/native-peer.php?node=b")};
    m_peers = QSettings().value("node/peers", bootstrap).toStringList();
    m_listenPort = QSettings().value("node/peerListenPort", 39480).toInt();
    if (m_listenPort < 1024 || m_listenPort > 65535) m_listenPort = 39480;
    m_shareEnabled = QSettings().value("node/sharePublicPeer", false).toBool();
    readInstalled();
    m_status = installed() ? tr("Ověřený uzel je připravený ke spuštění.") : tr("Vlastní CATH uzel ještě není nainstalovaný.");
    m_rpcTimer.setInterval(3000);
    m_restartTimer.setSingleShot(true);
    connect(&m_rpcTimer, &QTimer::timeout, this, &CathNodeHost::pollRpc);
    connect(&m_restartTimer, &QTimer::timeout, this, [this] { if (m_wantRun) start(); });
    connect(&m_process, &QProcess::started, this, [this] {
        m_uptime.restart(); m_healthFailures = 0;
        m_status = tr("Uzel běží. Ověřuji CATH síť a místní spojení…");
        m_rpcTimer.start(); pollRpc(); publishState();
    });
    connect(&m_process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this](int, QProcess::ExitStatus) {
        m_rpcTimer.stop(); invalidateRpc(); m_runtime.reset(); m_runtimeBundle.clear();
        m_stopping = false;
        if (m_activationPending) {
            rejectCandidate(m_error.isEmpty() ? tr("Nové vydání uzlu se nepodařilo ověřit při spuštění.") : m_error);
            return;
        }
        if (m_wantRun) restartAfterCrash();
        else { m_status = tr("Vlastní uzel je vypnutý."); publishState(); }
    });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError code) {
        if (code != QProcess::FailedToStart) return;
        const auto reason=tr("Uzel se nepodařilo spustit: %1").arg(m_process.errorString());
        if(m_activationPending){rejectCandidate(reason);return;}
        fail(reason);
        invalidateRpc();
        if (m_wantRun) restartAfterCrash();
    });
}

CathNodeHost::~CathNodeHost() {
    m_wantRun = false;
    m_restartTimer.stop();
    if (m_download) m_download->abort();
    if (running()) {
        shutdownProcess();
        QEventLoop wait;
        QTimer timeout; timeout.setSingleShot(true);
        connect(&m_process, qOverload<int,QProcess::ExitStatus>(&QProcess::finished), &wait, &QEventLoop::quit);
        connect(&timeout, &QTimer::timeout, &wait, &QEventLoop::quit);
        timeout.start(5000); wait.exec();
        if (running()) { m_process.terminate(); m_process.waitForFinished(1500); }
        if (running()) { m_process.kill(); m_process.waitForFinished(1500); }
    }
}

QString CathNodeHost::platform() {
#if defined(Q_OS_ANDROID) && defined(CATH_ANDROID_EMBEDDED_NODE_SHA256)
    if (QSysInfo::buildCpuArchitecture()=="arm64") return QStringLiteral("android-arm64");
#endif
    if (QSysInfo::buildCpuArchitecture() != "x86_64") return {};
#if defined(Q_OS_WIN)
    return QStringLiteral("windows-x64");
#elif defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    return QStringLiteral("linux-x86_64");
#else
    return {};
#endif
}
QString CathNodeHost::rootDirectory() const {
    if (!m_isolatedStorage.isEmpty()) return QDir(m_isolatedStorage).filePath("verified-node");
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).filePath("verified-node");
}
QString CathNodeHost::dataDirectory() const {
    if (!m_isolatedStorage.isEmpty()) return QDir(m_isolatedStorage).filePath("node-mainnet");
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).filePath("node-mainnet");
}
QString CathNodeHost::rpcEndpoint() const { return QStringLiteral("http://127.0.0.1:%1").arg(m_rpcPort); }
QString CathNodeHost::archivePath() const { return QDir(m_package).filePath(m_manifest.filename); }

bool CathNodeHost::readInstalled() {
#if defined(Q_OS_ANDROID) && defined(CATH_ANDROID_EMBEDDED_NODE_SHA256)
    const auto program=embeddedDaemon();
    if(!verifiedEmbeddedDaemon(program))return false;
    m_package=QFileInfo(program).absolutePath();
    #ifdef CATH_PQ_MAINNET_RELEASE
    m_manifest.version=QStringLiteral("1.2.0");
#else
    m_manifest.version=QStringLiteral("1.1.0-PQ-schedule-candidate");
#endif
    m_manifest.binaryHash=QString::fromLatin1(CATH_ANDROID_EMBEDDED_NODE_SHA256);
    return true;
#else
    const auto id = QString::fromLatin1(readFile(QDir(rootDirectory()).filePath("active"), 64));
    static const QRegularExpression hashPattern(QStringLiteral("^[0-9a-f]{64}$"));
    if (!hashPattern.match(id).hasMatch()) return false;
    const auto dir = QDir(rootDirectory()).filePath("packages/" + id);
    cath_node::Manifest manifest; QString reason;
    if (!cath_node::decode(readFile(QDir(dir).filePath("manifest.json")), platform(), QDateTime::currentSecsSinceEpoch(), 2, false, manifest, reason)
        || manifest.archiveHash != id) return false;
    m_manifest = manifest; m_package = dir;
    return true;
#endif
}

bool CathNodeHost::validateArchive() {
#if defined(Q_OS_ANDROID) && defined(CATH_ANDROID_EMBEDDED_NODE_SHA256)
    return installed() && verifiedEmbeddedDaemon(embeddedDaemon());
#else
    const auto file = archivePath();
    return installed() && QFileInfo(file).size() == m_manifest.bytes && fileHash(file) == m_manifest.archiveHash;
#endif
}

void CathNodeHost::publishState() {
    const auto endpoint = localEndpoint();
    if (m_announcedEndpoint != endpoint) { m_announcedEndpoint = endpoint; emit localEndpointChanged(endpoint); }
    emit changed();
}
void CathNodeHost::invalidateRpc() {
    m_rpcVerified = m_peerReady = m_polling = false;
    m_peerCount = 0;
    if (!m_rpcAnnouncement.isEmpty()) { m_rpcAnnouncement.clear(); emit rpcEndpointChanged(QString()); }
    publishState();
}
void CathNodeHost::fail(const QString &message) {
    if(m_activationPending && !running()) {rejectCandidate(message);return;}
    m_installing = m_preparing = false;
    m_installLock.reset();
    m_error = m_status = message;
    publishState();
}

void CathNodeHost::setAutoStart(bool enabled) {
    if (!supported() || m_autoStart == enabled) return;
    QSettings settings;
    settings.setValue("node/runAtWalletStartup", enabled); settings.sync();
    if (settings.status() != QSettings::NoError) { fail(tr("Automatické spuštění uzlu se nepodařilo uložit.")); return; }
    m_autoStart = enabled;
    publishState();
}
void CathNodeHost::startIfEnabled() { if (m_autoStart && supported()) start(); }

bool CathNodeHost::configurePeers(const QString &addresses, int port, bool share) {
    if (port < 1024 || port > 65535 || addresses.size() > 8192) {
        m_error=tr("Zadej port 1024–65535 a nejvýše 16 adres uzlů."); publishState(); return false;
    }
    QStringList peers;
    for (const auto &line : addresses.split('\n',Qt::SkipEmptyParts)) {
        const auto address=line.trimmed(); if(address.isEmpty())continue;
        const QUrl url(address,QUrl::StrictMode);
        if(!url.isValid() || (url.scheme()!="http" && url.scheme()!="https") || url.host().isEmpty()
            || !url.userInfo().isEmpty() || !url.fragment().isEmpty() || url.port()==0 || address.size()>512) {
            m_error=tr("Každý uzel musí mít úplnou HTTP nebo HTTPS adresu bez hesla a fragmentu."); publishState(); return false;
        }
        const auto canonical=url.toString(QUrl::FullyEncoded);
        if(!peers.contains(canonical))peers.append(canonical);
    }
    if(peers.isEmpty() || peers.size()>16) {m_error=tr("Ulož 1 až 16 známých CATH peer adres.");publishState();return false;}
    QSettings settings;
    settings.setValue("node/peers",peers); settings.setValue("node/peerListenPort",port);
    settings.setValue("node/sharePublicPeer",share); settings.sync();
    if(settings.status()!=QSettings::NoError){m_error=tr("Nastavení ostatních uzlů se nepodařilo uložit.");publishState();return false;}
    m_peers=peers;m_listenPort=port;m_shareEnabled=share;m_error.clear();
    emit peerConfigurationChanged(m_peers,m_listenPort,m_shareEnabled);publishState();return true;
}

void CathNodeHost::installAndStart() {
    if (!supported() || busy() || running()) return;
    m_wantRun = true; setAutoStart(true);
#if defined(Q_OS_ANDROID) && defined(CATH_ANDROID_EMBEDDED_NODE_SHA256)
    // Android permits executing native binaries only from the APK's
    // extracted, OS-owned nativeLibraryDir. No downloaded executable.
    start();return;
#endif
    if (!QDir().mkpath(QDir(rootDirectory()).filePath("packages"))) {
        fail(tr("Adresář pro uzel nelze vytvořit.")); return;
    }
    m_installLock = std::make_unique<QLockFile>(QDir(rootDirectory()).filePath("install.lock"));
    m_installLock->setStaleLockTime(0);
    if (!m_installLock->tryLock()) { fail(tr("Uzel právě instaluje jiná spuštěná peněženka.")); return; }
    m_installing = true; m_progress = 0; m_error.clear();
    m_status = tr("Hledám podepsané vydání CATH uzlu na GitHubu…"); publishState();
    auto *reply = m_downloadNetwork.get(downloadRequest(manifestUrl)); m_download = reply;
    reply->setReadBufferSize(65537);
    connect(reply, &QIODevice::readyRead, reply, [reply] { if (reply->bytesAvailable() > 65536) reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        const auto envelope = reply->readAll(); const bool ok = httpOk(reply); reply->deleteLater();
        if (!m_installing) return;
        if (!ok) { fail(tr("Seznam uzlů z GitHubu se nepodařilo načíst. Stávající uzel zůstává zachován.")); return; }
        cath_node::Manifest manifest; QString error;
        if (!cath_node::decode(envelope, platform(), QDateTime::currentSecsSinceEpoch(), qMax<qint64>(2, m_manifest.serial), true, manifest, error)) {
            fail(error); return;
        }
        if (manifest.archiveHash == m_manifest.archiveHash && validateArchive()) {
            m_installing = false; m_installLock.reset();
            if (m_wantRun) start();
            return;
        }
        downloadArchive(envelope, manifest);
    });
}

void CathNodeHost::downloadArchive(const QByteArray &envelope, const cath_node::Manifest &manifest) {
    m_downloadDirectory = std::make_shared<QTemporaryDir>(QDir(rootDirectory()).filePath("download-XXXXXX"));
    if (!m_downloadDirectory->isValid()) { fail(tr("Dočasný adresář pro stažení nelze vytvořit.")); return; }
    const auto stage = m_downloadDirectory;
    auto file = std::make_shared<QFile>(stage->filePath(manifest.filename));
    if (!file->open(QIODevice::WriteOnly)) { fail(file->errorString()); return; }
    auto hash = std::make_shared<QCryptographicHash>(QCryptographicHash::Sha256);
    auto *reply = m_downloadNetwork.get(downloadRequest(QUrl(releaseBase.arg(manifest.version) + manifest.filename)));
    m_download = reply; reply->setReadBufferSize(262144);
    m_status = tr("Stahuji ověřený CATH uzel…"); publishState();
    const auto drain = [this, reply, file, hash, manifest] {
        while (reply->bytesAvailable() > 0) {
            const auto bytes = reply->read(131072);
            if (bytes.isEmpty() || file->pos() + bytes.size() > manifest.bytes || file->write(bytes) != bytes.size()) return false;
            hash->addData(bytes);
        }
        m_progress = int(100 * file->pos() / manifest.bytes); emit changed(); return true;
    };
    connect(reply, &QIODevice::readyRead, reply, [reply, drain] { if (!drain()) reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, reply, stage, file, hash, drain, envelope, manifest] {
        const bool ok = httpOk(reply) && drain() && file->pos() == manifest.bytes && file->flush()
            && QString::fromLatin1(hash->result().toHex()) == manifest.archiveHash;
        file->close(); reply->deleteLater();
        if (!m_installing) return;
        if (!ok) { fail(tr("Stažení uzlu není úplné nebo nesouhlasí podepsaný kontrolní součet.")); return; }
        activate(envelope, manifest, file->fileName());
    });
}

void CathNodeHost::activate(const QByteArray &envelope, const cath_node::Manifest &manifest, const QString &download) {
    const auto dir = QDir(rootDirectory()).filePath("packages/" + manifest.archiveHash);
    if (!QDir().mkpath(dir)) { fail(tr("Ověřený balík uzlu nelze uložit.")); return; }
    const auto archive = QDir(dir).filePath(manifest.filename);
    if (QFileInfo::exists(archive)) {
        if (QFileInfo(archive).size() != manifest.bytes || fileHash(archive) != manifest.archiveHash) {
            // This is a downloaded public package cache, never chain or wallet data.
            // Keep the damaged copy for diagnostics and replace it only with the
            // just-verified identical signed release.
            const auto quarantine=archive+QStringLiteral(".damaged-%1").arg(QDateTime::currentMSecsSinceEpoch());
            if(!QFile::rename(archive,quarantine) || !QFile::copy(download,archive)) {
                fail(tr("Poškozený balík uzlu se nepodařilo bezpečně nahradit ověřenou kopií."));return;
            }
        }
    } else if (!QFile::copy(download, archive)) { fail(tr("Balík uzlu nelze zkopírovat do instalačního adresáře.")); return; }
    if (!writeFile(QDir(dir).filePath("manifest.json"), envelope)) {
        fail(tr("Ověřenou instalaci uzlu se nepodařilo dokončit.")); return;
    }
    m_previousPackage=m_package; m_previousManifest=m_manifest;
    m_activationPending=true;
    m_package = dir; m_manifest = manifest; m_installing = false; m_installLock.reset(); m_downloadDirectory.reset();
    m_status = tr("Podpis a kontrolní součet uzlu byly ověřeny."); publishState();
    if (m_wantRun) start();
}

void CathNodeHost::rejectCandidate(const QString &reason) {
    const bool previous=!m_previousPackage.isEmpty();
    const bool resume=m_wantRun&&previous;
    m_package=m_previousPackage; m_manifest=m_previousManifest;
    m_previousPackage.clear(); m_previousManifest={}; m_activationPending=false;
    m_wantRun=resume;
    fail(previous?reason+tr(" Předchozí ověřená verze zůstává zachována."):reason);
    if(resume)QTimer::singleShot(0,this,&CathNodeHost::start);
}

void CathNodeHost::runTool(const QString &program, const QStringList &args, ToolCallback callback, const QString &bundle) {
    auto *process = new QProcess(this);
    if (!bundle.isEmpty()) process->setProcessEnvironment(runtimeEnvironment(bundle));
    auto output = std::make_shared<QByteArray>(), errors = std::make_shared<QByteArray>();
    auto completed = std::make_shared<bool>(false);
    const auto runtime = m_runtime;
    const int generation = m_generation;
    auto *timeout = new QTimer(process); timeout->setSingleShot(true);
    const auto done = [this, process, output, errors, completed, callback, runtime, generation](bool ok) {
        if (*completed) return; *completed = true;
        output->append(process->readAllStandardOutput()); errors->append(process->readAllStandardError());
        process->deleteLater();
        if (generation == m_generation) callback(ok && output->size() <= 2*1024*1024, *output, errors->left(4096));
    };
    connect(process, &QProcess::readyReadStandardOutput, process, [process, output] {
        output->append(process->readAllStandardOutput()); if (output->size() > 2*1024*1024) process->kill();
    });
    connect(process, &QProcess::readyReadStandardError, process, [process, errors] {
        const auto part = process->readAllStandardError(); if (errors->size() < 8192) errors->append(part.left(8192-errors->size()));
    });
    connect(process, qOverload<int,QProcess::ExitStatus>(&QProcess::finished), process,
            [done](int code, QProcess::ExitStatus status) { done(code == 0 && status == QProcess::NormalExit); });
    connect(process, &QProcess::errorOccurred, process, [done](QProcess::ProcessError code) { if (code == QProcess::FailedToStart) done(false); });
    connect(timeout, &QTimer::timeout, process, [process] { process->kill(); });
    process->start(program, args); timeout->start(120000);
}

void CathNodeHost::start() {
    if (!supported()) { fail(tr("Pro tento systém zatím není ověřený CATH uzel.")); return; }
    m_wantRun = true;
    if (busy() || running() || m_stopping) return;
    m_restartTimer.stop();
#if defined(Q_OS_ANDROID) && defined(CATH_ANDROID_EMBEDDED_NODE_SHA256)
    if ((!installed() && !readInstalled()) || !validateArchive()) {
        m_wantRun=false;fail(tr("Vestavěný uzel neprošel kontrolou integrity."));return;
    }
    const auto program=embeddedDaemon(),bundle=QFileInfo(program).absolutePath();
    ++m_generation;m_preparing=true;m_error.clear();
    m_status=tr("Ověřuji vestavěný CATH uzel…");publishState();
    runTool(program,{"--version"},[this,bundle](bool compatible,const QByteArray &v,const QByteArray &){
        const auto expected = QByteArray("CATH Native ") + m_manifest.version.toUtf8() + " (mainnet)";
        if(!compatible||v.trimmed()!=expected||
           !verifiedEmbeddedDaemon(embeddedDaemon())){
            m_wantRun=false;fail(tr("Vestavěný uzel neprošel kontrolou integrity."));return;
        }
        m_preparing=false;
        if(m_wantRun)launch(bundle);
    },bundle);
    return;
#endif
    if (!installed() && !readInstalled()) { installAndStart(); return; }
    if (!validateArchive()) {
        m_status=tr("Uložený balík uzlu neprošel kontrolou. Stahuji ověřenou náhradu…");
        publishState();installAndStart();return;
    }
    prepareRuntime();
}

void CathNodeHost::prepareRuntime() {
    const auto tar = tarProgram();
    if (tar.isEmpty()) { m_wantRun = false; fail(tr("V systému chybí nástroj tar potřebný pro rozbalení ověřeného uzlu.")); return; }
    ++m_generation; m_preparing = true; m_error.clear();
    m_status = tr("Kontroluji soubory uzlu a kompatibilitu systému…"); publishState();
    m_runtime = std::make_shared<QTemporaryDir>(QDir(rootDirectory()).filePath("runtime-XXXXXX"));
    if (!m_runtime->isValid()) { fail(tr("Pracovní adresář uzlu nelze vytvořit.")); return; }
    runTool(tar, {"-tf", archivePath()}, [this, tar](bool ok, const QByteArray &names, const QByteArray &) {
        if (!ok) { fail(tr("Ověřený archiv uzlu nelze přečíst.")); return; }
        runTool(tar, {"-tvf", archivePath()}, [this, tar, names](bool detailed, const QByteArray &details, const QByteArray &) {
            QString top;
            if (!detailed || !cath_node::safeArchiveListing(names, details, top)) { fail(tr("Archiv uzlu obsahuje nepovolené cesty nebo odkazy.")); return; }
            const auto stage = m_runtime;
            runTool(tar, {"-xf", archivePath(), "-C", stage->path()}, [this, stage, top](bool extracted, const QByteArray &, const QByteArray &) {
                if (!extracted) { fail(tr("Ověřený archiv uzlu se nepodařilo rozbalit.")); return; }
                const auto bundle = stage->filePath(top);
                qint64 total = 0; int count = 0;
                QDirIterator it(stage->path(), QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden, QDirIterator::Subdirectories);
                while (it.hasNext()) {
                    it.next(); const auto info = it.fileInfo();
                    if (info.isSymLink() || !info.canonicalFilePath().startsWith(stage->path()+"/")
                        || ++count > 8192 || (info.isFile() && (total += info.size()) > 512*1024*1024)) {
                        fail(tr("Rozbalený uzel obsahuje nepovolené soubory.")); return;
                    }
                }
                const auto daemon = QDir(bundle).filePath("bin/" + daemonName());
                if (fileHash(daemon) != m_manifest.binaryHash) { fail(tr("Spustitelný soubor uzlu neodpovídá podepsanému vydání.")); return; }
#ifndef Q_OS_WIN
                if (!QFile::setPermissions(daemon, QFileDevice::ReadOwner|QFileDevice::WriteOwner|QFileDevice::ExeOwner)) { fail(tr("Uzel nelze připravit ke spuštění.")); return; }
#endif
                runTool(daemon, {"--version"}, [this, bundle](bool compatible, const QByteArray &version, const QByteArray &detail) {
                    const auto expected = QByteArray("CATH Native ") + m_manifest.version.toUtf8() + " (mainnet)";
                    if (!compatible || version.trimmed()!=expected) {
                        QString reason = tr("Stažený uzel tento systém nepodporuje. Peněženka zůstává dostupná.");
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
                        reason += tr(" Aktuální linuxový balík vyžaduje glibc 2.38 a Boost 1.83.");
#endif
                        if (!detail.trimmed().isEmpty()) reason += "\n" + QString::fromUtf8(detail.left(300));
                        if(m_activationPending)rejectCandidate(reason);
                        else {m_wantRun=false;fail(reason);}
                        return;
                    }
                    m_preparing = false;
                    if (m_wantRun) launch(bundle);
                }, bundle);
            });
        });
    });
}

void CathNodeHost::launch(const QString &bundle) {
    const QDir data(dataDirectory());
    if (!data.mkpath(".")) { fail(tr("Datový adresář uzlu nelze vytvořit.")); return; }
    const auto marker = data.filePath("cath-genesis");
    if (!QFileInfo::exists(marker)) {
        if (!data.entryList(QDir::AllEntries|QDir::Hidden|QDir::NoDotAndDotDot).isEmpty()
            || !writeFile(marker, QByteArray(cath_mainnet::genesis)+"\n")) {
            fail(tr("Datový adresář není prázdný nebo jej nelze označit jako CATH mainnet.")); return;
        }
    } else if (readFile(marker,128).trimmed() != cath_mainnet::genesis) {
        fail(tr("Datový adresář patří jiné síti. Nebyl změněn.")); return;
    }
    QTcpServer p2p, rpc, zmq;
    if (!p2p.listen(QHostAddress::LocalHost,0) || !rpc.listen(QHostAddress::LocalHost,0) || !zmq.listen(QHostAddress::LocalHost,0)) {
        fail(tr("Volné místní porty uzlu nelze rezervovat.")); return;
    }
    const auto p2pPort = p2p.serverPort(), zmqPort = zmq.serverPort(); m_rpcPort = rpc.serverPort();
#if defined(Q_OS_ANDROID) && defined(CATH_ANDROID_EMBEDDED_NODE_SHA256)
    if(!verifiedEmbeddedDaemon(embeddedDaemon())) {
        m_wantRun=false;fail(tr("Vestavěný uzel neprošel kontrolou integrity."));return;
    }
    m_process.setProgram(embeddedDaemon());
#else
    m_process.setProgram(QDir(bundle).filePath("bin/"+daemonName()));
#endif
    m_process.setArguments({"--offline", "--non-interactive", "--data-dir", data.absolutePath(),
        "--p2p-bind-ip", "127.0.0.1", "--p2p-bind-port", QString::number(p2pPort),
        "--rpc-bind-ip", "127.0.0.1", "--rpc-bind-port", QString::number(m_rpcPort),
        "--rpc-ssl", "disabled", "--no-zmq", "--zmq-rpc-bind-ip", "127.0.0.1",
        "--zmq-rpc-bind-port", QString::number(zmqPort), "--disable-dns-checkpoints",
        "--check-updates", "disabled", "--max-concurrency", "2", "--log-file", data.filePath("cath.log"),
        "--max-log-file-size", "5000000", "--max-log-files", "2"});
    m_process.setProcessEnvironment(runtimeEnvironment(bundle));
    m_process.setWorkingDirectory(data.absolutePath());
    m_process.setProcessChannelMode(QProcess::MergedChannels);
    m_process.setStandardOutputFile(data.filePath("console-last-start.log"), QIODevice::Truncate);
    m_runtimeBundle = bundle; m_stopping = false;
    p2p.close(); rpc.close(); zmq.close();
    m_status = tr("Spouštím vlastní CATH uzel…"); m_process.start(); publishState();
}

void CathNodeHost::callRpc(const QString &method, const QJsonObject &params, std::function<void(QJsonObject,bool)> callback) {
    const int generation = m_generation;
    QNetworkRequest request(QUrl(rpcEndpoint()+"/json_rpc"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setTransferTimeout(2500);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    auto *reply = m_localNetwork.post(request, QJsonDocument(QJsonObject{{"jsonrpc","2.0"},{"id","wallet-node-health"},{"method",method},{"params",params}}).toJson(QJsonDocument::Compact));
    reply->setReadBufferSize(65537);
    connect(reply,&QIODevice::readyRead,reply,[reply]{if(reply->bytesAvailable()>65536)reply->abort();});
    connect(reply,&QNetworkReply::finished,this,[this,reply,generation,callback] {
        const auto bytes = reply->readAll(); const bool ok = httpOk(reply) && bytes.size() <= 65536;
        reply->deleteLater(); if (generation != m_generation) return;
        const auto obj = QJsonDocument::fromJson(bytes).object();
        callback(obj.value("result").toObject(), ok && !obj.contains("error") && obj.value("result").isObject());
    });
}

void CathNodeHost::pollRpc() {
    if (!running() || m_stopping || m_polling) return;
    m_polling = true;
    callRpc("get_info", {}, [this](const QJsonObject &info, bool ok) {
        const bool identity = ok && info.value("status").toString() == "OK" && info.value("nettype").toString() == "mainnet"
            && info.value("cath_rules_version").toInt() == int(cath_mainnet::rules_version)
            && info.value("cath_staking_activation_height").toInt() == int(cath_mainnet::staking_height)
            && info.value("height").toInteger() > 0;
        if (!identity) {
            m_polling = false; invalidateRpc(); ++m_healthFailures;
            m_status = ok ? tr("Místní uzel hlásí jinou síť nebo pravidla. Platby přes něj jsou blokované.")
                          : tr("Čekám na místní CATH uzel…");
            if(ok) {
                m_error=m_status;
                if(!m_activationPending)m_wantRun=false;
                shutdownProcess();publishState();return;
            }
            if (m_uptime.isValid() && m_uptime.elapsed() > 90000 && m_healthFailures >= 5) shutdownProcess();
            publishState(); return;
        }
        m_height = info.value("height").toInteger();
        if (m_rpcVerified) { m_polling=false; m_healthFailures=0; publishState(); return; }
        callRpc("get_block_header_by_height", {{"height",0}}, [this](const QJsonObject &block, bool valid) {
            m_polling = false;
            if (!valid || block.value("block_header").toObject().value("hash").toString() != QLatin1String(cath_mainnet::genesis)) {
                invalidateRpc(); m_error=m_status=tr("Genesis místního uzlu nesouhlasí s CATH mainnet. Uzel nebude použit.");
                if(valid){if(!m_activationPending)m_wantRun=false;shutdownProcess();}
                else if(++m_healthFailures>=5 && m_uptime.isValid() && m_uptime.elapsed()>90000)shutdownProcess();
                publishState();return;
            }
            if(m_activationPending) {
                if(!writeFile(QDir(rootDirectory()).filePath("active"),m_manifest.archiveHash.toLatin1())) {
                    m_error=tr("Ověřenou aktivní verzi uzlu nelze uložit.");shutdownProcess();return;
                }
                m_activationPending=false;m_previousPackage.clear();m_previousManifest={};
            }
            m_rpcVerified=true; m_healthFailures=0; m_error.clear();
            m_status=tr("CATH síť ověřena. Synchronizuji úplná kola s ostatními uzly…");
            m_rpcAnnouncement=rpcEndpoint(); emit rpcEndpointChanged(m_rpcAnnouncement); publishState();
        });
    });
}

void CathNodeHost::setPeerState(bool synchronized, qint64 localHeight, qint64 target, int count, const QString &status) {
    if (!m_rpcVerified || m_stopping || !running()) return;
    m_height=qMax<qint64>(0,localHeight); m_targetHeight=qMax<qint64>(0,target); m_peerCount=qMax(0,count);
    m_peerReady=synchronized && m_height>=m_targetHeight && m_peerCount>0;
    if (ready()) {
        m_error.clear(); m_status=tr("Vlastní uzel je ověřený a synchronizovaný. Peněženka používá místní spojení.");
        if(m_uptime.elapsed()>60000)m_restartAttempt=0;
    } else m_status=status.isEmpty()?tr("Uzel se synchronizuje s ostatními CATH uzly…"):status;
    publishState();
}

void CathNodeHost::setListenState(int activePort,const QString &status) {
    m_activeListenPort=(activePort>=1024&&activePort<=65535)?activePort:0;
    m_sharingStatus=status;
    publishState();
}

void CathNodeHost::restartAfterCrash() {
    if (!m_wantRun || m_restartTimer.isActive()) return;
    const int delay=qMin(60000,5000*(1<<qMin(m_restartAttempt++,4)));
    m_status=tr("Uzel se přerušil. Za %1 s jej automaticky spustím znovu.").arg(delay/1000);
    m_restartTimer.start(delay); publishState();
}

void CathNodeHost::shutdownProcess() {
    if (!running() || m_stopping) return;
    m_stopping=true; ++m_generation; m_rpcTimer.stop(); invalidateRpc();
    QNetworkRequest request(QUrl(rpcEndpoint()+"/stop_daemon"));
    request.setHeader(QNetworkRequest::ContentTypeHeader,"application/json"); request.setTransferTimeout(3000);
    auto *reply=m_localNetwork.post(request,"{}"); connect(reply,&QNetworkReply::finished,reply,&QObject::deleteLater);
    const int generation=m_generation;
    QTimer::singleShot(15000,this,[this,generation] {
        if(generation==m_generation&&m_stopping&&running()) {
            m_process.terminate();
            QTimer::singleShot(5000,this,[this,generation]{if(generation==m_generation&&m_stopping&&running())m_process.kill();});
        }
    });
}

void CathNodeHost::stop() {
    m_wantRun=false; setAutoStart(false); m_restartTimer.stop();
    m_installing=m_preparing=false; m_installLock.reset();
    if(m_download)m_download->abort();
    if(running())shutdownProcess();
    else { ++m_generation; invalidateRpc(); m_runtime.reset();if(m_activationPending)rejectCandidate(tr("Instalace uzlu byla zastavena před aktivací.")); }
    m_status=tr("Vlastní uzel je vypnutý. Automatické spuštění uzlu je vypnuté."); publishState();
}
