#include "walletupdates.h"
#include "walletrelease.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QVersionNumber>
#include <QSysInfo>
#include <QFileInfo>
#if defined(Q_OS_ANDROID) && defined(Q_PROCESSOR_ARM_64)
#include <QFile>
#include <QJniObject>
#include <QSaveFile>
#include <memory>
#endif

namespace {
constexpr int maxReleasePageBytes = 256 * 1024;
constexpr char releasePage[] = "https://lajkto.eu/cath/mainnet/";

QRegularExpression platformPackage()
{
    using cath_release::Channel;
    Channel channel = Channel::Unsupported;
#if defined(Q_OS_ANDROID) && defined(Q_PROCESSOR_ARM_64)
    channel = Channel::Android;
#elif defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
    channel = Channel::Windows;
#elif defined(CATH_LINUX_LEGACY) && defined(Q_PROCESSOR_X86_64)
    channel = Channel::Debian11;
#elif defined(Q_OS_LINUX) && defined(Q_PROCESSOR_X86_64)
    channel = Channel::AppImage;
    const auto installed = QFileInfo(QCoreApplication::applicationFilePath()).canonicalFilePath();
    if (installed == QStringLiteral("/opt/cath-wallet/bin/cath-wallet")) {
        const auto os = QSysInfo::productType();
        const auto release = QSysInfo::productVersion();
        if (os == QStringLiteral("debian") && release.section('.',0,0) == QStringLiteral("13"))
            channel = Channel::Debian13;
        else if (os == QStringLiteral("ubuntu") && release == QStringLiteral("22.04"))
            channel = Channel::Ubuntu22;
    }
#endif
    return cath_release::pattern(channel);
}
}

WalletUpdates::WalletUpdates(QObject *parent) : QObject(parent)
{
#if defined(Q_OS_ANDROID) && defined(Q_PROCESSOR_ARM_64)
    constexpr char download[]="eu/lajkto/cathwallet/WalletDownload";
    const QString ready=QJniObject::callStaticObjectMethod(download,"ready","()Ljava/lang/String;").toString();
    if (QVersionNumber::fromString(ready)>QVersionNumber::fromString(QCoreApplication::applicationVersion()))
        m_availableVersion=m_verifiedVersion=ready;
    const QString pending=QJniObject::callStaticObjectMethod(download,"pending","()Ljava/lang/String;").toString();
    downloadTimer.setInterval(1800);
    connect(&downloadTimer,&QTimer::timeout,this,[this]{
        int state=QJniObject::callStaticMethod<jint>("eu/lajkto/cathwallet/WalletDownload","poll","()I");
        if (state<0) androidDownloadFinished(false,m_availableVersion);
        else if (state==0 && m_downloading) {
            const auto ready=QJniObject::callStaticObjectMethod("eu/lajkto/cathwallet/WalletDownload","ready","()Ljava/lang/String;").toString();
            androidDownloadFinished(!ready.isEmpty()&&ready==m_availableVersion,m_availableVersion);
        }
    });
    if (!pending.isEmpty()){m_downloading=true;m_availableVersion=pending;m_status=tr("Stahuji aktualizaci…");downloadTimer.start();}
#endif
    m_automatic = settings.value(QStringLiteral("updates/automatic"), false).toBool();
    timer.setInterval(6 * 60 * 60 * 1000);
    connect(&timer, &QTimer::timeout, this, &WalletUpdates::checkNow);
    if (m_automatic) {
        timer.start();
        QTimer::singleShot(0, this, [this] { if (m_automatic) checkNow(); });
    }
}

void WalletUpdates::setAutomatic(bool enabled)
{
    if (m_automatic == enabled)
        return;
    m_automatic = enabled;
    settings.setValue(QStringLiteral("updates/automatic"), enabled);
    emit changed();
    if (enabled) {
        timer.start();
        checkNow();
    } else {
        timer.stop();
    }
}

void WalletUpdates::checkNow()
{
    if (m_checking || m_downloading)
        return;
    const auto package = platformPackage();
    if (package.pattern().isEmpty()) {
        m_status = tr("Pro tuto platformu není dostupný kanál aktualizací.");
        emit changed();
        return;
    }
    m_availableVersion.clear();
    m_downloadUrl.clear();
    m_status = tr("Kontroluji aktualizace…");
    m_checking = true;
    emit changed();
    QNetworkRequest request{QUrl(QString::fromLatin1(releasePage))};
    request.setRawHeader("Accept", "text/html");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(15000);
    auto *reply = network.get(request);
    reply->setReadBufferSize(maxReleasePageBytes + 1);
    connect(reply, &QNetworkReply::readyRead, reply, [reply] {
        if (reply->bytesAvailable() > maxReleasePageBytes)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, package] {
        reply->deleteLater();
        m_checking = false;
        m_status = tr("Vydání se nepodařilo ověřit. Zkus to znovu.");
        if (!reply->error() && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200 &&
            reply->bytesAvailable() <= maxReleasePageBytes) {
            const auto release = cath_release::latest(package, QString::fromUtf8(reply->readAll()));
            const auto latest = release.version;
            if (!latest.isNull()) {
                if (latest > QVersionNumber::fromString(QCoreApplication::applicationVersion())) {
                    m_availableVersion = latest.toString();
                    m_downloadUrl = QStringLiteral("https://lajkto.eu") + release.path;
                    m_status.clear();
                } else {
                    m_status = tr("Novější verze peněženky není dostupná.");
                }
            }
        }
        emit changed();
        if (m_automatic && inAppInstallSupported() && !m_availableVersion.isEmpty())
            downloadUpdate();
    });
}

void WalletUpdates::openDownload()
{
    // Only the exact package discovered on the official HTTPS release page.
    if (!m_availableVersion.isEmpty() && !m_downloadUrl.isEmpty() &&
        !QDesktopServices::openUrl(QUrl(m_downloadUrl))) {
        m_status = tr("Stránku vydání se nepodařilo otevřít.");
        emit changed();
    }
}

bool WalletUpdates::inAppInstallSupported() const
{
#if defined(Q_OS_ANDROID) && defined(Q_PROCESSOR_ARM_64)
    return true;
#else
    return false;
#endif
}

void WalletUpdates::downloadUpdate()
{
#if defined(Q_OS_ANDROID) && defined(Q_PROCESSOR_ARM_64)
    if (m_downloading || m_availableVersion.isEmpty() || m_availableVersion == m_verifiedVersion) return;
    const auto version=QJniObject::fromString(m_availableVersion);
    m_downloading=QJniObject::callStaticMethod<jboolean>("eu/lajkto/cathwallet/WalletDownload","begin",
        "(Ljava/lang/String;)Z",version.object());
    m_status=m_downloading?tr("Stahuji aktualizaci…"):tr("Stažení se nepodařilo spustit.");
    if(m_downloading)downloadTimer.start();
    emit changed();
#endif
}

void WalletUpdates::androidDownloadFinished(bool ok,const QString &version)
{
    downloadTimer.stop();m_downloading=false;
    if(ok){m_verifiedVersion=m_availableVersion=version;m_status=tr("Ověřená aktualizace je připravena.");}
    else m_status=tr("Stažení nebo ověření podpisu aktualizace selhalo.");
    emit changed();
}

void WalletUpdates::installUpdate()
{
#if defined(Q_OS_ANDROID) && defined(Q_PROCESSOR_ARM_64)
    if (!updateReady()) return;
    const QJniObject activity = QNativeInterface::QAndroidApplication::context();
    const QJniObject version = QJniObject::fromString(m_verifiedVersion);
    const bool opened = QJniObject::callStaticMethod<jboolean>(
        "eu/lajkto/cathwallet/CathUpdateProvider", "install",
        "(Landroid/app/Activity;Ljava/lang/String;)Z", activity.object(), version.object());
    if (!opened) {
        m_verifiedVersion.clear();
        m_status = tr("Ověřený instalační balík chybí nebo už není platný.");
    }
    emit changed();
#endif
}
