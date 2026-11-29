#include "walletupdates.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QVersionNumber>

namespace {
constexpr int maxReleasePageBytes = 256 * 1024;
constexpr char releasePage[] = "https://lajkto.eu/cath/mainnet/";

QRegularExpression platformPackage()
{
    const QString version = QStringLiteral(R"(([0-9]{1,4}\.[0-9]{1,4}\.[0-9]{1,4}))");
    QString name;
#if defined(Q_OS_ANDROID) && defined(Q_PROCESSOR_ARM_64)
    name = QStringLiteral(R"(CATH-Wallet-Android-arm64-%1\.apk)").arg(version);
#elif defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
    name = QStringLiteral(R"(CATH-Wallet-%1-Windows-x64\.zip)").arg(version);
#elif defined(CATH_LINUX_LEGACY) && defined(Q_PROCESSOR_X86_64)
    name = QStringLiteral(R"(CATH-Wallet-%1-Linux-Legacy-Debian11-x86_64\.tar\.gz)").arg(version);
#elif defined(Q_OS_LINUX) && defined(Q_PROCESSOR_X86_64)
    name = QStringLiteral(R"(CATH-Wallet-%1-Linux-x86_64\.AppImage)").arg(version);
#endif
    if (name.isEmpty())
        return {};
    return QRegularExpression(QStringLiteral(R"(href\s*=\s*["'](?:https://lajkto\.eu)?/cath/downloads/%1["'])").arg(name));
}
}

WalletUpdates::WalletUpdates(QObject *parent) : QObject(parent)
{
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
    if (m_checking)
        return;
    const auto package = platformPackage();
    if (package.pattern().isEmpty()) {
        m_status = tr("Pro tuto platformu není dostupný kanál aktualizací.");
        emit changed();
        return;
    }
    m_availableVersion.clear();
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
            QVersionNumber latest;
            auto matches = package.globalMatch(QString::fromUtf8(reply->readAll()));
            while (matches.hasNext()) {
                const auto version = QVersionNumber::fromString(matches.next().captured(1));
                if (latest < version)
                    latest = version;
            }
            if (!latest.isNull()) {
                if (latest > QVersionNumber::fromString(QCoreApplication::applicationVersion())) {
                    m_availableVersion = latest.toString();
                    m_status.clear();
                } else {
                    m_status = tr("Novější verze peněženky není dostupná.");
                }
            }
        }
        emit changed();
    });
}

void WalletUpdates::openDownload()
{
    if (!m_availableVersion.isEmpty() && !QDesktopServices::openUrl(QUrl(QString::fromLatin1(releasePage)))) {
        m_status = tr("Stránku vydání se nepodařilo otevřít.");
        emit changed();
    }
}
