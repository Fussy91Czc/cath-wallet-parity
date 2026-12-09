#include "../pqjournal.h"

#include <QCoreApplication>
#include <QCryptographicHash>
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

    void separateConsentPreservesOriginalBudget_data()
    {
        QTest::addColumn<int>("control");
        QTest::newRow("active-exhausted") << int(Control::Active);
        QTest::newRow("paused") << int(Control::Paused);
        QTest::newRow("stopped") << int(Control::Stopped);
    }

    void separateConsentPreservesOriginalBudget()
    {
        QFETCH(int, control);
        QTemporaryDir dir;
        Journal j(dir.path(), wallet);
        const Budget exhausted{100, 5};
        QCOMPARE(j.approve(exhausted, first), Result::Ok);
        QCOMPARE(j.observe(first.txid, Observation::Confirmed, block1), Result::Ok);
        if (control == int(Control::Paused)) QCOMPARE(j.pause(), Result::Ok);
        if (control == int(Control::Stopped)) QCOMPARE(j.stop(), Result::Ok);
        const auto path = dir.filePath("pq-migration-v1.journal");
        const auto original = bytes(path);
        QVERIFY(original.startsWith(QByteArray("CATH-PQ-MIGRATION-JOURNAL\x01")));
        Snapshot state;
        QCOMPARE(j.read(state), Result::Ok);
        QVERIFY(state.consents.isEmpty());
        QCOMPARE(bytes(path), original);
        const auto expected = Control(control);
        QCOMPARE(j.approveNextBatch({99, 4}, second, {}, expected), Result::Conflict);
        QCOMPARE(j.approveNextBatch({99, 4}, second, {block2}, expected), Result::Conflict);
        QCOMPARE(j.approveNextBatch({100, 5}, first, {block1}, expected), Result::Conflict);
        QCOMPARE(bytes(path), original);
        QCOMPARE(j.approveNextBatch({99, 4}, second, {block1}, expected), Result::Ok);
        QVERIFY(bytes(path).startsWith(QByteArray("CATH-PQ-MIGRATION-JOURNAL\x02")));
        Journal restarted(dir.path(), wallet);
        QCOMPARE(restarted.read(state), Result::Ok);
        QCOMPARE(state.budget.maxSource, exhausted.maxSource);
        QCOMPARE(state.budget.maxFee, exhausted.maxFee);
        QCOMPARE(state.entries.size(), 2);
        QCOMPARE(state.entries.first().tx.txid, first.txid);
        QCOMPARE(state.entries.first().tx.blob, first.blob);
        QCOMPARE(state.entries.first().lastConfirmedBlock, block1);
        QCOMPARE(state.entries.first().status, Status::Confirmed);
        QCOMPARE(state.entries.last().tx.blob, second.blob);
        QCOMPARE(state.control, Control::Active);
        QCOMPARE(state.consents.size(), 1);
        QCOMPARE(state.consents.first().firstEntry, qsizetype(1));
        QCOMPARE(state.consents.first().budget.maxSource, quint64(99));
        QCOMPARE(state.consents.first().budget.maxFee, quint64(4));
        // A later explicit consent retains both earlier budgets and all wire bytes.
        QCOMPARE(restarted.observe(second.txid, Observation::Confirmed, block2), Result::Ok);
        QCOMPARE(restarted.stop(), Result::Ok);
        QCOMPARE(restarted.resume(), Result::Stopped);
        auto third = first;
        third.txid = QString(64, '1'); third.blob.append('3');
        QCOMPARE(restarted.approveNextBatch({100, 5}, third, {block1, block2}, Control::Stopped), Result::Ok);
        QCOMPARE(restarted.read(state), Result::Ok);
        QCOMPARE(state.entries.size(), 3); QCOMPARE(state.consents.size(), 2);
        QCOMPARE(state.consents[0].budget.maxSource, quint64(99));
        QCOMPARE(state.consents[1].firstEntry, qsizetype(2));
        QCOMPARE(state.consents[1].budget.maxSource, quint64(100));
        QCOMPARE(state.budget.maxSource, exhausted.maxSource);
    }

    void newConsentRejectsStopRaceAndInvalidLimits()
    {
        QTemporaryDir dir;
        Journal j(dir.path(), wallet);
        QCOMPARE(j.approve({100, 5}, first), Result::Ok);
        QCOMPARE(j.observe(first.txid, Observation::Confirmed, block1), Result::Ok);
        // The user observed Active, then a later stop wins before durable approval.
        QCOMPARE(j.stop(), Result::Ok);
        const auto path = dir.filePath("pq-migration-v1.journal");
        const auto original = bytes(path);
        QCOMPARE(j.approveNextBatch({99, 4}, second, {block1}, Control::Active), Result::Conflict);
        QCOMPARE(j.approveNextBatch({4, 4}, second, {block1}, Control::Stopped), Result::Invalid);
        QCOMPARE(j.approveNextBatch({98, 4}, second, {block1}, Control::Stopped), Result::Invalid);
        QCOMPARE(j.approveNextBatch({99, 3}, second, {block1}, Control::Stopped), Result::Invalid);
        QCOMPARE(bytes(path), original);
        QCOMPARE(j.observe(first.txid, Observation::Missing), Result::Ok);
        const auto detached = bytes(path);
        QCOMPARE(j.approveNextBatch({99, 4}, second, {block1}, Control::Stopped), Result::Conflict);
        QCOMPARE(bytes(path), detached);
    }

    void newConsentRejectsAggregateOverflow()
    {
        QTemporaryDir dir;
        Journal j(dir.path(), wallet);
        auto large = first;
        large.source = std::numeric_limits<quint64>::max() - 1;
        large.fee = 1; large.change = 0; large.principal = large.source - large.fee;
        QCOMPARE(j.approve({large.source, 1}, large), Result::Ok);
        QCOMPARE(j.observe(large.txid, Observation::Confirmed, block1), Result::Ok);
        const auto path = dir.filePath("pq-migration-v1.journal");
        const auto original = bytes(path);
        QCOMPARE(j.approveNextBatch({99, 4}, second, {block1}, Control::Active), Result::Invalid);
        QCOMPARE(bytes(path), original);
    }

    void replacementConsentNeverRevivesHistoricalWireOrUnusedAllowance()
    {
        QTemporaryDir dir;
        Journal j(dir.path(), wallet);
        QCOMPARE(j.approve({100, 5}, first), Result::Ok);
        QCOMPARE(j.observe(first.txid, Observation::Confirmed, block1), Result::Ok);
        QCOMPARE(j.stop(), Result::Ok);
        QCOMPARE(j.approveNextBatch({10000, 5000}, second, {block1}, Control::Stopped), Result::Ok);
        QCOMPARE(j.observe(second.txid, Observation::Confirmed, block2), Result::Ok);
        auto third = first;
        third.txid = QString(64, '1'); third.blob.append('3');
        const auto path = dir.filePath("pq-migration-v1.journal");
        const auto original = bytes(path);
        // The large unspent cap does not authorize another transaction.
        QCOMPARE(j.append(third, {block1, block2}), Result::Conflict);
        QCOMPARE(bytes(path), original);
        QCOMPARE(j.observe(first.txid, Observation::Missing), Result::Ok);
        int calls = 0;
        QCOMPARE(j.dispatchIfMissing(first.txid, Observation::Missing, {},
            [&](const SignedTx &){++calls;return true;}), Result::Stopped);
        QCOMPARE(calls, 0);
        QCOMPARE(j.approveNextBatch({100, 5}, third, {block1, block2}, Control::Active), Result::Conflict);
        QCOMPARE(j.observe(first.txid, Observation::Confirmed, block1), Result::Ok);
        QCOMPARE(j.approveNextBatch({100, 5}, third, {block1, block2}, Control::Active), Result::Ok);
        Snapshot state;QCOMPARE(j.read(state), Result::Ok);
        QCOMPARE(state.entries.size(), 3); QCOMPARE(state.consents.size(), 2);
        // A rehashed v2 file with an extra transaction under one new consent is invalid.
        const auto valid = bytes(path);
        auto malformed = valid.chopped(32);
        malformed.chop(20);
        const auto countAt = malformed.size()-24;
        malformed[countAt]=0;malformed[countAt+1]=0;malformed[countAt+2]=0;malformed[countAt+3]=1;
        malformed.append(QCryptographicHash::hash(malformed,QCryptographicHash::Sha256));
        QVERIFY(write(path,malformed));
        QCOMPARE(j.read(state),Result::Corrupt);
        QVERIFY(state.entries.isEmpty());
        QVERIFY(write(path,valid));
    }

    void malformedV2ConsentFailsClosed()
    {
        QTemporaryDir dir;
        Journal j(dir.path(), wallet);
        QCOMPARE(j.approve({100, 5}, first), Result::Ok);
        QCOMPARE(j.observe(first.txid, Observation::Confirmed, block1), Result::Ok);
        QCOMPARE(j.approveNextBatch({99, 4}, second, {block1}, Control::Active), Result::Ok);
        const auto path = dir.filePath("pq-migration-v1.journal");
        const auto original = bytes(path);
        const auto repairDigest = [](QByteArray value) {
            value.chop(32);
            value.append(QCryptographicHash::hash(value, QCryptographicHash::Sha256));
            return value;
        };
        auto emptyCount = original, firstIndexZero = original, emptyBudget = original;
        // One v2 consent is count(4), first-entry(4), source(8), fee(8), then digest(32).
        for (int i=0;i<4;++i) emptyCount[emptyCount.size()-56+i]=0;
        for (int i=0;i<4;++i) firstIndexZero[firstIndexZero.size()-52+i]=0;
        for (int i=0;i<8;++i) emptyBudget[emptyBudget.size()-48+i]=0;
        for (const auto &invalid : {repairDigest(emptyCount), repairDigest(firstIndexZero), repairDigest(emptyBudget), original.chopped(1)}) {
            QVERIFY(write(path, invalid));
            Snapshot state;
            QCOMPARE(j.read(state), Result::Corrupt);
            QVERIFY(state.entries.isEmpty()); QVERIFY(state.consents.isEmpty());
            QCOMPARE(j.approveNextBatch({99, 4}, second, {block1}, Control::Active), Result::Corrupt);
            QCOMPARE(bytes(path), invalid);
        }
        QVERIFY(write(path, original));
        Snapshot restored;
        QCOMPARE(j.read(restored), Result::Ok);
        QCOMPARE(restored.entries.size(), 2); QCOMPARE(restored.consents.size(), 1);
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
