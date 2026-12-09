#include "../chainsnapshot.h"
#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtEndian>
#include <QtTest>
#include <lmdb.h>
using namespace cath_chain_snapshot;

class ChainSnapshotTest : public QObject {
    Q_OBJECT
    const QByteArray genesis=QByteArray::fromHex("699935a24cc576ea28fce38dfe5bd2ad3dc3ca6454d75be6d0dacb7d55326ddb");
    const QByteArray secret="FIXTURE-UNCONFIRMED-PAYMENT-DO-NOT-EXPORT";
    void fixture(const QString &dir, bool unknown=false) {
        MDB_env *env=nullptr; MDB_txn *txn=nullptr;
        QCOMPARE(mdb_env_create(&env),0);
        QCOMPARE(mdb_env_set_maxdbs(env,32),0);
        QCOMPARE(mdb_env_open(env,QFile::encodeName(dir).constData(),0,0600),0);
        QCOMPARE(mdb_txn_begin(env,nullptr,0,&txn),0);
        auto put = [&](const char *name, QByteArray k, QByteArray v) {
            MDB_dbi dbi{};
            QCOMPARE(mdb_dbi_open(txn,name,MDB_CREATE,&dbi),0);
            MDB_val key{std::size_t(k.size()),k.data()},value{std::size_t(v.size()),v.data()};
            QCOMPARE(mdb_put(txn,dbi,&key,&value,0),0);
        };
        QByteArray version(4,'\0'); qToLittleEndian(quint32(5),version.data());
        put("properties",QByteArray("version\0",8),version);
        QByteArray info(96,'\0'); info.replace(48,32,genesis);
        put("block_info",QByteArray(8,'\0'),info);
        put("blocks",QByteArray(8,'\0'),"public synthetic block");
        for (const char *tbl : {"txpool_meta","txpool_blob","alt_blocks"})
            put(tbl,"fixture",secret + QByteArray(8192,'Z')); // exercise scrubbed overflow pages too
        if (unknown) put("private_unknown","should-never-copy",secret);
        QCOMPARE(mdb_txn_commit(txn),0);
        mdb_env_close(env);
    }
    QByteArray makePackage(const QString &root) {
        QBuffer exportBuffer; if (!exportBuffer.open(QIODevice::WriteOnly)) return {};
        Manifest m; QString e;
        if (!writeSnapshot(root,root,genesis,exportBuffer,m,e)) {
            qWarning()<<e; return {};
        }
        if (m.genesis != genesis || m.tip != genesis || m.height != 0 || !m.bytes) return {};
        return exportBuffer.data();
    }
    bool stage(QByteArray data, const QString &dir, QByteArray id) {
        QBuffer input(&data);
        if (!input.open(QIODevice::ReadOnly)) return false;
        Manifest m; QString e;
        return stageSnapshot(input,dir,id,m,e);
    }
private slots:
    void roundtrip() {
        QTemporaryDir db, Q; QVERIFY(db.isValid() && Q.isValid()); fixture(db.path());
        QFile adjacent(QDir(db.path()).filePath("wallet-keys-must-not-leak"));
        QVERIFY(adjacent.open(QIODevice::WriteOnly)); QVERIFY(adjacent.write("ADJACENT-KEY-FIXTURE")>0); adjacent.close();
        const auto pack=makePackage(db.path()); QVERIFY(!pack.isEmpty()); QVERIFY(!pack.contains(secret));
        QVERIFY(!pack.contains("ADJACENT-KEY-FIXTURE"));
        QFile original(QDir(db.path()).filePath("data.mdb")); QVERIFY(original.open(QIODevice::ReadOnly)); QVERIFY(original.readAll().contains(secret));
        QVERIFY(stage(pack,Q.path(),genesis));
        QFile staged(QDir(Q.path()).filePath("chain-package.staged"));
        QVERIFY(staged.open(QIODevice::ReadOnly)); QCOMPARE(staged.readAll(),pack);
        QVERIFY(!stage(pack,Q.path(),genesis)); // explicitly no replacement
        QTemporaryDir inspect; QVERIFY(inspect.isValid());
        QFile chain(QDir(inspect.path()).filePath("data.mdb")); QVERIFY(chain.open(QIODevice::WriteOnly));
        QCOMPARE(chain.write(pack.constData()+136, pack.size()-136),pack.size()-136); chain.close();
        MDB_env* env=nullptr; MDB_txn* txn=nullptr;
        QCOMPARE(mdb_env_create(&env),0); QCOMPARE(mdb_env_set_maxdbs(env,32),0);
        QCOMPARE(mdb_env_open(env,QFile::encodeName(inspect.path()).constData(),MDB_RDONLY,0600),0);
        QCOMPARE(mdb_txn_begin(env,nullptr,MDB_RDONLY,&txn),0);
        for (const char *tbl : {"txpool_meta","txpool_blob","alt_blocks"}) {
            MDB_dbi i{}; MDB_stat st{};
            QCOMPARE(mdb_dbi_open(txn,tbl,0,&i),0); QCOMPARE(mdb_stat(txn,i,&st),0); QCOMPARE(st.ms_entries,std::size_t(0));
        }
        mdb_txn_abort(txn); mdb_env_close(env);
    }
    void malformed() {
        QTemporaryDir db, Q; QVERIFY(db.isValid() && Q.isValid()); fixture(db.path());
        const auto pack=makePackage(db.path()); QVERIFY(!pack.isEmpty());
        QVERIFY(!stage(pack,Q.path(),QByteArray(32,'z')));
        QVERIFY(!stage(pack.chopped(1),Q.path(),genesis));
        QVERIFY(!stage(pack+"trailing",Q.path(),genesis));
        auto bad=pack; bad[0]='x'; QVERIFY(!stage(bad,Q.path(),genesis));
        bad=pack; bad[8]=2; QVERIFY(!stage(bad,Q.path(),genesis));
        bad=pack; bad[16]='X'; QVERIFY(!stage(bad,Q.path(),genesis));
        bad=pack; bad[72]^=1; QVERIFY(!stage(bad,Q.path(),genesis)); // tip is covered
        bad=pack; bad[200]^=1; QVERIFY(!stage(bad,Q.path(),genesis));
        bad=pack; qToLittleEndian(MaxPayload+1,bad.data()+24); QVERIFY(!stage(bad,Q.path(),genesis));
        bad=pack; bad.replace(104,32,QByteArray("../wallet.dat").leftJustified(32,'!')); QVERIFY(!stage(bad,Q.path(),genesis));
        QVERIFY(!QFileInfo::exists(QDir(Q.path()).filePath("chain-package.staged")));
    }
    void nativeOfflineQaFixture() {
        const auto source=qEnvironmentVariable("CATH_SNAPSHOT_QA_FIXTURE");
        if (source.isEmpty()) QSKIP("Set an isolated native QA fixture path (no real node data).");
        QTemporaryDir fixtureCopy, scratch, quarantine; QVERIFY(fixtureCopy.isValid() && scratch.isValid() && quarantine.isValid());
        const auto inputPath=QDir(source).filePath("data.mdb");
        const auto localPath=QDir(fixtureCopy.path()).filePath("data.mdb");
        QVERIFY(QFile::copy(inputPath,localPath));
        // Recreate only a private LMDB coordination file, never use source lock/session.
        MDB_env *env=nullptr; QCOMPARE(mdb_env_create(&env),0);
        QCOMPARE(mdb_env_set_maxdbs(env,64),0);
        QCOMPARE(mdb_env_open(env,QFile::encodeName(fixtureCopy.path()).constData(),MDB_RDONLY,0600),0);
        mdb_env_close(env);
        QFile original(localPath); QVERIFY(original.open(QIODevice::ReadOnly));
        const auto originalBytes=original.readAll(); original.close();
        QBuffer output; QVERIFY(output.open(QIODevice::WriteOnly));
        Manifest m; QString e;
        QVERIFY2(writeSnapshot(fixtureCopy.path(),scratch.path(),genesis,output,m,e),qPrintable(e));
        QByteArray packed=output.data();
        QVERIFY(stage(packed,quarantine.path(),genesis));
        QBuffer transport(&packed); QVERIFY(transport.open(QIODevice::ReadOnly));
        Manifest check; QVERIFY2(checkTransport(transport,genesis,check,e),qPrintable(e));
        QCOMPARE(check.digest,m.digest);
        QCOMPARE(check.height,m.height);
        QVERIFY(original.open(QIODevice::ReadOnly)); QCOMPARE(original.readAll(), originalBytes);
        const auto candidate=qEnvironmentVariable("CATH_SNAPSHOT_QA_SANITIZED_OUT");
        if (!candidate.isEmpty()) {
            const QFileInfo dir(candidate);
            QVERIFY(dir.isDir() && !dir.isSymLink() && QDir(candidate).entryList(QDir::AllEntries|QDir::NoDotAndDotDot).empty());
            QFile file(QDir(candidate).filePath("data.mdb"));
            QVERIFY(file.open(QIODevice::NewOnly|QIODevice::WriteOnly));
            QCOMPARE(file.write(packed.constData()+136,packed.size()-136),packed.size()-136);
            QVERIFY(file.flush());
        }
        qInfo()<<"native offline QA chain snapshot: height / bytes"<<m.height<<m.bytes;
    }
    void refusePathAliases() {
        QTemporaryDir db, Q, elsewhere;
        QVERIFY(db.isValid() && Q.isValid() && elsewhere.isValid()); fixture(db.path());
        const auto pack=makePackage(db.path()); QVERIFY(!pack.isEmpty());
        const auto artifact=QDir(elsewhere.path()).filePath("untouched");
        QFile empty(artifact); QVERIFY(empty.open(QIODevice::WriteOnly)); empty.close();
        const auto target=QDir(Q.path()).filePath("chain-package.staged");
        QVERIFY(QFile::link(artifact,target));
        QVERIFY(!stage(pack,Q.path(),genesis));
        QCOMPARE(QFileInfo(artifact).size(),0);
        const auto source=QDir(db.path()).filePath("data.mdb");
        const auto real=QDir(db.path()).filePath("real-copied-fixture.mdb");
        QVERIFY(QFile::rename(source,real)); QVERIFY(QFile::link(real,source));
        QVERIFY(makePackage(db.path()).isEmpty());
    }
    void sourceWhitelisting() {
        QTemporaryDir db; QVERIFY(db.isValid()); fixture(db.path(),true);
        QVERIFY(makePackage(db.path()).isEmpty());
    }
};
QTEST_GUILESS_MAIN(ChainSnapshotTest)
#include "test_chainsnapshot.moc"
