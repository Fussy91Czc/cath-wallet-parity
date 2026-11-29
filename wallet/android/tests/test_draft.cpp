#include "../wallet.h"

#include <QtTest>

class DraftTest final : public QObject {
    Q_OBJECT
private slots:
    void canonicalAmounts()
    {
        Wallet wallet;
        QSignalSpy changed(&wallet, &Wallet::draftChanged);
        const QString recipient("DevelopmentRecipient1");
        QVERIFY(wallet.prepare("  " + recipient + "  ", QStringLiteral("1 234,12345678"), "Test").isEmpty());
        QCOMPARE(wallet.draft().value("recipient").toString(), recipient);
        QCOMPARE(wallet.draft().value("amount").toString(), QStringLiteral("1 234,123 456 78"));
        QCOMPARE(wallet.draft().value("note").toString(), QStringLiteral("Test"));
        QCOMPARE(changed.count(), 1);
        QVERIFY(wallet.prepare(recipient, "184467440737.09551615", "").isEmpty());
        QCOMPARE(changed.count(), 2);
        wallet.clearDraft();
        QVERIFY(wallet.draft().isEmpty());
        QVERIFY(!wallet.audioReady());
        QCOMPARE(changed.count(), 3);
    }

    void rejectsInvalidDraftWithoutReplacingPrevious()
    {
        Wallet wallet;
        const QString recipient("DevelopmentRecipient1");
        QVERIFY(wallet.prepare(recipient, "1", "").isEmpty());
        const auto original = wallet.draft();
        for (const auto &amount : {"0", "-1", "9,000000001", "7.1,5", "184467440737.09551616", "1e10"})
            QVERIFY2(!wallet.prepare(recipient, amount, "").isEmpty(), amount);
        QVERIFY(!wallet.prepare("bad\naddress", "1", "").isEmpty());
        QVERIFY(!wallet.prepare(recipient, "1", QString(281, QLatin1Char('x'))).isEmpty());
        QCOMPARE(wallet.draft(), original);
    }
};

QTEST_GUILESS_MAIN(DraftTest)
#include "test_draft.moc"
