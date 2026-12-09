#include "pqjournal.h"

#include "splitpayment.h"
#include <QBuffer>
#include <QCryptographicHash>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QSaveFile>
#include <QSet>
#include <QUuid>
#include <algorithm>
#include <limits>
#include <utility>

#ifdef Q_OS_WIN
#include <qt_windows.h>

#else
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace cath_pq_journal {
namespace {
constexpr auto maxSize = cath_split::journalLimit;
constexpr qsizetype digestSize = 32;
constexpr auto journalName = "pq-migration-v1.journal";
const QByteArray magicV1("CATH-PQ-MIGRATION-JOURNAL\x01");
const QByteArray magicV2("CATH-PQ-MIGRATION-JOURNAL\x02");
const QByteArray zeroHash(digestSize, '\0');

QByteArray hash(const QByteArray &input)
{
    return QCryptographicHash::hash(input, QCryptographicHash::Sha256);
}

bool validId(const QString &id)
{
    if (id.size() != 64 || id == QString(64, '0')) return false;
    return std::all_of(id.cbegin(), id.cend(), [](QChar c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    });
}

bool validScope(const Scope &scope)
{
    return !scope.walletAddress.isEmpty() && scope.walletAddress.size() <= 256 &&
           validId(scope.genesis) && validId(scope.owner);
}

QByteArray scopeBytes(const Scope &scope)
{
    return hash(scope.walletAddress.toUtf8()) + QByteArray::fromHex(scope.genesis.toLatin1()) +
           QByteArray::fromHex(scope.owner.toLatin1());
}

bool validSnapshot(const Snapshot &state)
{
    const auto &entries = state.entries;
    if (!state.budget.maxSource || entries.isEmpty() || entries.size() > 1024 ||
        state.consents.size() >= entries.size()) return false;
    qsizetype previousStart = 0;
    for (const auto &consent : state.consents) {
        if (consent.firstEntry <= previousStart || consent.firstEntry >= entries.size() ||
            !consent.budget.maxFee || consent.budget.maxSource <= consent.budget.maxFee) return false;
        if (previousStart && consent.firstEntry != previousStart + 1) return false;
        previousStart = consent.firstEntry;
    }
    if (!state.consents.isEmpty() && previousStart != entries.size() - 1) return false;
    quint64 remainingSource = state.budget.maxSource, remainingFee = state.budget.maxFee;
    quint64 totalSource = 0;
    qsizetype bytesRemaining = maxSize;
    qsizetype consentIndex = 0;
    QSet<QString> ids;
    for (qsizetype i = 0; i < entries.size(); ++i) {
        if (consentIndex < state.consents.size() && state.consents[consentIndex].firstEntry == i) {
            const auto &budget = state.consents[consentIndex++].budget;
            remainingSource = budget.maxSource;
            remainingFee = budget.maxFee;
        }
        const auto &entry = entries[i];
        const auto &tx = entry.tx;
        if (!validId(tx.txid) || ids.contains(tx.txid) || tx.blob.isEmpty() ||
            tx.blob.size() > bytesRemaining || !tx.principal ||
            tx.source > std::numeric_limits<quint64>::max() - totalSource ||
            tx.source > remainingSource || tx.fee > remainingFee || tx.fee > tx.source ||
            tx.change > tx.source - tx.fee || tx.principal != tx.source - tx.fee - tx.change) return false;
        ids.insert(tx.txid);
        totalSource += tx.source;
        bytesRemaining -= tx.blob.size();
        remainingSource -= tx.source;
        remainingFee -= tx.fee;
    }
    return true;
}

bool sameTx(const SignedTx &a, const SignedTx &b)
{
    return a.txid == b.txid && a.blob == b.blob && a.source == b.source &&
           a.principal == b.principal && a.change == b.change && a.fee == b.fee;
}

Result permission(Control control)
{
    if (control == Control::Paused) return Result::Paused;
    if (control == Control::Stopped) return Result::Stopped;
    return Result::Ok;
}

bool canonicalPrefix(const QList<Entry> &entries, qsizetype size, const QStringList &blocks)
{
    if (blocks.size() != size) return false;
    for (qsizetype i = 0; i < size; ++i) {
        if (entries[i].status != Status::Confirmed || entries[i].lastConfirmedBlock != blocks[i])
            return false;
    }
    return true;
}

QByteArray readBytes(QDataStream &stream, qsizetype size)
{
    if (size <= 0 || size > maxSize || stream.device()->bytesAvailable() < size) {
        stream.setStatus(QDataStream::ReadCorruptData);
        return {};
    }
    QByteArray out(size, Qt::Uninitialized);
    if (stream.readRawData(out.data(), int(size)) != size) return {};
    return out;
}

void put(QDataStream &stream, const QByteArray &data)
{
    stream.writeRawData(data.constData(), int(data.size()));
}

QByteArray encode(const Scope &identity, const Snapshot &state)
{
    QByteArray bytes;
    QDataStream out(&bytes, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::BigEndian);
    put(out, state.consents.isEmpty() ? magicV1 : magicV2);
    put(out, scopeBytes(identity));
    out << state.budget.maxSource << state.budget.maxFee << quint8(state.control) << quint32(state.entries.size());
    for (const auto &entry : state.entries) {
        const auto &tx = entry.tx;
        put(out, QByteArray::fromHex(tx.txid.toLatin1()));
        out << tx.source << tx.principal << tx.change << tx.fee << quint8(entry.status);
        put(out, entry.lastConfirmedBlock.isEmpty() ? zeroHash : QByteArray::fromHex(entry.lastConfirmedBlock.toLatin1()));
        out << quint32(tx.blob.size());
        put(out, tx.blob);
        if (bytes.size() > maxSize - digestSize) return {};
    }
    if (!state.consents.isEmpty()) {
        out << quint32(state.consents.size());
        for (const auto &consent : state.consents)
            out << quint32(consent.firstEntry) << consent.budget.maxSource << consent.budget.maxFee;
    }
    if (out.status() != QDataStream::Ok || bytes.size() > maxSize - digestSize) return {};
    bytes.append(hash(bytes));
    return bytes;
}

Result decode(const QByteArray &bytes, const Scope &scope, Snapshot &out)
{
    const bool version2 = bytes.startsWith(magicV2);
    if (bytes.size() > maxSize || bytes.size() <= magicV1.size() + 4 * digestSize ||
        (!version2 && !bytes.startsWith(magicV1))) return Result::Corrupt;
    auto payload = bytes.first(bytes.size() - digestSize);
    if (hash(payload) != QByteArrayView(bytes).last(digestSize)) return Result::Corrupt;
    QBuffer buffer(&payload);
    buffer.open(QIODevice::ReadOnly);
    buffer.seek(magicV1.size());
    QDataStream in(&buffer);
    in.setByteOrder(QDataStream::BigEndian);
    if (readBytes(in, 3 * digestSize) != scopeBytes(scope)) return Result::Mismatch;
    Snapshot parsed;
    quint32 count = 0;
    quint8 control = 0;
    in >> parsed.budget.maxSource >> parsed.budget.maxFee >> control >> count;
    if (control > quint8(Control::Stopped)) return Result::Corrupt;
    parsed.control = Control(control);
    // Minimum encoded entry includes two hashes, four amounts, a state, a size and one byte of wire.
    constexpr int minEntryBytes = 2 * digestSize + 4 * sizeof(quint64) + 1 + sizeof(quint32) + 1;
    if (!count || count > 1024 || count > buffer.bytesAvailable() / minEntryBytes) return Result::Corrupt;
    for (quint32 i = 0; i < count; ++i) {
        Entry entry;
        entry.tx.txid = QString::fromLatin1(readBytes(in, digestSize).toHex());
        quint8 status = 0;
        quint32 length = 0;
        in >> entry.tx.source >> entry.tx.principal >> entry.tx.change >> entry.tx.fee >> status;
        if (status > quint8(Status::Detached)) return Result::Corrupt;
        entry.status = Status(status);
        const auto block = readBytes(in, digestSize);
        if (block != zeroHash) entry.lastConfirmedBlock = QString::fromLatin1(block.toHex());
        if (entry.lastConfirmedBlock.isEmpty() && (entry.status == Status::Confirmed || entry.status == Status::Detached))
            return Result::Corrupt;
        if (!entry.lastConfirmedBlock.isEmpty() && (entry.status == Status::Prepared || entry.status == Status::Missing))
            return Result::Corrupt;
        in >> length;
        entry.tx.blob = readBytes(in, length);
        if (in.status() != QDataStream::Ok) return Result::Corrupt;
        parsed.entries.append(std::move(entry));
    }
    if (version2) {
        quint32 consentCount = 0;
        in >> consentCount;
        if (!consentCount || consentCount >= count ||
            consentCount > buffer.bytesAvailable() / (sizeof(quint32) + 2 * sizeof(quint64))) return Result::Corrupt;
        for (quint32 i = 0; i < consentCount; ++i) {
            NewConsent consent;
            quint32 first = 0;
            in >> first >> consent.budget.maxSource >> consent.budget.maxFee;
            consent.firstEntry = first;
            parsed.consents.append(consent);
        }
    }
    if (in.status() != QDataStream::Ok || !buffer.atEnd() || !validSnapshot(parsed)) return Result::Corrupt;
    out = std::move(parsed);
    return Result::Ok;
}

#ifndef Q_OS_WIN
bool syncFd(int fd)
{
    int rc;
    do { rc = ::fsync(fd); } while (rc < 0 && errno == EINTR);
    return rc == 0;
}

bool syncDirectory(const QString &folder)
{
    const auto path = QFile::encodeName(folder);
    const int fd = ::open(path.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0) return false;
    const bool ok = syncFd(fd);
    ::close(fd);
    return ok;
}
#endif

Result writeJournal(const QString &directory, const Scope &scope, const Snapshot &state)
{
    const auto bytes = encode(scope, state);
    if (bytes.isEmpty()) return Result::Invalid;
    const auto path = QDir(directory).filePath(journalName);
#ifdef Q_OS_WIN
    // The staging file inherits the existing private wallet directory's Windows ACL.
    // Close the native handle before publishing the record with a same-volume write-through rename.
    const QString temporary = QDir::toNativeSeparators(QDir(directory).filePath(
        ".pq-migration-" + QUuid::createUuid().toString(QUuid::WithoutBraces)));
    const QString destination = QDir::toNativeSeparators(path);
    const auto tempName = reinterpret_cast<LPCWSTR>(temporary.utf16());
    const auto finalName = reinterpret_cast<LPCWSTR>(destination.utf16());
    HANDLE handle = CreateFileW(tempName, GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return Result::IoError;
    DWORD written = 0;
    const DWORD size = DWORD(bytes.size());
    const bool flushed = WriteFile(handle, bytes.constData(), size, &written, nullptr) &&
                         written == size && FlushFileBuffers(handle);
    const bool closed = CloseHandle(handle);
    if (!flushed || !closed || !MoveFileExW(tempName, finalName, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tempName);
        return Result::IoError;
    }
#else
    QSaveFile stage(path);
    stage.setDirectWriteFallback(false);
    if (!stage.open(QIODevice::WriteOnly) ||
        !stage.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner) ||
        stage.write(bytes) != bytes.size() || !stage.flush()) return Result::IoError;
    if (!syncFd(stage.handle()) || !stage.commit() || !syncDirectory(directory)) return Result::IoError;
#endif
    return Result::Ok;
}

Result readJournal(const QString &directory, const Scope &scope, Snapshot &out)
{
    const QString path = QDir(directory).filePath(journalName);
    const QFileInfo info(path);
    if (info.isSymLink()) return Result::Corrupt;
    if (!info.exists()) return Result::Empty;
    if (!info.isFile() || info.size() <= 0 || info.size() > maxSize) return Result::Corrupt;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return Result::IoError;
    const QByteArray bytes = file.read(maxSize + 1);
    if (file.error() != QFileDevice::NoError) return Result::IoError;
#ifndef Q_OS_WIN
    // A previous rename may have completed before a directory flush failed or the process exited.
    if (!syncDirectory(directory)) return Result::IoError;
#endif
    return decode(bytes, scope, out);
}

template<class Operation>
Result withLock(const QString &directory, const Scope &scope, Operation op)
{
    if (!validScope(scope) || directory.isEmpty()) return Result::Invalid;
    const QFileInfo dir(directory);
    if (!dir.isAbsolute() || dir.isSymLink() || !dir.isDir() || !dir.isReadable()) return Result::IoError;
    QLockFile lock(QDir(directory).filePath("pq-migration-v1.lock"));
    lock.setStaleLockTime(0);
    if (!lock.tryLock(0)) return lock.error() == QLockFile::LockFailedError ? Result::Busy : Result::IoError;
    return op();
}
}

Journal::Journal(QString walletDirectory, Scope scope)
    : directory(std::move(walletDirectory)), identity(std::move(scope)) {}

Result Journal::read(Snapshot &out) const
{
    out = {};
    return withLock(directory, identity, [&] { return readJournal(directory, identity, out); });
}

Result Journal::approve(const Budget &budget, const SignedTx &first) const
{
    Snapshot proposed;
    proposed.budget = budget;
    proposed.entries.append(Entry{first, Status::Prepared, {}});
    if (!validSnapshot(proposed)) return Result::Invalid;
    return withLock(directory, identity, [&] {
        Snapshot existing;
        const Result status = readJournal(directory, identity, existing);
        if (status == Result::Empty) return writeJournal(directory, identity, proposed);
        if (status != Result::Ok) return status;
        if (existing.budget.maxSource != budget.maxSource || existing.budget.maxFee != budget.maxFee ||
            !sameTx(first, existing.entries.first().tx)) return Result::Conflict;
        return permission(existing.control);
    });
}

Result Journal::append(const SignedTx &next, const QStringList &confirmedBlocks) const
{
    return withLock(directory, identity, [&] {
        Snapshot state;
        const auto result = readJournal(directory, identity, state);
        if (result != Result::Ok) return result;
        const auto allowed = permission(state.control);
        if (allowed != Result::Ok) return allowed;
        for (qsizetype i = 0; i < state.entries.size(); ++i) {
            if (state.entries[i].tx.txid == next.txid)
                return sameTx(state.entries[i].tx, next) && canonicalPrefix(state.entries, i, confirmedBlocks)
                    ? Result::Ok : Result::Conflict;
        }
        // A v2 consent authorizes one specific newly reviewed transaction only.
        if (!state.consents.isEmpty()) return Result::Conflict;
        if (!canonicalPrefix(state.entries, state.entries.size(), confirmedBlocks)) return Result::Conflict;
        state.entries.append(Entry{next, Status::Prepared, {}});
        if (!validSnapshot(state)) return Result::Invalid;
        return writeJournal(directory, identity, state);
    });
}

Result Journal::approveNextBatch(const Budget &budget, const SignedTx &next,
                                const QStringList &confirmedBlocks, Control expectedControl) const
{
    if (!budget.maxFee || budget.maxSource <= budget.maxFee) return Result::Invalid;
    return withLock(directory, identity, [&] {
        Snapshot state;
        const auto result = readJournal(directory, identity, state);
        if (result != Result::Ok) return result;
        if (state.control != expectedControl ||
            !canonicalPrefix(state.entries, state.entries.size(), confirmedBlocks)) return Result::Conflict;
        for (const auto &entry : state.entries)
            if (entry.tx.txid == next.txid) return Result::Conflict;
        state.consents.append(NewConsent{state.entries.size(), budget});
        state.entries.append(Entry{next, Status::Prepared, {}});
        state.control = Control::Active;
        if (!validSnapshot(state)) return Result::Invalid;
        return writeJournal(directory, identity, state);
    });
}

namespace {
Result setControl(const QString &directory, const Scope &scope, Control next)
{
    return withLock(directory, scope, [&] {
        Snapshot state;
        const auto result = readJournal(directory, scope, state);
        if (result != Result::Ok) return result;
        if (state.control == next) return Result::Ok;
        if (state.control == Control::Stopped) return Result::Stopped;
        state.control = next;
        return writeJournal(directory, scope, state);
    });
}
}

Result Journal::pause() const { return setControl(directory, identity, Control::Paused); }
Result Journal::resume() const { return setControl(directory, identity, Control::Active); }
Result Journal::stop() const { return setControl(directory, identity, Control::Stopped); }

Result Journal::dispatchIfMissing(const QString &txid, Observation current, const QStringList &confirmedBlocks,
                                  const std::function<bool(const SignedTx &)> &queue) const
{
    if (current == Observation::Unknown) return Result::Unknown;
    if (current != Observation::Missing) return Result::Conflict;
    if (!validId(txid) || !queue) return Result::Invalid;
    return withLock(directory, identity, [&] {
        Snapshot state;
        const auto result = readJournal(directory, identity, state);
        if (result != Result::Ok) return result;
        const auto allowed = permission(state.control);
        if (allowed != Result::Ok) return allowed;
        for (qsizetype i = 0; i < state.entries.size(); ++i) {
            const auto &entry = state.entries[i];
            if (entry.tx.txid != txid) continue;
            // A replacement consent never revives older signed wire, even if an
            // old confirmation later detaches from the canonical chain.
            if (!state.consents.isEmpty() && i < state.consents.last().firstEntry) return Result::Stopped;
            if (!canonicalPrefix(state.entries, i, confirmedBlocks) ||
                entry.status == Status::Confirmed || entry.status == Status::InPool) return Result::Conflict;
            return queue(entry.tx) ? Result::Ok : Result::Unknown;
        }
        return Result::Mismatch;
    });
}

Result Journal::observe(const QString &txid, Observation found, const QString &blockHash) const
{
    if (!validId(txid) || (found == Observation::Confirmed ? !validId(blockHash) : !blockHash.isEmpty()))
        return Result::Invalid;
    if (found == Observation::Unknown) return Result::Unknown;
    return withLock(directory, identity, [&] {
        Snapshot state;
        const auto result = readJournal(directory, identity, state);
        if (result != Result::Ok) return result;
        for (auto &entry : state.entries) {
            if (entry.tx.txid != txid) continue;
            Status updated;
            switch (found) {
            case Observation::Confirmed: updated = Status::Confirmed; break;
            case Observation::InPool: updated = Status::InPool; break;
            case Observation::Missing: updated = entry.lastConfirmedBlock.isEmpty() ? Status::Missing : Status::Detached; break;
            default: return Result::Invalid;
            }
            if (updated == entry.status && (found != Observation::Confirmed || blockHash == entry.lastConfirmedBlock))
                return Result::Ok;
            entry.status = updated;
            if (found == Observation::Confirmed) entry.lastConfirmedBlock = blockHash;
            return writeJournal(directory, identity, state);
        }
        return Result::Mismatch;
    });
}

}
