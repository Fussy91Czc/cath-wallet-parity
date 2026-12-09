#include "chainsnapshot.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>
#include <QLockFile>
#include <QSaveFile>
#include <QSet>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QtEndian>
#include <array>
#include <cstring>
#include <lmdb.h>

namespace cath_chain_snapshot {
namespace {
constexpr quint64 MinBytes = 8192;
constexpr quint64 Reserve = 64ULL * 1024 * 1024;
constexpr quint64 MaxBlock = 100000000;
constexpr qsizetype HeaderSize = 136;
constexpr qsizetype Chunk = 1024 * 1024;
constexpr char Magic[] = "CATHSNP1";
constexpr quint32 Schema = 5;
constexpr char Network[] = "CATHMAIN";
constexpr int HashOffset = 48; // mdb_block_info_4::bi_hash (native CATH DB schema 5)
constexpr int BlockInfoSize = 96;
constexpr int HashBytes = 32;

bool fail(QString &error, const char *details) {
    error = QString::fromLatin1(details);
    return false;
}
bool writeAll(QIODevice &f, QByteArrayView data) {
    while (!data.empty()) {
        const auto n = f.write(data.data(), data.size());
        if (n <= 0 || n > data.size()) return false;
        data = data.sliced(n);
    }
    return true;
}
bool readExact(QIODevice &f, char *out, qint64 count) {
    while (count > 0) {
        const auto n = f.read(out, count);
        if (n <= 0 || n > count) return false;
        out += n;
        count -= n;
    }
    return true;
}
constexpr bool canReserve(qint64 available, quint64 needed) {
    return available >= qint64(Reserve) && quint64(available)-Reserve >= needed;
}
static_assert(!canReserve(-1,0) && !canReserve(qint64(Reserve)-1,0));
static_assert(canReserve(qint64(Reserve),0) && !canReserve(qint64(Reserve),1));
static_assert(canReserve(qint64(Reserve)+1,1) && !canReserve(qint64(Reserve)+1,2));
bool enoughSpace(const QString &dir, quint64 needed) {
    const QStorageInfo disk(dir);
    return disk.isValid() && disk.isReady() && !disk.isReadOnly() &&
        canReserve(disk.bytesAvailable(), needed);
}
bool normalDir(const QString &name) {
    const QFileInfo dir(name);
    return dir.isDir() && !dir.isSymLink();
}
bool boundedFile(const QString &name) {
    const QFileInfo f(name);
    return f.isFile() && !f.isSymLink() && f.size() >= qint64(MinBytes) &&
           quint64(f.size()) <= MaxPayload;
}
QByteArray header(const Manifest &m) {
    QByteArray h(HeaderSize, '\0');
    std::memcpy(h.data(), Magic, 8);
    qToLittleEndian(quint32(1), h.data()+8);
    qToLittleEndian(Schema, h.data()+12);
    std::memcpy(h.data()+16, Network, 8);
    qToLittleEndian(m.bytes, h.data()+24);
    std::memcpy(h.data()+32, m.genesis.constData(), HashBytes);
    qToLittleEndian(m.height, h.data()+64);
    std::memcpy(h.data()+72, m.tip.constData(), HashBytes);
    // SHA-256 covers the 104 preceding header bytes and the complete payload.
    std::memcpy(h.data()+104, m.digest.constData(), HashBytes);
    return h;
}
bool parse(const QByteArray &h, const QByteArray &expected, Manifest &m) {
    if (expected.size() != HashBytes || h.size() != HeaderSize ||
        std::memcmp(h.constData(), Magic, 8) != 0 ||
        qFromLittleEndian<quint32>(h.constData()+8) != 1 ||
        qFromLittleEndian<quint32>(h.constData()+12) != Schema ||
        std::memcmp(h.constData()+16, Network, 8) != 0 ||
        h.mid(32, HashBytes) != expected) return false;
    m.bytes = qFromLittleEndian<quint64>(h.constData()+24);
    m.height = qFromLittleEndian<quint64>(h.constData()+64);
    m.genesis = expected;
    m.tip = h.mid(72, HashBytes);
    m.digest = h.mid(104, HashBytes);
    return m.bytes >= MinBytes && m.bytes <= MaxPayload && m.height <= MaxBlock &&
        m.tip != QByteArray(HashBytes,'\0') && m.digest != QByteArray(HashBytes,'\0');
}
QByteArray digestPrefix(const Manifest &m) {
    Manifest noHash = m;
    noHash.digest = QByteArray(HashBytes,'\0');
    return header(noHash).first(104);
}
bool payload(QIODevice &in, quint64 bytes, QIODevice *out, QCryptographicHash &hash) {
    QByteArray block(Chunk, Qt::Uninitialized);
    while (bytes) {
        const qint64 n = qint64(qMin(bytes, quint64(Chunk)));
        if (!readExact(in, block.data(), n)) return false;
        QByteArrayView view(block.constData(), n);
        hash.addData(view);
        if (out && !writeAll(*out, view)) return false;
        bytes -= quint64(n);
    }
    return true;
}
struct Lmdb {
    MDB_env *env = nullptr;
    MDB_txn *txn = nullptr;
    ~Lmdb() { if (txn) mdb_txn_abort(txn); if (env) mdb_env_close(env); }
    bool open(const QString &dir, unsigned flags) {
        if (mdb_env_create(&env) != 0 || mdb_env_set_maxdbs(env, 64) != 0 ||
            mdb_env_set_mapsize(env, std::size_t(MaxPayload + Reserve)) != 0) return false;
        return mdb_env_open(env, QFile::encodeName(dir).constData(), flags, 0600) == 0;
    }
    bool begin(bool readonly) { return mdb_txn_begin(env, nullptr, readonly ? MDB_RDONLY : 0, &txn) == 0; }
    bool commit() {
        auto *writing = txn;
        txn = nullptr;
        return mdb_txn_commit(writing) == 0;
    }
};
struct Cursor {
    MDB_cursor *p = nullptr;
    ~Cursor() { if (p) mdb_cursor_close(p); }
};
const QSet<QByteArray> tables{
    "blocks", "block_info", "block_heights", "txs", "txs_pruned",
    "txs_prunable", "txs_prunable_hash", "txs_prunable_tip", "tx_indices", "tx_outputs",
    "output_txs", "output_amounts", "spent_keys", "txpool_meta", "txpool_blob", "alt_blocks",
    "hf_starting_heights", "hf_versions", "properties",
    // These are native CATH indexed consensus counters/locks/undo; the inherited names predate CATH.
    "lkct_policy_locks_v1", "lkct_policy_states_v1", "lkct_policy_undo_v1"
};
const std::array<const char *, 3> transient{"txpool_meta", "txpool_blob", "alt_blocks"};
bool validProperty(QByteArrayView k, QByteArrayView v) {
    if (k.empty() || k.back() != '\0') return false;
    k.chop(1);
    if (k == "version") return v.size() == 4 && qFromLittleEndian<quint32>(v.data()) == Schema;
    if (k == "pruning_seed") return v.size() == 4;
    if (k == "max_block_size") return v.size() == 8;
    constexpr auto marker = QByteArrayView("cath-pq.spent.");
    if (!k.startsWith(marker) || k.size() < marker.size()+66 || k.size() > marker.size()+75 || v.size()!=32)
        return false;
    k = k.sliced(marker.size());
    if (k[64] != '.') return false;
    for (qsizetype i=0;i<k.size();++i) {
        const char c = k[i];
        if (i==64) continue;
        if (!(c>='0'&&c<='9') && !(i<64 && c>='a'&&c<='f')) return false;
    }
    return true;
}
bool schema(Lmdb &db, const QByteArray &expected, bool sanitized, Manifest &m) {
    MDB_dbi mainDb{};
    if (mdb_dbi_open(db.txn, nullptr, 0, &mainDb) != 0) return false;
    {
        Cursor cur;
        if (mdb_cursor_open(db.txn, mainDb, &cur.p) != 0) return false;
        MDB_val key{}, val{};
        int r = mdb_cursor_get(cur.p, &key, &val, MDB_FIRST);
        while (r == 0) {
            if (key.mv_size > 32 || !tables.contains(QByteArray(static_cast<const char *>(key.mv_data),key.mv_size)))
                return false;
            r = mdb_cursor_get(cur.p, &key, &val, MDB_NEXT);
        }
        if (r != MDB_NOTFOUND) return false;
    }
    {
        MDB_dbi props{};
        Cursor cur;
        if (mdb_dbi_open(db.txn, "properties", 0, &props) != 0 ||
            mdb_cursor_open(db.txn, props, &cur.p) != 0) return false;
        MDB_val key{}, val{};
        bool haveVersion = false;
        int r = mdb_cursor_get(cur.p, &key, &val, MDB_FIRST);
        while (r == 0) {
            QByteArrayView k(static_cast<const char *>(key.mv_data), key.mv_size);
            QByteArrayView v(static_cast<const char *>(val.mv_data), val.mv_size);
            if (!validProperty(k, v)) return false;
            if (k.size() == 8 && k.first(7) == "version") haveVersion = true;
            r = mdb_cursor_get(cur.p, &key, &val, MDB_NEXT);
        }
        if (r != MDB_NOTFOUND || !haveVersion) return false;
    }
    for (const char *name : transient) {
        MDB_dbi table{};
        MDB_stat st{};
        if (mdb_dbi_open(db.txn, name, 0, &table) != 0 || mdb_stat(db.txn, table, &st) != 0 ||
            (sanitized && st.ms_entries != 0)) return false;
    }
    MDB_dbi blocks{}, info{};
    MDB_stat blocksStat{}, infoStat{};
    if (expected.size()!=HashBytes || mdb_dbi_open(db.txn, "blocks", 0, &blocks) != 0 ||
        mdb_dbi_open(db.txn, "block_info", 0, &info) != 0 ||
        mdb_stat(db.txn, blocks, &blocksStat) != 0 ||
        mdb_stat(db.txn, info, &infoStat) != 0 || !blocksStat.ms_entries ||
        blocksStat.ms_entries != infoStat.ms_entries || blocksStat.ms_entries > MaxBlock+1) return false;
    Cursor cur, content;
    MDB_val k{}, v{}, blockKey{}, blockValue{};
    if (mdb_cursor_open(db.txn, info, &cur.p) != 0 ||
        mdb_cursor_open(db.txn, blocks, &content.p) != 0 ||
        mdb_cursor_get(cur.p, &k, &v, MDB_FIRST) != 0 ||
        mdb_cursor_get(content.p, &blockKey, &blockValue, MDB_FIRST) != 0 || blockKey.mv_size != 8 ||
        qFromLittleEndian<quint64>(blockKey.mv_data) != 0 || !blockValue.mv_size ||
        v.mv_size != BlockInfoSize ||
        qFromLittleEndian<quint64>(v.mv_data) != 0 ||
        std::memcmp(static_cast<const char *>(v.mv_data)+HashOffset, expected.constData(),HashBytes)!=0)
        return false;
    if (mdb_cursor_get(cur.p, &k, &v, MDB_LAST) != 0 ||
        mdb_cursor_get(content.p, &blockKey, &blockValue, MDB_LAST) != 0 || blockKey.mv_size != 8 ||
        qFromLittleEndian<quint64>(blockKey.mv_data) != blocksStat.ms_entries-1 || !blockValue.mv_size ||
        v.mv_size != BlockInfoSize ||
        qFromLittleEndian<quint64>(v.mv_data) != blocksStat.ms_entries-1) return false;
    m.genesis = expected;
    m.height = blocksStat.ms_entries-1;
    m.tip = QByteArray(static_cast<const char *>(v.mv_data)+HashOffset, HashBytes);
    return m.tip != QByteArray(HashBytes,'\0');
}
bool clearTransient(Lmdb &db) {
    for (const char *name : transient) {
        MDB_dbi table{};
        if (mdb_dbi_open(db.txn, name, 0, &table) != 0 || mdb_drop(db.txn, table, 0) != 0)
            return false;
    }
    return db.commit();
}
}
bool writeSnapshot(const QString &ownedLmdb, const QString &privateScratch,
                   const QByteArray &expectedGenesis, QIODevice &output,
                   Manifest &out, QString &error) {
    out={}; error.clear();
    const auto source = QDir(ownedLmdb).filePath("data.mdb");
    const auto sourceLock = QFileInfo(QDir(ownedLmdb).filePath("lock.mdb"));
    if (!normalDir(ownedLmdb) || !normalDir(privateScratch) ||
        !boundedFile(source) || sourceLock.isSymLink() || !sourceLock.isFile() || !output.isWritable())
        return fail(error,"Node data or output is not available.");
    if (!enoughSpace(privateScratch,quint64(QFileInfo(source).size())*3))
        return fail(error,"Not enough private storage for a verified copy.");
    QTemporaryDir raw(QDir(privateScratch).filePath("snapshot-copy-XXXXXX"));
    QTemporaryDir clean(QDir(privateScratch).filePath("snapshot-clean-XXXXXX"));
    if (!raw.isValid() || !clean.isValid()) return fail(error,"Private storage could not be reserved.");
    {
        Lmdb live;
        if (!live.open(ownedLmdb,MDB_RDONLY) ||
            mdb_env_copy2(live.env,QFile::encodeName(raw.path()).constData(),MDB_CP_COMPACT)!=0)
            return fail(error,"Consistent LMDB copy failed.");
    }
    const auto rawFile = QDir(raw.path()).filePath("data.mdb");
    if (!boundedFile(rawFile)) return fail(error,"Snapshot exceeds the allowed size.");
    {
        Lmdb copy;
        Manifest unused;
        if (!copy.open(raw.path(),0) || !copy.begin(false) || !schema(copy,expectedGenesis,false,unused) ||
            !clearTransient(copy) ||
            mdb_env_copy2(copy.env,QFile::encodeName(clean.path()).constData(),MDB_CP_COMPACT)!=0)
            return fail(error,"Chain schema, genesis or private-table cleanup failed.");
    }
    const auto sanitized = QDir(clean.path()).filePath("data.mdb");
    if (!boundedFile(sanitized)) return fail(error,"Sanitized chain file is invalid.");
    Manifest local;
    {
        Lmdb verify;
        if (!verify.open(clean.path(),MDB_RDONLY) || !verify.begin(true) ||
            !schema(verify,expectedGenesis,true,local))
            return fail(error,"Sanitized chain verification failed.");
    }
    QFile file(sanitized);
    if (!file.open(QIODevice::ReadOnly)) return fail(error,"Sanitized chain is unreadable.");
    local.bytes=quint64(file.size());
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(digestPrefix(local));
    if (!payload(file,local.bytes,nullptr,hash) || !file.seek(0))
        return fail(error,"Could not calculate the chain checksum.");
    local.digest=hash.result();
    QCryptographicHash second(QCryptographicHash::Sha256);
    second.addData(digestPrefix(local));
    if (!writeAll(output, header(local)) ||
        !payload(file,local.bytes,&output,second) || second.result()!=local.digest)
        return fail(error,"The output was incomplete or changed.");
    out=local;
    return true;
}
bool checkTransport(QIODevice &input, const QByteArray &expectedGenesis,
                    Manifest &out, QString &error) {
    out={}; error.clear();
    QByteArray prefix(HeaderSize,Qt::Uninitialized);
    Manifest local;
    if (!input.isReadable() || !readExact(input,prefix.data(),prefix.size()) ||
        !parse(prefix,expectedGenesis,local))
        return fail(error,"Unsupported, wrong-network or over-size CATH package.");
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(prefix.first(104));
    char trailing{};
    if (!payload(input,local.bytes,nullptr,hash) || input.read(&trailing,1)!=0 || hash.result()!=local.digest)
        return fail(error,"Checksum or exact package length failed.");
    out=local;
    return true;
}
bool stageSnapshot(QIODevice &input, const QString &privateQuarantine,
                   const QByteArray &expectedGenesis, Manifest &out, QString &error) {
    out={}; error.clear();
    if (!normalDir(privateQuarantine) || !input.isReadable())
        return fail(error,"Private quarantine or source is not available.");
    const auto path = QDir(privateQuarantine).filePath("chain-package.staged");
    const auto lockPath = path+QStringLiteral(".lock");
    if (QFileInfo(lockPath).isSymLink()) return fail(error,"Quarantine lock is invalid.");
    QLockFile lock(lockPath);
    if (!lock.tryLock(0)) return fail(error,"Another operation is using quarantine.");
    if (QFileInfo(path).exists() || QFileInfo(path).isSymLink())
        return fail(error,"A staged import already exists and has not been replaced.");
    QByteArray prefix(HeaderSize,Qt::Uninitialized);
    Manifest local;
    if (!readExact(input,prefix.data(),prefix.size()) || !parse(prefix,expectedGenesis,local))
        return fail(error,"Unsupported, wrong-network or over-size CATH package.");
    if (!enoughSpace(privateQuarantine,local.bytes + HeaderSize))
        return fail(error,"Not enough internal storage for staging.");
    QSaveFile stage(path);
    stage.setDirectWriteFallback(false);
    if (!stage.open(QIODevice::WriteOnly) || !writeAll(stage,prefix))
        return fail(error,"Could not create an atomic staged copy.");
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(prefix.first(104));
    char trailing{};
    if (!payload(input,local.bytes,&stage,hash) || input.read(&trailing,1)!=0 || hash.result()!=local.digest ||
        !stage.commit())
        return fail(error,"Checksum, framing or staged write failed; live chain was not changed.");
    out=local;
    return true;
}
}
