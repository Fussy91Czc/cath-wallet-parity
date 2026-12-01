#include "../walletbooks.h"
#include <QFile>
#include <QTemporaryDir>
#include <QUuid>
#include <QtTest>

class BookRecoveryTest : public QObject {
    Q_OBJECT
private slots:
    void portableRecoveryAndSwitching() {
        QTemporaryDir first, clean;
        QVERIFY(first.isValid() && clean.isValid());
        const QString oldRoot=first.filePath("app"), cleanRoot=clean.filePath("new-install");
        const QUrl file=QUrl::fromLocalFile(first.filePath("private-test.cathkeys"));
        const auto unique=[] {return QUuid::createUuid().toString(QUuid::WithoutBraces);};
        const QString pass=unique(), newPass=unique(), personal=QStringLiteral("Má vlastní zkušební slova ")+unique();
        NativeWallet wallet(oldRoot);
        WalletBooks books(oldRoot,wallet);
        auto address=[&wallet]{return wallet.property("address").toString();};
        wallet.access(pass);
        QTRY_VERIFY_WITH_TIMEOUT(wallet.isOpen() && !wallet.busy(),100000);
        const QString original=address();
        books.add("random","incorrect",{},{});QVERIFY(!books.busy());QCOMPARE(address(),original);
        books.add("random",pass,{},{});
        QTRY_VERIFY_WITH_TIMEOUT(!books.busy(),100000);
        QVERIFY2(books.entries().size()==2,qPrintable(books.status()));
        QTRY_VERIFY_WITH_TIMEOUT(wallet.isOpen() && !wallet.busy(),90000);
        const QString generated=address();QVERIFY(generated!=original);
        wallet.reveal(pass);QTRY_VERIFY_WITH_TIMEOUT(!wallet.words().isEmpty(),12000);
        const QString seed=wallet.words();QVERIFY(seed.split(' ').size()==25);wallet.hideWords();
        QTRY_VERIFY_WITH_TIMEOUT(!wallet.busy(),90000);
        books.add("seed",pass,seed,{});
        QTRY_VERIFY_WITH_TIMEOUT(!books.busy(),90000);QCOMPARE(address(),generated);QCOMPARE(books.entries().size(),2);
        QTRY_VERIFY_WITH_TIMEOUT(!wallet.busy(),90000);
        books.add("personal",pass,personal,file);
        QTRY_VERIFY_WITH_TIMEOUT(!books.busy(),100000);QVERIFY2(books.entries().size()==3,qPrintable(books.status()));
        QTRY_VERIFY_WITH_TIMEOUT(wallet.isOpen() && !wallet.busy(),90000);
        const QString personalAddress=address();QVERIFY(personalAddress!=generated && personalAddress!=original);
        wallet.revealPersonal(pass);QTRY_VERIFY_WITH_TIMEOUT(!wallet.words().isEmpty(),12000);
        QVERIFY(wallet.words()==personal);wallet.hideWords();
        QFile archive(file.toLocalFile());QVERIFY(archive.open(QIODevice::ReadOnly));const auto bytes=archive.readAll();archive.close();
        QVERIFY(!bytes.isEmpty() && !bytes.contains(personal.toUtf8()));
        QFile index(oldRoot+"/books.json");QVERIFY(index.open(QIODevice::ReadOnly));QVERIFY(!index.readAll().contains(personal.toUtf8()));index.close();
        const QString personalId=books.activeId();
        // Match the UI: wallet selection is enabled only when no operation is busy.
        QTRY_VERIFY_WITH_TIMEOUT(!books.busy() && !wallet.busy(),90000);
        books.select("original");
        QCOMPARE(books.activeId(),QStringLiteral("original"));
        QVERIFY(!wallet.isOpen());wallet.access(pass);
        QTRY_VERIFY_WITH_TIMEOUT(wallet.isOpen() && !wallet.busy(),90000);QCOMPARE(address(),original);
        wallet.lock();
        {
            NativeWallet restarted(oldRoot);WalletBooks saved(oldRoot,restarted);
            QCOMPARE(saved.entries().size(),3);saved.select(personalId);restarted.access(pass);
            QTRY_VERIFY_WITH_TIMEOUT(restarted.isOpen() && !restarted.busy(),90000);
            QCOMPARE(restarted.property("address").toString(),personalAddress);
        }
        NativeWallet other(cleanRoot);WalletBooks imported(cleanRoot,other);
        imported.add("backup",newPass,personal+"oops",file);
        QTRY_VERIFY_WITH_TIMEOUT(!imported.busy(),90000);
        QVERIFY(!other.exists() && !other.isOpen() && imported.entries().isEmpty());
        imported.add("backup",newPass,personal,file);
        QTRY_VERIFY_WITH_TIMEOUT(!imported.busy(),100000);
        QVERIFY2(imported.entries().size()==1,qPrintable(imported.status()));
        QTRY_VERIFY_WITH_TIMEOUT(other.isOpen() && !other.busy(),90000);
        QCOMPARE(other.property("address").toString(),personalAddress);
        other.revealPersonal(newPass);QTRY_VERIFY_WITH_TIMEOUT(!other.words().isEmpty(),12000);
        QVERIFY(other.words()==personal);other.hideWords();
        QTRY_VERIFY_WITH_TIMEOUT(!imported.busy() && !other.busy(),90000);
        imported.add("seed",newPass,seed,{});
        QTRY_VERIFY_WITH_TIMEOUT(!imported.busy(),100000);
        QCOMPARE(imported.entries().size(),2);
        QTRY_VERIFY_WITH_TIMEOUT(other.isOpen() && !other.busy(),90000);
        QCOMPARE(other.property("address").toString(),generated);
        qInfo("Verified random generation, native recovery, protected backup with arbitrary Unicode words, bad credentials, selection and cold restart.");
    }
};
QTEST_GUILESS_MAIN(BookRecoveryTest)
#include "test_books.moc"
