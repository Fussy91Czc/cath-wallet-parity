#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <QtGlobal>
#include <functional>

namespace cath_pq_journal {

struct Scope {
    QString walletAddress;
    QString genesis;
    QString owner;
};

struct Budget {
    quint64 maxSource = 0;
    quint64 maxFee = 0;
};

// The caller obtains and independently validates txid, owner, amounts and network
// against these signed bytes using the native transaction format before approval.
struct SignedTx {
    QString txid;
    QByteArray blob;
    quint64 source = 0;
    quint64 principal = 0;
    quint64 change = 0;
    quint64 fee = 0;
};

enum class Control { Active, Paused, Stopped };
enum class Status { Prepared, Missing, InPool, Confirmed, Detached };
enum class Observation { Unknown, Missing, InPool, Confirmed };
enum class Result { Ok, Empty, Busy, Invalid, Mismatch, Conflict, Corrupt, IoError, Unknown, Paused, Stopped };

struct Entry {
    SignedTx tx;
    Status status = Status::Prepared;
    QString lastConfirmedBlock;
};

struct NewConsent {
    qsizetype firstEntry = 0;
    Budget budget;
};

struct Snapshot {
    Budget budget;
    Control control = Control::Active;
    QList<Entry> entries;
    // V1 has no additional consents. V2 preserves the original budget and records
    // each explicit replacement budget from its first newly approved transaction.
    QList<NewConsent> consents;
};

// The directory must be the existing private data directory of the unlocked wallet.
// Each operation locks the same on-disk journal. A failed read clears the output.
class Journal final {
public:
    Journal(QString walletDirectory, Scope scope);
    Result read(Snapshot &out) const;
    // This schema records only an explicit public-amount consent, with a fixed cumulative budget.
    // Native verification and the user's approval must precede the first durable write.
    Result approve(const Budget &budget, const SignedTx &first) const;
    // In order, supply the currently verified canonical blocks of ALL earlier transactions.
    // Only the exact originally recorded wire for a given txid can ever be returned to relay.
    Result append(const SignedTx &next, const QStringList &confirmedBlocks) const;
    // A new explicit consent replaces the unused allowance of a previous plan.
    // All historical entries and budgets remain intact. The expected control and
    // freshly verified complete prefix prevent reviving an obsolete approval.
    Result approveNextBatch(const Budget &budget, const SignedTx &next,
                            const QStringList &confirmedBlocks, Control expectedControl) const;
    Result pause() const;
    Result resume() const;
    Result stop() const;
    // Queue the exact persisted wire while owning the journal lock, serialized with pause/stop.
    // `current` and `confirmedBlocks` must come from fresh trusted-node lookups. The callback
    // only queues the existing blob and must not re-enter the journal or block on network I/O.
    Result dispatchIfMissing(const QString &txid, Observation current, const QStringList &confirmedBlocks,
                             const std::function<bool(const SignedTx &)> &queue) const;
    // A current, authoritative node lookup supplies the observation and block hash.
    // A historical Missing/Detached status must never authorize a new relay.
    Result observe(const QString &txid, Observation found, const QString &blockHash = {}) const;
private:
    QString directory;
    Scope identity;
};

}
