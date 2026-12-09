#include "../pqjournal.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>
#include <cstdlib>
#include <limits>

using namespace cath_pq_journal;

namespace {
const Scope wallet{"disposable-wallet-address", QString(64, 'a'), QString(64, 'b')};
const Budget budget{205, 10};
const SignedTx first{QString(64, 'c'), QByteArray::fromHex("0500e0ff0100"), 100, 80, 15, 5};
const SignedTx second{QString(64, 'd'), QByteArray::fromHex("0500e0ff0200"), 99, 86, 9, 4};
const QString block1(64, 'e'), block2(64, 'f');

QByteArray bytes(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

bool write(const QString &path, const QByteArray &data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(data) == data.size();
}
}

class JournalTest final : public QObject
{
    Q_OBJECT
private slots:
    void budgetAndApproval()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Journal j(dir.path(), wallet);
        Snapshot state;
        QCOMPARE(j.read(state), Result::Empty);
        QCOMPARE(j.approve({99, 5}, first), Result::Invalid);
        QCOMPARE(j.approve({100, 4}, first), Result::Invalid);
        auto invalid = first;
        ++invalid.principal;
        QCOMPARE(j.approve(budget, invalid), Result::Invalid);
        invalid.source = 10;
        invalid.change = std::numeric_limits<quint64>::max();
        QCOMPARE(j.approve(budget, invalid), Result::Invalid);
        QCOMPARE(j.read(state), Result::Empty);
        QCOMPARE(j.approve(budget, first), Result::Ok);
        QCOMPARE(j.approve(budget, first), Result::Ok);
        QCOMPARE(j.approve({206, 10}, first), Result::Conflict);
        invalid = first;
        invalid.blob.append('!');
        QCOMPARE(j.approve(budget, invalid), Result::Conflict);
        QCOMPARE(j.read(state), Result::Ok);
        QCOMPARE(state.entries.size(), 1);
        QCOMPARE(state.entries.first().tx.blob, first.blob);
        QCOMPARE(state.control, Control::Active);
        QCOMPARE(state.budget.maxSource, budget.maxSource);
        QCOMPARE(state.budget.maxFee, budget.maxFee);
    }

    void isolatedAndAtomic()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Journal j(dir.path(), wallet);
        Snapshot state;
        {
            QLockFile held(dir.filePath("pq-migration-v1.lock"));
            QVERIFY(held.tryLock(0));
            QCOMPARE(j.approve(budget, first), Result::Busy);
            QCOMPARE(j.read(state), Result::Busy);
        }
        QCOMPARE(j.approve(budget, first), Result::Ok);
        const auto file = dir.filePath("pq-migration-v1.journal");
#ifndef Q_OS_WIN
        const auto p = QFileInfo(file).permissions();
        QVERIFY(!(p & (QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther | QFile::WriteOther)));
#endif
        const auto original = bytes(file);
        QVERIFY(!original.isEmpty());
        for (const Scope &foreign : {Scope{"another-wallet", wallet.genesis, wallet.owner},
                                    Scope{wallet.walletAddress, QString(64, 'c'), wallet.owner},
                                    Scope{wallet.walletAddress, wallet.genesis, QString(64, 'e')}}) {
            Journal wrong(dir.path(), foreign);
            QCOMPARE(j.read(state), Result::Ok);
            QCOMPARE(wrong.read(state), Result::Mismatch);
            QVERIFY(state.entries.isEmpty());
            QCOMPARE(wrong.approve(budget, first), Result::Mismatch);
        }
        auto bad = original;
        bad[bad.size()/2] ^= 1;
        for (const QByteArray &broken : {bad, original.chopped(1), original + QByteArray("tail")}) {
            QVERIFY(write(file, broken));
            QCOMPARE(j.read(state), Result::Corrupt);
            QCOMPARE(j.approve(budget, first), Result::Corrupt);
            QCOMPARE(bytes(file), broken);
        }
        QVERIFY(write(file, original));
        QCOMPARE(j.read(state), Result::Ok);
        QCOMPARE(state.entries.first().tx.blob, first.blob);
    }

    void canonicalProgressAndStop()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Journal j(dir.path(), wallet);
        Snapshot state;
        int calls = 0;
        const auto queue = [&](const SignedTx &tx) { ++calls; return tx.txid==first.txid && tx.blob==first.blob; };
        QCOMPARE(j.approve(budget, first), Result::Ok);
        QCOMPARE(j.append(second, {}), Result::Conflict);
        QCOMPARE(j.dispatchIfMissing(first.txid, Observation::Unknown, {}, queue), Result::Unknown);
        QCOMPARE(j.dispatchIfMissing(first.txid, Observation::InPool, {}, queue), Result::Conflict);
        QCOMPARE(j.dispatchIfMissing(first.txid, Observation::Missing, {}, queue), Result::Ok);
        QCOMPARE(j.observe(first.txid, Observation::InPool), Result::Ok);
        QCOMPARE(j.dispatchIfMissing(first.txid, Observation::Missing, {}, queue), Result::Conflict);
        QCOMPARE(j.append(second, {}), Result::Conflict);
        QCOMPARE(j.observe(first.txid, Observation::Confirmed, {}), Result::Invalid);
        QCOMPARE(j.observe(first.txid, Observation::Confirmed, block1), Result::Ok);
        QCOMPARE(j.append(second, {block2}), Result::Conflict);
        QCOMPARE(j.pause(), Result::Ok);
        QCOMPARE(j.append(second, {block1}), Result::Paused);
        QCOMPARE(j.read(state), Result::Ok);
        QCOMPARE(state.control, Control::Paused);
        QCOMPARE(j.resume(), Result::Ok);
        auto above = second;
        above.source = 106;
        above.principal = 93;
        // Although principal still fits, the public source debit includes the returned change.
        QCOMPARE(j.append(above, {block1}), Result::Invalid);
        above = second;
        above.fee = 6;
        above.principal = 84;
        QCOMPARE(j.append(above, {block1}), Result::Invalid);
        QCOMPARE(j.append(second, {block1}), Result::Ok);
        QCOMPARE(j.append(second, {block1}), Result::Ok);
        above=second;
        above.blob.append('!');
        QCOMPARE(j.append(above, {block1}), Result::Conflict);
        QCOMPARE(j.observe(first.txid, Observation::Unknown), Result::Unknown);
        QCOMPARE(j.observe(first.txid, Observation::Missing), Result::Ok);
        QCOMPARE(j.read(state), Result::Ok);
        QCOMPARE(state.entries[0].status, Status::Detached);
        QCOMPARE(state.entries[0].lastConfirmedBlock, block1);
        QCOMPARE(j.dispatchIfMissing(second.txid, Observation::Missing, {block1}, queue), Result::Conflict);
        QCOMPARE(j.dispatchIfMissing(first.txid, Observation::Missing, {}, queue), Result::Ok);
        QCOMPARE(j.observe(first.txid, Observation::Confirmed, block2), Result::Ok);
        QCOMPARE(j.dispatchIfMissing(second.txid, Observation::Missing, {block1}, queue), Result::Conflict);
        QCOMPARE(j.pause(), Result::Ok);
        QCOMPARE(j.dispatchIfMissing(second.txid, Observation::Missing, {block2}, queue), Result::Paused);
        QCOMPARE(j.stop(), Result::Ok);
        QCOMPARE(j.stop(), Result::Ok);
        QCOMPARE(j.resume(), Result::Stopped);
        QCOMPARE(j.pause(), Result::Stopped);
        QCOMPARE(j.approve(budget, first), Result::Stopped);
        QCOMPARE(j.append(second, {block2}), Result::Stopped);
        QCOMPARE(j.dispatchIfMissing(second.txid, Observation::Missing, {block2}, queue), Result::Stopped);
        QCOMPARE(j.observe(second.txid, Observation::Confirmed, block1), Result::Ok);
        QCOMPARE(j.read(state), Result::Ok);
        QCOMPARE(state.control, Control::Stopped);
        QCOMPARE(state.entries.size(), 2);
        QCOMPARE(calls, 2);
    }

    void processDeathBeforeAndDuringQueue()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Journal j(dir.path(), wallet);
        Snapshot recovered;
        auto run = [&](const QString &mode) {
            return QProcess::execute(QCoreApplication::applicationFilePath(), {mode, dir.path()});
        };
        QCOMPARE(run("--die-after-approval"), 73);
        QCOMPARE(j.read(recovered), Result::Ok);
        QCOMPARE(recovered.entries.first().tx.blob, first.blob);
        QCOMPARE(recovered.entries.first().status, Status::Prepared);
        QCOMPARE(run("--die-during-queue"), 74);
        // The child terminated while holding the journal lock. Both paths must recover the same candidate.
        QCOMPARE(j.read(recovered), Result::Ok);
        QCOMPARE(recovered.entries.first().tx.blob, first.blob);
        QCOMPARE(bytes(dir.filePath("recorded-queue-bytes")), first.blob);
        QCOMPARE(j.observe(first.txid, Observation::InPool), Result::Ok);
        QCOMPARE(j.dispatchIfMissing(first.txid, Observation::InPool, {},
                                    [](const SignedTx &) { return false; }), Result::Conflict);
        QCOMPARE(j.read(recovered), Result::Ok);
        QCOMPARE(recovered.entries.first().status, Status::InPool);
    }

    void fullFilesystemKeepsOriginal()
    {
        const auto folder = qEnvironmentVariable("CATH_PQ_JOURNAL_SMALL_FILESYSTEM");
        if (folder.isEmpty()) QSKIP("Supply an isolated small test filesystem for the ENOSPC regression");
        QTemporaryDir dir(QDir(folder).filePath("journal-XXXXXX"));
        QVERIFY(dir.isValid());
        Journal j(dir.path(), wallet);
        QCOMPARE(j.approve(budget, first), Result::Ok);
        QCOMPARE(j.observe(first.txid, Observation::Confirmed, block1), Result::Ok);
        auto enlarged=second;
        enlarged.blob = QByteArray(1024 * 1024, 'x');
        QCOMPARE(j.append(enlarged,{block1}), Result::IoError);
        Snapshot state;
        QCOMPARE(j.read(state), Result::Ok);
        QCOMPARE(state.entries.size(), 1);
        QCOMPARE(state.entries.first().status, Status::Confirmed);
        QCOMPARE(state.entries.first().tx.blob, first.blob);
    }
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc == 3 && app.arguments()[1].startsWith("--die-")) {
        Journal journal(app.arguments()[2], wallet);
        if (app.arguments()[1] == "--die-after-approval" && journal.approve(budget, first)==Result::Ok)
            std::_Exit(73);
        if (app.arguments()[1] == "--die-during-queue")
            journal.dispatchIfMissing(first.txid, Observation::Missing, {}, [&](const SignedTx &candidate) {
                if (write(QDir(app.arguments()[2]).filePath("recorded-queue-bytes"), candidate.blob)) std::_Exit(74);
                return false;
            });
        return 1;
    }
    JournalTest tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "test_pqjournal.moc"
