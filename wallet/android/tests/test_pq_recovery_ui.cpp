// Real QML wizard and real authenticated backup, with disposable keys.
#include "pqsetup.h"
#include <QGuiApplication>
#include <QQmlEngine>
#include <QQmlContext>
#include <QQmlComponent>
#include <QTemporaryDir>
#include <QQuickWindow>
#include <QtTest/QTest>
#include <QSignalSpy>
#include <QSettings>
#include <QVariant>
#include <memory>

class RecoveryUiTest : public QObject {
    Q_OBJECT
private slots:
    void newWalletOnboarding() {
        QTemporaryDir tmp; QVERIFY(tmp.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,tmp.path());
        PqSetup setup;
        setup.setSession("new-native-address",false);
        QVERIFY(!setup.newWalletPending());
        QSignalSpy started(&setup,&PqSetup::newWalletOnboarding);
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("recoveryController",&setup);
        QQmlComponent c(&engine);
        c.setData(R"(
            import QtQuick
            import QtQuick.Controls.Basic
            ApplicationWindow {
                visible: true; width: 390; height: 780
                PostQuantumSetup {
                    id: wizard
                    parent: Overlay.overlay
                    controller: recoveryController
                }
                Connections {
                    target: recoveryController
                    function onNewWalletOnboarding(prepareKey) {
                        if (prepareKey) wizard.openForNewWallet()
                        else wizard.open()
                    }
                }
            }
        )",QUrl::fromLocalFile(QStringLiteral(CATH_QML_DIR "/new-wallet-qa.qml")));
        std::unique_ptr<QObject> window(c.create());
        QVERIFY2(window,qPrintable(c.errorString()));
        auto *wizard=window->findChild<QObject*>("pqBackupWizard");
        QVERIFY(wizard);
        QVERIFY(!wizard->property("visible").toBool());
        setup.registerNewWallet("wrong-address");
        QCOMPARE(started.size(),0);
        setup.registerNewWallet("new-native-address");
        QCOMPARE(started.size(),1);
        QVERIFY(started.at(0).at(0).toBool());
        QTRY_VERIFY(wizard->property("opened").toBool());
        QCOMPARE(setup.stage(),PqSetup::RecordCode);
        QCOMPARE(setup.recoveryCode().size(),78);
        QVERIFY(setup.newWalletPending());
        QVERIFY(!setup.hasCurrentProof());
        const auto code=setup.recoveryCode();
        setup.registerNewWallet("new-native-address");
        QCOMPARE(setup.recoveryCode(),code);
        QCOMPARE(started.size(),1);
        const auto file=QUrl::fromLocalFile(tmp.filePath("new.cathpq"));
        QVERIFY(setup.save(file));
        QCOMPARE(setup.backupState(),PqSetup::Saved);
        QVERIFY(setup.newWalletPending());
        QMetaObject::invokeMethod(wizard,"close");
        QTRY_VERIFY(!wizard->property("visible").toBool());
        setup.setSession("",false);
        setup.setSession("new-native-address",false);
        QCOMPARE(started.size(),2);
        QVERIFY(!started.at(1).at(0).toBool());
        QTRY_VERIFY(wizard->property("opened").toBool());
        QCOMPARE(setup.stage(),PqSetup::VerifyFile);
        QVERIFY(setup.recoveryCode().isEmpty());
        QVERIFY(setup.newWalletPending());
        QVERIFY(setup.restore(file,code));
        QCOMPARE(setup.backupState(),PqSetup::Confirmed);
        QVERIFY(!setup.newWalletPending());
        QVERIFY(setup.hasCurrentProof());
        QMetaObject::invokeMethod(wizard,"close");
        QTRY_VERIFY(!wizard->property("visible").toBool());
        const auto owner=setup.owner();
        setup.setSession("",false);
        setup.setSession("new-native-address",false);
        QCOMPARE(setup.owner(),owner);
        QVERIFY(!setup.newWalletPending());
        QVERIFY(!setup.hasCurrentProof());
        QCOMPARE(started.size(),2);
        QVERIFY(!wizard->property("visible").toBool());
        PqSetup restarted;
        restarted.setSession("new-native-address",false);
        QCOMPARE(restarted.owner(),owner);
        QVERIFY(!restarted.newWalletPending());
    }
    void fileSelectionAcrossPrivacyLock() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,tmp.path());
        PqSetup setup;
        setup.setSession("disposable-recovery-ui",false);
        QVERIFY(setup.available());
        QCOMPARE(setup.backupState(),PqSetup::Missing);
        setup.generate();
        const auto code=setup.recoveryCode();
        QCOMPARE(code.size(),78);
        const auto file=QUrl::fromLocalFile(tmp.filePath("original.cathpq"));
        QVERIFY(setup.save(file));
        QCOMPARE(setup.backupState(),PqSetup::Saved);
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("recoveryController",&setup);
        QQmlComponent c(&engine);
        c.setData(R"(
            import QtQuick
            import QtQuick.Controls.Basic
            ApplicationWindow {
                visible: true; width: 390; height: 780
                PostQuantumSetup {
                    id: wizard
                    parent: Overlay.overlay
                    controller: recoveryController
                    Component.onCompleted: open()
                }
            }
        )",QUrl::fromLocalFile(QStringLiteral(CATH_QML_DIR "/recovery-qa.qml")));
        std::unique_ptr<QObject> window(c.create());
        QVERIFY2(window,qPrintable(c.errorString()));
        auto *wizard=window->findChild<QObject*>("pqBackupWizard");
        QVERIFY(wizard);
        QTRY_VERIFY(wizard->property("opened").toBool());
        auto find=[&](const char *name){return wizard->findChild<QObject*>(QString::fromLatin1(name));};
        auto *entry=find("pqVerifyCode"),*verify=find("pqVerify"),*status=find("pqSelectedFileStatus");
        QVERIFY(entry&&verify&&status);
        QVERIFY(!verify->property("enabled").toBool());
        QVERIFY(setup.beginPicker());
        setup.setSession("disposable-recovery-ui",true);
        QVERIFY(setup.waitingForPicker());
        QVERIFY(QMetaObject::invokeMethod(wizard,"completePicker",Q_ARG(QVariant,QVariant(2)),Q_ARG(QVariant,QVariant(file))));
        setup.setSession("disposable-recovery-ui",false);
        QTRY_COMPARE(wizard->property("selectedBackup").toUrl(),file);
        QVERIFY(wizard->property("visible").toBool());
        QVERIFY(!verify->property("enabled").toBool());

        // Reproduce switching apps to retrieve the recovery code after the
        // file has been selected. Do not retain typed secret across lock.
        entry->setProperty("text",QString("invalid"));
        QVERIFY(!verify->property("enabled").toBool());
        setup.setSession("disposable-recovery-ui",true);
        QVERIFY(!setup.unlocked());
        QVERIFY(!setup.hasCurrentProof());
        QCOMPARE(setup.stage(),PqSetup::VerifyFile);
        QVERIFY(entry->property("text").toString().isEmpty());
        QVERIFY(!setup.restore(file,code));
        setup.setSession("disposable-recovery-ui",false);
        QTRY_VERIFY(wizard->property("visible").toBool());
        QCOMPARE(wizard->property("selectedBackup").toUrl(),file);
        QCOMPARE(setup.stage(),PqSetup::VerifyFile);

        // A valid-format code for a different file cannot authorize.
        entry->setProperty("text",code.left(70));
        QVERIFY(!verify->property("enabled").toBool());
        entry->setProperty("text",code);
        QTRY_VERIFY(verify->property("enabled").toBool());
        QVERIFY(QMetaObject::invokeMethod(verify,"clicked"));
        QCOMPARE(setup.stage(),PqSetup::Verified);
        QCOMPARE(setup.backupState(),PqSetup::Confirmed);
        QVERIFY(setup.hasCurrentProof());
        QVERIFY(entry->property("text").toString().isEmpty());
        const auto owner=setup.owner();
        QVERIFY(!owner.isEmpty());
        setup.setSession("disposable-recovery-ui",true);
        QVERIFY(!setup.hasCurrentProof());
        setup.setSession("disposable-recovery-ui",false);
        QVERIFY(setup.hasCurrentProof());
        QCOMPARE(setup.owner(),owner);
        setup.setSession("different-disposable-wallet",false);
        QTRY_VERIFY(!wizard->property("visible").toBool());
        QVERIFY(!setup.hasCurrentProof());
        QVERIFY(setup.owner().isEmpty());
        QVERIFY(wizard->property("selectedBackup").toUrl().isEmpty());
        setup.setSession("disposable-recovery-ui",false);
        QCOMPARE(setup.backupState(),PqSetup::Confirmed);
        QCOMPARE(setup.owner(),owner);
        QVERIFY(!setup.hasCurrentProof());
    }
};
int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    app.setOrganizationName("CATH-Recovery-UI-QA");
    app.setApplicationName("DisposableRecoveryUi");
    RecoveryUiTest test;
    return QTest::qExec(&test,argc,argv);
}
#include "test_pq_recovery_ui.moc"
