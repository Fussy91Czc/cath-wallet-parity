#include "preferences.h"
#include <QGuiApplication>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QTemporaryDir>
#include <QtTest/QTest>
#include <memory>

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    if (argc == 1) {
        QTemporaryDir config;
        if (!config.isValid()) return 1;
        for (const auto &stage : {QStringLiteral("verified"), QStringLiteral("saved"), QStringLiteral("first"), QStringLiteral("restart")}) {
            if (QProcess::execute(app.applicationFilePath(), {stage, config.path()}) != 0) return 1;
        }
        return 0;
    }
    if (argc != 3) return 2;
    app.setOrganizationName("CATH-QA");
    app.setApplicationName("ProtectionTest");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, app.arguments().at(2));
    QQmlApplicationEngine engine;
    Preferences prefs(engine);
    engine.rootContext()->setContextProperty("prefs", &prefs);
    QQmlComponent component(&engine);
    component.setData(R"(
        import QtQuick
        import QtQuick.Controls.Basic
        ApplicationWindow {
            visible: true; width: 320; height: 480
            property bool unlocked: false
            property int registeredBackup: 0
            PostQuantumProtection {
                parent: Overlay.overlay
                eligible: unlocked
                reminderEnabled: prefs.showProtectionReminder
                backupState: registeredBackup
                onDismissReminder: prefs.showProtectionReminder = false
            }
        }
    )", QUrl::fromLocalFile(QStringLiteral(CATH_QML_DIR "/test-harness.qml")));
    std::unique_ptr<QObject> window(component.create());
    if (!window) { qCritical() << component.errors(); return 1; }
    auto *notice = window->findChild<QObject *>("postQuantumProtection");
    auto *close = window->findChild<QObject *>("closeProtection");
    auto *networkStatus=notice ? notice->findChild<QObject *>("pqProtectionNetworkStatus") : nullptr;
    if (!notice || !close || !networkStatus) return 1;
    if (!networkStatus->property("text").toString().contains(QString::fromUtf8("sama mince nechrání"))) return 1;
    notice->setProperty("publicScheduleAvailable",true);
    if(!QTest::qWaitFor([&]{return networkStatus->property("text").toString().contains(QString::fromUtf8("výslovný souhlas"));}))return 1;
    notice->setProperty("publicScheduleAvailable",false);
    if(!QTest::qWaitFor([&]{return networkStatus->property("text").toString().contains(QString::fromUtf8("sama mince nechrání"));}))return 1;
    const auto visible = [notice] { return notice->property("visible").toBool(); };
    QCoreApplication::processEvents();
    if (visible()) return 1;
    const auto phase=app.arguments().at(1);
    if(phase=="verified" || phase=="saved") {
        window->setProperty("registeredBackup",phase=="verified"?2:1);
        window->setProperty("unlocked",true);
        QTest::qWait(250);
        if(visible()||!prefs.showProtectionReminder())return 1;
        QMetaObject::invokeMethod(notice,"openFromSettings");
        if(!QTest::qWaitFor(visible)||notice->property("automaticNotice").toBool())return 1;
        QMetaObject::invokeMethod(close,"clicked");
        if(!QTest::qWaitFor([&]{return !visible();})||!prefs.showProtectionReminder())return 1;
        return 0;
    }
    const bool first = app.arguments().at(1) == QStringLiteral("first");
    if (prefs.showProtectionReminder() != first) return 1;
    window->setProperty("unlocked", true);
    QCoreApplication::processEvents();
    if (first) {
        if (!QTest::qWaitFor(visible)) return 1;
        QMetaObject::invokeMethod(close, "clicked");
        if (!QTest::qWaitFor([&] { return !visible() && !prefs.showProtectionReminder(); })) return 1;
    } else {
        if (visible()) return 1;
        QMetaObject::invokeMethod(notice, "openFromSettings");
        if (!QTest::qWaitFor(visible) || notice->property("automaticNotice").toBool()) return 1;
        QMetaObject::invokeMethod(close, "clicked");
        if (!QTest::qWaitFor([&] { return !visible(); }) || prefs.showProtectionReminder()) return 1;
    }
    return 0;
}
