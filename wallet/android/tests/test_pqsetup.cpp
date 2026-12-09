#include "pqsetup.h"
#include <QCoreApplication>
#include <QFile>
#include <QCryptographicHash>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest/QTest>

class RecoveryTest final : public QObject {
    Q_OBJECT
private slots:
    void cancellationAndRestore();
    void savedStateSurvivesRestart();
    void existingOwnerRemainsCompatible();
};

void RecoveryTest::cancellationAndRestore()
{
    QTemporaryDir data;
    QVERIFY(data.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, data.path());
    const QUrl backup = QUrl::fromLocalFile(data.filePath("alpha.cathpq"));
    const QUrl other = QUrl::fromLocalFile(data.filePath("other.cathpq"));
    const QUrl altered = QUrl::fromLocalFile(data.filePath("altered.cathpq"));
    PqSetup setup;
    QVERIFY(setup.available());
    setup.generate();
    QCOMPARE(setup.stage(), PqSetup::Choose);
    setup.setSession("wallet-alpha", false);
    setup.generate();
    QVERIFY(!setup.recoveryCode().isEmpty());
    setup.reset();
    QVERIFY(setup.recoveryCode().isEmpty());
    QVERIFY(setup.owner().isEmpty());
    QVERIFY(!QFile::exists(backup.toLocalFile()));

    setup.generate();
    const auto code = setup.recoveryCode();
    QCOMPARE(code.size(), 78);
    QVERIFY(setup.beginPicker());
    setup.setSession("wallet-alpha", true);
    QVERIFY(setup.recoveryCode().isEmpty());
    QVERIFY(setup.waitingForPicker());
    QVERIFY(!setup.save(backup));
    setup.setSession("wallet-alpha", false);
    setup.finishPicker();
    QVERIFY(setup.save(backup));
    QCOMPARE(setup.backupState(), PqSetup::Saved);
    QVERIFY(setup.recoveryCode().isEmpty());
    QVERIFY(setup.owner().isEmpty());

    QFile source(backup.toLocalFile());
    QVERIFY(source.open(QIODevice::ReadOnly));
    const auto bytes = source.readAll();
    QVERIFY(bytes.startsWith("CATH-PQB"));
    QVERIFY(!bytes.contains(code.toLatin1()));
    auto tampered = bytes;
    tampered[tampered.size()/2] ^= 1;
    QFile damaged(altered.toLocalFile());
    QVERIFY(damaged.open(QIODevice::WriteOnly));
    QCOMPARE(damaged.write(tampered), tampered.size());
    damaged.close();
    QVERIFY(!setup.restore(altered, code));
    QVERIFY(!setup.restore(backup, QStringLiteral("legacy ").repeated(25)));
    QVERIFY(!setup.restore(backup, code.left(70)));
    {
        PqSetup alternate;
        alternate.setSession("another-wallet", false);
        alternate.generate();
        const auto otherCode = alternate.recoveryCode();
        QVERIFY(!alternate.save(backup));
        QVERIFY(alternate.save(other));
        QVERIFY(!setup.restore(other, otherCode));
        QVERIFY(!setup.restore(backup, otherCode));
        QVERIFY(setup.owner().isEmpty());
    }
    QVERIFY(setup.beginPicker());
    setup.setSession("wallet-alpha", true);
    QVERIFY(!setup.restore(backup, code));
    setup.setSession("wallet-alpha", false);
    setup.finishPicker();
    QVERIFY(setup.restore(backup, code));
    QCOMPARE(setup.stage(), PqSetup::Verified);
    const auto identity = setup.owner();
    QCOMPARE(identity.size(), 64);
    const auto key="security/pqSetupOwner/v1/"+QString::fromLatin1(QCryptographicHash::hash(QByteArray("wallet-alpha"),QCryptographicHash::Sha256).toHex());
    QCOMPARE(QSettings().value(key).toString(), identity);
    QCOMPARE(setup.backupState(), PqSetup::Confirmed);
    QVERIFY(setup.hasCurrentProof());
    QCOMPARE(QProcess::execute(QCoreApplication::applicationFilePath(), {"--restart", data.path(), identity}), 0);

    setup.reset();
    QCOMPARE(setup.backupState(),PqSetup::Confirmed);
    setup.beginRestore();
    setup.setSession("wallet-alpha", true);
    QVERIFY(!setup.hasCurrentProof());
    QCOMPARE(setup.stage(), PqSetup::VerifyFile);
    QVERIFY(setup.owner().isEmpty());
    setup.setSession("wallet-alpha",false);
    QVERIFY(setup.hasCurrentProof());
    QCOMPARE(setup.owner(),identity);
    setup.setSession("",false);
    setup.setSession("wallet-alpha",false);
    QVERIFY(!setup.hasCurrentProof());
    setup.setSession("wallet-beta", false);
    QVERIFY(setup.owner().isEmpty());
    setup.generate();
    QVERIFY(setup.beginPicker());
    setup.setSession("wallet-alpha", false);
    QCOMPARE(setup.stage(), PqSetup::Choose);
    QVERIFY(!setup.waitingForPicker());
    QVERIFY(!setup.save(other));
    QCOMPARE(setup.owner(), identity);
}

void RecoveryTest::savedStateSurvivesRestart()
{
    QTemporaryDir d;QVERIFY(d.isValid());
    QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,d.path());
    auto file=QUrl::fromLocalFile(d.filePath("one.cathpq"));
    QString code;
    {
        PqSetup original;original.setSession("wallet-saved",false);
        QCOMPARE(original.backupState(),PqSetup::Missing);
        original.generate();code=original.recoveryCode();
        QVERIFY(original.save(file));
        QCOMPARE(original.backupState(),PqSetup::Saved);
        QVERIFY(original.owner().isEmpty());
        QVERIFY(original.recoveryCode().isEmpty());
    }
    const auto keys=QSettings().allKeys();
    QCOMPARE(keys.size(),1);
    QVERIFY(keys.first().startsWith("security/pqSetupSavedOwner/v1/"));
    const auto commitment=QSettings().value(keys.first()).toString();
    QCOMPARE(commitment.size(),64);
    QVERIFY(!QSettings().value(keys.first()).toString().contains(code));
    QCOMPARE(QProcess::execute(QCoreApplication::applicationFilePath(),{"--saved-restart",d.path(),commitment}),0);
    PqSetup resumed;resumed.setSession("wallet-saved",false);
    QCOMPARE(resumed.backupState(),PqSetup::Saved);
    QCOMPARE(resumed.stage(),PqSetup::VerifyFile);
    resumed.reset();QCOMPARE(resumed.stage(),PqSetup::VerifyFile);
    resumed.generate();QVERIFY(resumed.recoveryCode().isEmpty());
    resumed.setSession("wallet-saved",true);QCOMPARE(resumed.backupState(),PqSetup::Hidden);
    resumed.setSession("wallet-saved",false);QCOMPARE(resumed.stage(),PqSetup::VerifyFile);
    // A wallet with its own backup must not replace the pending identity.
    PqSetup other;other.setSession("wallet-other",false);other.generate();
    auto otherCode=other.recoveryCode();
    auto otherFile=QUrl::fromLocalFile(d.filePath("two.cathpq"));
    QVERIFY(other.save(otherFile));
    QVERIFY(!resumed.restore(otherFile,otherCode));
    QCOMPARE(resumed.error(),QString("identity-mismatch"));
    QVERIFY(!resumed.restore(file,otherCode));
    QCOMPARE(resumed.error(),QString("restore"));
    QVERIFY(!resumed.restore(QUrl::fromLocalFile(d.filePath("missing.cathpq")),code));
    QCOMPARE(resumed.error(),QString("file-read"));
    QVERIFY(!resumed.restore(file,code.left(70)));
    QCOMPARE(resumed.error(),QString("code-format"));
    QCOMPARE(resumed.backupState(),PqSetup::Saved);
    auto wrapped=code;
    wrapped.insert(9,QChar(u'\n'));
    wrapped.insert(20,QChar(u'\t'));
    QVERIFY(resumed.validRecoveryCode(wrapped));
    QVERIFY(!resumed.validRecoveryCode(wrapped.left(40)));
    QVERIFY(resumed.restore(file,wrapped));
    QCOMPARE(resumed.owner(),commitment);
    QCOMPARE(resumed.backupState(),PqSetup::Confirmed);
    resumed.reset();
    QCOMPARE(resumed.stage(),PqSetup::Choose);
    QCOMPARE(resumed.backupState(),PqSetup::Confirmed);
    resumed.setSession("wallet-new",false);
    QCOMPARE(resumed.backupState(),PqSetup::Missing);
    resumed.setSession("wallet-saved",false);
    QCOMPARE(resumed.backupState(),PqSetup::Confirmed);
    QCOMPARE(resumed.owner(),commitment);
}
void RecoveryTest::existingOwnerRemainsCompatible()
{
    QTemporaryDir d;QVERIFY(d.isValid());
    QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,d.path());
    const QString key="security/pqSetupOwner/v1/"+QString::fromLatin1(QCryptographicHash::hash(QByteArray("wallet-existing"),QCryptographicHash::Sha256).toHex());
    const QString existing(64,u'a');
    {QSettings old;old.setValue(key,existing);old.sync();}
    PqSetup setup;setup.setSession("wallet-existing",false);
    QCOMPARE(setup.backupState(),PqSetup::Confirmed);
    QCOMPARE(setup.owner(),existing);
    setup.generate();QVERIFY(setup.recoveryCode().isEmpty());
    setup.setSession("wallet-existing",true);
    QCOMPARE(setup.backupState(),PqSetup::Hidden);
    setup.setSession("wallet-existing",false);
    QCOMPARE(setup.owner(),existing);
    {QSettings corrupt;corrupt.setValue(key,"invalid");corrupt.sync();}
    setup.reset();QCOMPARE(setup.backupState(),PqSetup::StorageError);
    setup.generate();QVERIFY(setup.recoveryCode().isEmpty());
    setup.beginRestore();QCOMPARE(setup.stage(),PqSetup::Choose);
    QCOMPARE(QSettings().value(key).toString(),QString("invalid"));
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    app.setApplicationName("EncryptedRecoveryTest");
    app.setOrganizationName("CATH-QA");
    if (app.arguments().value(1) == "--restart") {
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, app.arguments().value(2));
        PqSetup restored;
        restored.setSession("wallet-alpha", false);
        return restored.owner() == app.arguments().value(3) ? 0 : 1;
    }
    if (app.arguments().value(1) == "--saved-restart") {
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,app.arguments().value(2));
        PqSetup restored;restored.setSession("wallet-saved",false);
        const auto keys=QSettings().allKeys();
        return restored.backupState()==PqSetup::Saved && restored.stage()==PqSetup::VerifyFile &&
          restored.owner().isEmpty() && keys.size()==1 && QSettings().value(keys.first()).toString()==app.arguments().value(3)?0:1;
    }
    RecoveryTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "test_pqsetup.moc"
