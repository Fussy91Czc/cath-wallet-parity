#include "desktopstartup.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

namespace {
#if defined(Q_OS_WIN)
QSettings startupRegistry()
{
    return QSettings(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"),
                     QSettings::NativeFormat);
}
constexpr auto entryName = "CatholicCoinWallet";
#elif defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
QString desktopEntry()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation))
        .filePath(QStringLiteral("autostart/eu.lajkto.cathwallet.desktop"));
}

QByteArray desktopEntryContents()
{
    QDir executableDirectory(QCoreApplication::applicationDirPath());
    QString launcher = executableDirectory.absoluteFilePath(QStringLiteral("../run-cath-wallet.sh"));
    if (!QFileInfo(launcher).isExecutable())
        launcher = QCoreApplication::applicationFilePath();
    launcher = QDir::cleanPath(launcher);
    if (launcher.contains('\n') || launcher.contains('\r') || launcher.contains('\t'))
        return {};
    launcher.replace("\\", "\\\\");
    for (const QChar character : QStringLiteral("\"\x60$"))
        launcher.replace(character, QStringLiteral("\\") + character);
    launcher.replace("\\", "\\\\");
    launcher.replace("%", "%%");
    return "[Desktop Entry]\nType=Application\nName=CATH Wallet\nTerminal=false\nExec=\"" +
        launcher.toUtf8() + "\"\n";
}
#endif
}

bool DesktopStartup::supported() const
{
#if defined(Q_OS_WIN) || (defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID))
    return true;
#else
    return false;
#endif
}

bool DesktopStartup::enabled() const
{
#if defined(Q_OS_WIN)
    return startupRegistry().contains(entryName);
#elif defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    return QFileInfo::exists(desktopEntry());
#else
    return false;
#endif
}

void DesktopStartup::setEnabled(bool requested)
{
    if (!supported() || enabled() == requested) return;
    bool success = false;
#if defined(Q_OS_WIN)
    auto registry = startupRegistry();
    if (requested)
        registry.setValue(entryName, "\"" + QDir::toNativeSeparators(QCoreApplication::applicationFilePath()) + "\"");
    else
        registry.remove(entryName);
    registry.sync();
    success = registry.status() == QSettings::NoError;
#elif defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    const auto path = desktopEntry();
    if (!requested) {
        success = QFile::remove(path) || !QFileInfo::exists(path);
    } else if (QDir().mkpath(QFileInfo(path).absolutePath())) {
        QSaveFile file(path);
        const auto contents = desktopEntryContents();
        success = !contents.isEmpty() && file.open(QIODevice::WriteOnly) &&
            file.write(contents) == contents.size() && file.commit();
    }
#endif
    lastError = success && enabled() == requested
        ? QString() : tr("Nastavení spuštění se systémem se nepodařilo uložit.");
    emit changed();
}
