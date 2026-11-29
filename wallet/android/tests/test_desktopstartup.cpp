#include "../desktopstartup.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class DesktopStartupTest : public QObject {
    Q_OBJECT
private slots:
    void toggleAtLogin() {
        QTemporaryDir config;
        QVERIFY(config.isValid());
        qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
        DesktopStartup startup;
        QVERIFY(startup.supported());
        QVERIFY(!startup.enabled());
        startup.setEnabled(true);
        QCOMPARE(startup.error(), QString());
        QVERIFY(startup.enabled());
        QFile entry(QDir(config.path()).filePath("autostart/eu.lajkto.cathwallet.desktop"));
        QVERIFY(entry.open(QIODevice::ReadOnly));
        const auto data = entry.readAll();
        QVERIFY(data.startsWith("[Desktop Entry]\nType=Application\n"));
        QVERIFY(data.contains("Exec=\"" + QCoreApplication::applicationFilePath().toUtf8() + "\""));
        entry.close();
        startup.setEnabled(false);
        QCOMPARE(startup.error(), QString());
        QVERIFY(!startup.enabled());
        QVERIFY(!entry.exists());
    }
};

QTEST_GUILESS_MAIN(DesktopStartupTest)
#include "test_desktopstartup.moc"
