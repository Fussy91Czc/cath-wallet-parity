#include "pqmigration.h"
#include "stubs.h"
#include "cathnetwork.h"
#include <QJsonArray>
#include <QTemporaryDir>
#include <QFile>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QtTest>
namespace j=cath_pq_journal;
const QString GEN=cath_mainnet::genesis, OLD(64,'a'), NEW(64,'c'), BLOCK(64,'d'), TIP(64,'e');
const QByteArray OLD_WIRE=QByteArray::fromHex("050000000000000a"), NEW_WIRE=QByteArray::fromHex("050000000000000c");
const j::SignedTx old{OLD,OLD_WIRE,100000000,90000000,0,10000000};
struct Fixture {
    QTemporaryDir tmp;
    Mock rpc;
    NativeWallet wallet;
    PqSetup setup;
    Preferences prefs;
    enum Seen {Missing, Pool, Confirmed} seen=Missing;
    bool changedTip=false, invalidAmount=false, invalidHistoricalConsent=false, missingHistoricalConsent=false;
    QString originalConsent() const {
        return QStringList{QString::fromLatin1(cath_mainnet::pq_consent_domain),GEN,wallet.m_address,setup.owner(),
            "public","account=0","100000000","10000000",OLD}.join(u'\n');
    }
    Fixture() {
        wallet.dir=QDir(tmp.path());wallet.bridge.mock=&rpc;
        rpc.answer=[this](QString m,QJsonObject p)->QJsonObject {
            if(m=="get_cath_pq_policy")return {{"status","OK"},{"untrusted",false},{"schema_version",2},{"genesis",GEN},
                {"amounts_public",true},{"pq_spend_active",true},{"migration_active",true},{"pq_change_active",true},
                {"migration_activation_height",qint64(4657)},{"pq_change_activation_height",qint64(4657)},{"next_block_height",qint64(20001)}};
            if(m=="get_block_header_by_height")return {{"status","OK"},{"block_header",QJsonObject{{"height",0},{"hash",GEN},{"orphan_status",false}}}};
            if(m=="get_last_block_header")return {{"status","OK"},{"block_header",QJsonObject{{"hash",changedTip?OLD:TIP}}}};
            if(m=="get_transactions") {
                const auto hash=p["txs_hashes"].toArray().first().toString();
                if(hash!=OLD || seen==Missing)return {{"status","OK"},{"txs",QJsonArray{}},{"missed_tx",QJsonArray{hash}}};
                return {{"status","OK"},{"txs",QJsonArray{QJsonObject{{"tx_hash",OLD},{"as_hex",QString::fromLatin1(OLD_WIRE.toHex())},
                    {"in_pool",seen==Pool},{"block_height",12345}}}},{"missed_tx",QJsonArray{}}};
            }
            if(m=="get_block")return {{"status","OK"},{"block_header",QJsonObject{{"height",12345},{"hash",BLOCK},{"orphan_status",false}}},{"tx_hashes",QJsonArray{OLD}}};
            if(m=="cath_prepare_pq_sweep" || m=="cath_inspect_pq_migration")return {{"genesis",GEN},{"owner",setup.owner()},{"tx_hash",NEW},
                {"principal_atoms",invalidAmount?"0":"90000000"},{"fee_atoms","10000000"},{"source_atoms","100000000"},{"change_atoms","0"},{"tx_blob",QString::fromLatin1(NEW_WIRE.toHex())}};
            if(m=="sign")return {{"signature","synthetic-not-an-actual-signature"}};
            if(m=="get_attribute") {
                const auto key=QStringLiteral("cath/pq/sweep-consent/v1/")+
                    QString::fromLatin1(QCryptographicHash::hash(originalConsent().toUtf8(),QCryptographicHash::Sha256).toHex());
                return {{"value",!missingHistoricalConsent && p["key"].toString()==key?
                    QString("synthetic-original-consent-signature"):QString()}};
            }
            if(m=="verify") {
                const bool historical=p["signature"].toString()=="synthetic-original-consent-signature";
                return {{"good",historical? !invalidHistoricalConsent && p["data"].toString()==originalConsent() &&
                    p["address"].toString()==wallet.m_address : p["signature"].toString()=="synthetic-not-an-actual-signature"},
                    {"version",2},{"signature_type","spend"}};
            }
            if(m=="send_raw_transaction")return {{"status","OK"}};
            if(m=="set_attribute"||m=="store")return {};
            qFatal("Unexpected synthetic method %s",qPrintable(m));
        };
    }
    j::Journal journal() const {return j::Journal(tmp.path(),{wallet.m_address,GEN,setup.owner()});}
    QByteArray bytes()const {
        QFile f(QDir(tmp.path()).filePath("pq-migration-v1.journal"));if(!f.open(QIODevice::ReadOnly))return {};return f.readAll();
    }
    bool noSpend() const {
        for(const auto &m:rpc.calls) if(!QStringList({"get_cath_pq_policy","get_block_header_by_height","get_last_block_header","get_transactions","get_block"}).contains(m))return false;
        return true;
    }
};
class Tests:public QObject {
Q_OBJECT
private slots:
void reviewedPlanSendsOnlyDisjointExactTransactions_data() {
    QTest::addColumn<bool>("prior");
    QTest::addColumn<QString>("mode");
    QTest::newRow("fresh")<<false<<QString("complete");
    QTest::newRow("reopened-existing-pq-wallet")<<true<<QString("complete");
    QTest::newRow("restart-between-confirmations")<<true<<QString("reopen");
    QTest::newRow("reopened-with-second-in-pool")<<true<<QString("reopen_second_pool");
    QTest::newRow("unrelated-payment-must-not-discard-signed-plan")<<true<<QString("other_payment_pause");
    QTest::newRow("stop-after-first")<<true<<QString("stop");
    QTest::newRow("lock-after-first")<<true<<QString("lock");
    QTest::newRow("spent-second-input")<<true<<QString("spent");
    QTest::newRow("cancel-during-approval")<<true<<QString("cancel");
    QTest::newRow("missing-second-confirmation")<<true<<QString("missing");
}
void reviewedPlanSendsOnlyDisjointExactTransactions() {
    QFETCH(bool,prior);QFETCH(QString,mode);
    Fixture f;
    if(prior){
        f.setup.proof=false;f.seen=Fixture::Confirmed;
        QCOMPARE(f.journal().approve({100000000,10000000},old),j::Result::Ok);
    }
    const auto original=f.bytes();
    const QString SECOND(64,'f'),I1(64,'1'),I2(64,'2');
    const QByteArray SECOND_WIRE=QByteArray::fromHex("050000000000000f");
    QSet<QString> sent,confirmed;bool secondSpent=false,missingFirst=false;
    const auto ordinary=f.rpc.answer;
    const auto batch=[&](QString id,QByteArray wire,QString image){
        return QJsonObject{{"genesis",GEN},{"owner",f.setup.owner()},{"tx_hash",id},{"tx_blob",QString::fromLatin1(wire.toHex())},
            {"principal_atoms","90000000"},{"fee_atoms","10000000"},{"source_atoms","100000000"},{"change_atoms","0"},{"input_key_images",QJsonArray{image}}};
    };
    f.rpc.answer=[&](QString method,QJsonObject p)->QJsonObject {
        if(method=="cath_prepare_pq_plan_step"){
            auto excluded=p["excluded_key_images"].toArray();
            if(excluded.isEmpty())return {{"plan_version",1},{"done",false},{"batch",batch(NEW,NEW_WIRE,I1)}};
            if(excluded==QJsonArray{I1})return {{"plan_version",1},{"done",false},{"batch",batch(SECOND,SECOND_WIRE,I2)}};
            return {{"plan_version",1},{"done",true},{"batch",QJsonObject{}}};
        }
        if(method=="cath_inspect_pq_migration")return p["tx_blob"].toString()==QString::fromLatin1(NEW_WIRE.toHex())?
            batch(NEW,NEW_WIRE,I1):batch(SECOND,SECOND_WIRE,I2);
        if(method=="is_key_image_spent"){
            QJsonArray states;for(auto i:p["key_images"].toArray())states.append(secondSpent&&i.toString()==I2?2:0);
            return {{"status","OK"},{"spent_status",states}};
        }
        if(method=="get_transactions"){
            const auto id=p["txs_hashes"].toArray().first().toString();
            if(id==OLD&&prior)return ordinary(method,p);
            if(!sent.contains(id)||(missingFirst&&id==NEW))return {{"status","OK"},{"txs",QJsonArray{}},{"missed_tx",QJsonArray{id}}};
            return {{"status","OK"},{"txs",QJsonArray{QJsonObject{{"tx_hash",id},{"in_pool",!confirmed.contains(id)},
                {"block_height",12345},{"as_hex",QString::fromLatin1((id==NEW?NEW_WIRE:SECOND_WIRE).toHex())}}}},{"missed_tx",QJsonArray{}}};
        }
        if(method=="get_block")return {{"status","OK"},{"block_header",QJsonObject{{"height",12345},{"hash",BLOCK},{"orphan_status",false}}},{"tx_hashes",QJsonArray{OLD,NEW,SECOND}}};
        if(method=="send_raw_transaction"){const auto id=p["tx_as_hex"].toString()==QString::fromLatin1(NEW_WIRE.toHex())?NEW:SECOND;
            if(sent.contains(id))qFatal("Repeated relay");sent.insert(id);return {{"status","OK"}};}
        return ordinary(method,p);
    };
    auto c=std::make_unique<PqMigration>(f.wallet,f.setup,f.prefs);
    if(prior){c->refreshStatus();f.rpc.drain();c->startNewBatch();f.rpc.drain();}
    c->previewPlan("2","0.20",true);
    for(int i=0;i<8;++i){f.rpc.drain();QCoreApplication::processEvents();}
    QVERIFY(c->view()["planReview"].toBool());QCOMPARE(c->view()["planCount"].toInt(),2);
    QCOMPARE(c->view()["planPrincipal"].toString(),QString("1.80000000"));
    QCOMPARE(c->view()["planFee"].toString(),QString("0.20000000"));
    QCOMPARE(f.bytes(),original);QVERIFY(sent.isEmpty());QVERIFY(!f.rpc.calls.contains("sign"));
    c->approve();
    if(mode=="cancel"){
        c->cancelPlan();f.rpc.drain();QVERIFY(sent.isEmpty());QCOMPARE(f.bytes(),original);return;
    }
    f.rpc.drain();QCOMPARE(sent.size(),1);QVERIFY(sent.contains(NEW));
    const auto storedPath=QDir(f.tmp.path()).filePath(QLatin1String(cath_pq_approved::fileName));
    QVERIFY(QFile::exists(storedPath));
    cath_pq_approved::Saved stored;
    QCOMPARE(cath_pq_approved::read(f.wallet.dir,{f.wallet.m_address,GEN,f.setup.owner()},stored),
             cath_pq_approved::Result::Ok);
    QCOMPARE(stored.plan.batches.size(),2);
    QCOMPARE(stored.baseIds.size(),prior?1:0);
    QVERIFY((QFileInfo(storedPath).permissions()&
         (QFile::ReadGroup|QFile::WriteGroup|QFile::ReadOther|QFile::WriteOther))==QFile::Permissions());
    if(mode=="reopen"){
        c.reset();
        c=std::make_unique<PqMigration>(f.wallet,f.setup,f.prefs);
        c->refreshStatus();f.rpc.drain();
        QVERIFY(c->view()["savedPlanAvailable"].toBool());
        QVERIFY(c->view()["canResumePlan"].toBool());
        const int signedBefore=f.rpc.calls.count("sign");
        c->resumeApprovedPlan();f.rpc.drain();
        QVERIFY(c->view()["planRunning"].toBool());
        QCOMPARE(sent.size(),1);
        QCOMPARE(f.rpc.calls.count("sign"),signedBefore);
    }
    c->refreshStatus();f.rpc.drain();QCOMPARE(sent.size(),1);
    QMetaObject::invokeMethod(c.get(),"advancePlan");f.rpc.drain();QCOMPARE(sent.size(),1);
    if(mode=="other_payment_pause"){
        f.wallet.pending.append("an-unrelated-native-payment");
        QMetaObject::invokeMethod(c.get(),"advancePlan");
        f.rpc.drain();
        QVERIFY2(QFile::exists(storedPath), "A transient unrelated native payment must not delete signed approval");
        QVERIFY(!c->view()["stopped"].toBool());
        QVERIFY(!c->view()["planActive"].toBool());
        QVERIFY(c->view()["savedPlanAvailable"].toBool());
        f.wallet.pending.clear();
        c->resumeApprovedPlan();f.rpc.drain();
        QVERIFY(c->view()["planRunning"].toBool());
        QCOMPARE(sent.size(),1);
        return;
    }
    if(mode=="stop")c->cancelPlan();
    if(mode=="lock"){f.setup.visible=false;emit f.setup.changed();}
    if(mode=="spent")secondSpent=true;
    if(mode=="missing")missingFirst=true;
    confirmed.insert(NEW);QMetaObject::invokeMethod(c.get(),"advancePlan");f.rpc.drain();
    if(mode!="complete"&&mode!="reopen"&&mode!="reopen_second_pool"){
        QCOMPARE(sent.size(),1);QVERIFY(!c->view()["planActive"].toBool());
        if(mode=="lock"){f.setup.visible=true;emit f.setup.changed();}
        QMetaObject::invokeMethod(c.get(),"advancePlan");f.rpc.drain();QCOMPARE(sent.size(),1);
        j::Snapshot disk;QCOMPARE(f.journal().read(disk),j::Result::Ok);
        QCOMPARE(disk.entries.size(),prior?2:1);return;
    }
    QCOMPARE(sent.size(),2);QVERIFY(sent.contains(SECOND));
    if(mode=="reopen_second_pool"){
        // Recreate the 11 December user scenario: first planned TX confirmed,
        // second exact TX is still in the pool and the wallet gets restarted.
        c.reset();
        c=std::make_unique<PqMigration>(f.wallet,f.setup,f.prefs);
        c->refreshStatus();f.rpc.drain();
        QVERIFY(c->view()["savedPlanAvailable"].toBool());
        c->resumeApprovedPlan();
        for(int i=0;i<5;++i){f.rpc.drain();QCoreApplication::processEvents();}
        QCOMPARE(c->view()["state"].toString(),QString("pool"));
        QCOMPARE(c->view()["planConfirmed"].toLongLong(),qint64(1));
        QCOMPARE(c->view()["planPending"].toLongLong(),qint64(2));
        QCOMPARE(sent.size(),2);
        // Rechecking a pool entry must never send another copy of the exact signed blob.
        QMetaObject::invokeMethod(c.get(),"advancePlan");f.rpc.drain();
        QCOMPARE(sent.size(),2);
        return;
    }
    confirmed.insert(SECOND);QMetaObject::invokeMethod(c.get(),"advancePlan");f.rpc.drain();
    QCOMPARE(c->view()["state"].toString(),QString("plan_done"));
    QVERIFY(!QFile::exists(storedPath));QVERIFY(!c->view()["planActive"].toBool());
    j::Snapshot disk;QCOMPARE(f.journal().read(disk),j::Result::Ok);QCOMPARE(disk.entries.size(),prior?3:2);
    QCOMPARE(disk.entries[prior?1:0].tx.txid,NEW);QCOMPARE(disk.entries[prior?2:1].tx.txid,SECOND);
}
void thirtyEightApprovedBatchesContinueThroughTwoRestarts() {
    Fixture f;f.seen=Fixture::Confirmed;
    QCOMPARE(f.journal().approve({100000000,10000000},old),j::Result::Ok);
    const auto ordinary=f.rpc.answer;
    constexpr int n=38;
    QStringList ids,images;
    QList<QByteArray> wires;
    for(int i=0;i<n;++i){
        ids.append(QString::number(0x100+i,16).rightJustified(64,u'0'));
        images.append(QString::number(0x500+i,16).rightJustified(64,u'0'));
        wires.append(QByteArray::fromHex("05000000000000")+QByteArray(1,char(i+1)));
    }
    const auto batch=[&](int i){
        return QJsonObject{{"genesis",GEN},{"owner",f.setup.owner()},{"tx_hash",ids[i]},
          {"tx_blob",QString::fromLatin1(wires[i].toHex())},{"principal_atoms","90000000"},
          {"fee_atoms","10000000"},{"source_atoms","100000000"},{"change_atoms","0"},
          {"input_key_images",QJsonArray{images[i]}}};
    };
    const auto index=[&](QString wire)->int{
        for(int i=0;i<n;++i)if(wire==QString::fromLatin1(wires[i].toHex()))return i;
        return -1;
    };
    QSet<QString> sent,confirmed;
    QStringList relayed;
    f.rpc.answer=[&](QString m,QJsonObject p)->QJsonObject{
        if(m=="cath_prepare_pq_plan_step"){
            const int i=p["excluded_key_images"].toArray().size();
            if(i==n)return {{"plan_version",1},{"done",true},{"batch",QJsonObject{}}};
            if(i<0||i>n)qFatal("Bad planned count");
            return {{"plan_version",1},{"done",false},{"batch",batch(i)}};
        }
        if(m=="cath_inspect_pq_migration"){
            const int i=index(p["tx_blob"].toString());
            if(i<0)qFatal("Unexpected wire");
            return batch(i);
        }
        if(m=="is_key_image_spent"){
            QJsonArray rows;
            for(const auto &img:p["key_images"].toArray()){
                if(!images.contains(img.toString()))qFatal("Unknown key image");
                rows.append(0);
            }
            return {{"status","OK"},{"spent_status",rows}};
        }
        if(m=="get_transactions"){
            const auto id=p["txs_hashes"].toArray().at(0).toString();
            if(id==OLD)return ordinary(m,p);
            const auto i=ids.indexOf(id);
            if(i<0)qFatal("Unknown transaction id");
            if(!sent.contains(id))return {{"status","OK"},{"txs",QJsonArray{}},{"missed_tx",QJsonArray{id}}};
            return {{"status","OK"},{"txs",QJsonArray{QJsonObject{
                {"tx_hash",id},{"as_hex",QString::fromLatin1(wires[i].toHex())},
                {"in_pool",!confirmed.contains(id)},{"block_height",12345}}}},{"missed_tx",QJsonArray{}}};
        }
        if(m=="get_block"){
            QJsonArray list{OLD};for(const auto &id:ids)list.append(id);
            return {{"status","OK"},{"block_header",QJsonObject{
                {"height",12345},{"hash",BLOCK},{"orphan_status",false}}},{"tx_hashes",list}};
        }
        if(m=="send_raw_transaction"){
            const auto i=index(p["tx_as_hex"].toString());
            if(i<0||i!=relayed.size()||sent.contains(ids[i]))qFatal("Duplicate or unexpected relay");
            sent.insert(ids[i]);relayed.append(ids[i]);return {{"status","OK"}};
        }
        return ordinary(m,p);
    };
    auto drain=[&]{
        // Each planner step posts a zero-delay Qt event for the next exact
        // independently signed transaction; drain both the RPC and event loop.
        for(int i=0;i<150;++i){
            f.rpc.drain();
            QCoreApplication::processEvents();
        }
        QVERIFY(f.rpc.queue.empty());
    };
    auto controller=std::make_unique<PqMigration>(f.wallet,f.setup,f.prefs);
    controller->refreshStatus();drain();controller->startNewBatch();drain();
    controller->previewPlan("38","3.8",true);drain();
    QCOMPARE(controller->view()["planCount"].toInt(),n);
    QCOMPARE(controller->view()["planPrincipal"].toString(),QString("34.20000000"));
    QCOMPARE(controller->view()["planFee"].toString(),QString("3.80000000"));
    controller->approve();drain();
    QCOMPARE(sent.size(),1);
    const auto path=QDir(f.tmp.path()).filePath(QLatin1String(cath_pq_approved::fileName));
    QVERIFY(QFile::exists(path));
    for(int i=0;i<n;++i){
        if(i==7||i==19){
            controller.reset();
            controller=std::make_unique<PqMigration>(f.wallet,f.setup,f.prefs);
            controller->refreshStatus();drain();
            QVERIFY(controller->view()["savedPlanAvailable"].toBool());
            controller->resumeApprovedPlan();drain();
            QCOMPARE(sent.size(),i+1);
            QVERIFY(controller->view()["planRunning"].toBool());
        }
        confirmed.insert(ids[i]);
        QMetaObject::invokeMethod(controller.get(),"advancePlan");
        drain();
        if(i+1<n){
            QCOMPARE(sent.size(),i+2);
            QCOMPARE(relayed.at(i+1),ids[i+1]);
        }
    }
    QCOMPARE(sent.size(),n);
    QCOMPARE(controller->view()["state"].toString(),QString("plan_done"));
    QVERIFY(!QFile::exists(path));
    j::Snapshot recorded;
    QCOMPARE(f.journal().read(recorded),j::Result::Ok);
    QCOMPARE(recorded.entries.size(),n+1);
    for(int i=0;i<n;++i)QCOMPARE(recorded.entries[i+1].tx.txid,ids[i]);
}
void approvedPlanStorageRejectsTampering() {
    Fixture f;
    const cath_pq_journal::Scope scope{f.wallet.m_address,GEN,f.setup.owner()};
    cath_pq_approved::Saved saved;saved.plan.cap={200000000,20000000};
    j::SignedTx tx=old;tx.txid=NEW;tx.blob=NEW_WIRE;
    QVERIFY(saved.plan.add(tx,{QString(64,'1')}));
    saved.baseIds.append(OLD);
    saved.signature="synthetic-not-an-actual-signature";
    QCOMPARE(cath_pq_approved::save(f.wallet.dir,scope,saved),cath_pq_approved::Result::Ok);
    cath_pq_approved::Saved loaded;
    QCOMPARE(cath_pq_approved::read(f.wallet.dir,scope,loaded),cath_pq_approved::Result::Ok);
    QCOMPARE(cath_pq_approved::planMessage(scope,loaded),cath_pq_approved::planMessage(scope,saved));
    const auto path=QDir(f.tmp.path()).filePath(QLatin1String(cath_pq_approved::fileName));
    QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));
    QByteArray data=file.readAll();file.close();
    data.replace("\"fee\":\"10000000\"","\"fee\":\"99999999\"");
    QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));
    QCOMPARE(file.write(data),qint64(data.size()));file.close();
    QCOMPARE(cath_pq_approved::read(f.wallet.dir,scope,loaded),cath_pq_approved::Result::Corrupt);
    QVERIFY(QFile::exists(path));
    QCOMPARE(cath_pq_approved::save(f.wallet.dir,scope,saved),cath_pq_approved::Result::Corrupt);
}
void corruptedPersistedPlanPreventsPreparation() {
    Fixture f;f.seen=Fixture::Confirmed;
    QCOMPARE(f.journal().approve({100000000,10000000},old),j::Result::Ok);
    auto path=QDir(f.tmp.path()).filePath(QLatin1String(cath_pq_approved::fileName));
    QFile file(path);QVERIFY(file.open(QIODevice::WriteOnly));
    QVERIFY(file.write("{broken")>0);file.close();
    PqMigration c(f.wallet,f.setup,f.prefs);
    c.refreshStatus();f.rpc.drain();
    QVERIFY(c.view()["savedPlanCorrupt"].toBool());
    QVERIFY(!c.view()["canStartNewBatch"].toBool());
    const auto before=f.bytes();
    f.rpc.calls.clear();c.startNewBatch();f.rpc.drain();
    QCOMPARE(f.bytes(),before);QVERIFY(f.noSpend());
}
void planRejectsDuplicateInputsAndExcessFees() {
    cath_pq_plan::Plan p;p.cap={200000000,20000000};
    const QString firstImage(64,'1'),secondImage(64,'2');
    j::SignedTx a{NEW,NEW_WIRE,100000000,90000000,0,10000000};
    auto b=a;b.txid=QString(64,'f');
    QVERIFY(p.add(a,{firstImage}));QVERIFY(!p.add(b,{firstImage}));
    b.fee=10000001;b.principal=b.source-b.fee;
    QVERIFY(!p.add(b,{secondImage}));
    b.fee=10000000;b.principal=b.source-b.fee;
    QVERIFY(p.add(b,{secondImage}));QVERIFY(p.full());
    QCOMPARE(p.principal,quint64(180000000));QCOMPARE(p.fee,quint64(20000000));
}
void planCancelBeforeApprovalCannotRelay() {
    Fixture f;const auto ordinary=f.rpc.answer;
    f.rpc.answer=[&](QString m,QJsonObject p)->QJsonObject{
        if(m=="cath_prepare_pq_plan_step")return {{"plan_version",1},{"done",false},{"batch",QJsonObject{{"genesis",GEN},{"owner",f.setup.owner()},{"tx_hash",NEW},
            {"principal_atoms","90000000"},{"fee_atoms","10000000"},{"source_atoms","100000000"},{"change_atoms","0"},{"tx_blob",QString::fromLatin1(NEW_WIRE.toHex())},{"input_key_images",QJsonArray{QString(64,'1')}}}}};
        if(m=="cath_inspect_pq_migration"){auto r=ordinary(m,p);r["input_key_images"]=QJsonArray{QString(64,'1')};return r;}
        return ordinary(m,p);
    };
    PqMigration c(f.wallet,f.setup,f.prefs);c.previewPlan("1","0.20",true);
    for(int i=0;i<5;++i){f.rpc.drain();QCoreApplication::processEvents();}
    QVERIFY(c.view()["planReview"].toBool());c.cancelPlan();c.approve();f.rpc.drain();
    QMetaObject::invokeMethod(&c,"advancePlan");f.rpc.drain();
    QVERIFY(f.bytes().isEmpty());QVERIFY(!f.rpc.calls.contains("sign"));QVERIFY(!f.rpc.calls.contains("send_raw_transaction"));
}
void existingStatus_data() {
    QTest::addColumn<int>("seen");QTest::addColumn<QString>("state");
    QTest::newRow("missing")<<int(Fixture::Missing)<<QString("missing");
    QTest::newRow("pool")<<int(Fixture::Pool)<<QString("pool");
    QTest::newRow("confirmed-with-unused-budget")<<int(Fixture::Confirmed)<<QString("confirmed");
}
void existingStatus() {
    QFETCH(int,seen);QFETCH(QString,state);
    Fixture f;f.seen=Fixture::Seen(seen);QCOMPARE(f.journal().approve({300000000,200000000},old),j::Result::Ok);
    const auto before=f.bytes();QVERIFY(!before.isEmpty());
    PqMigration c(f.wallet,f.setup,f.prefs);
    c.refreshStatus();f.rpc.drain();
    QCOMPARE(c.view()["state"].toString(),state);QCOMPARE(c.view()["lastTxid"].toString(),OLD);QCOMPARE(f.bytes(),before);QVERIFY(f.noSpend());
    QCoreApplication::processEvents();f.rpc.drain(); // Scheduled startup check also has no spend authority.
    QCOMPARE(f.bytes(),before);QVERIFY(f.noSpend());
}
void newBatchRequiresFreshExplicitReview() {
    Fixture f;f.seen=Fixture::Confirmed;QCOMPARE(f.journal().approve({300000000,200000000},old),j::Result::Ok);
    PqMigration c(f.wallet,f.setup,f.prefs);
    c.refreshStatus();f.rpc.drain();QVERIFY(f.noSpend());
    const auto original=f.bytes();
    c.preview("1","0.20",true);f.rpc.drain();QVERIFY(f.noSpend());
    c.startNewBatch();f.rpc.drain();QVERIFY(f.noSpend());QCOMPARE(f.bytes(),original);
    c.preview("1","0.20",false);f.rpc.drain();QVERIFY(f.noSpend());
    c.preview("1","0.20",true);f.rpc.drain();
    QCOMPARE(c.view()["state"].toString(),QString("review"));
    QCOMPARE(c.view()["lastTxid"].toString(),OLD);QCOMPARE(c.view()["txid"].toString(),NEW);
    QCOMPARE(c.view()["principal"].toString(),QString("0.90000000"));QCOMPARE(c.view()["fee"].toString(),QString("0.10000000"));
    QVERIFY(!f.rpc.calls.contains("sign"));QVERIFY(!f.rpc.calls.contains("send_raw_transaction"));
    c.refreshStatus();f.rpc.drain();QVERIFY(!f.rpc.calls.contains("send_raw_transaction"));
    c.approve();f.rpc.drain();QCOMPARE(f.rpc.calls.count("send_raw_transaction"),1);
    QCOMPARE(c.view()["lastTxid"].toString(),NEW);
    f.rpc.calls.clear();c.refreshStatus();f.rpc.drain();QVERIFY(f.noSpend());QCOMPARE(c.view()["lastTxid"].toString(),NEW);
}
void firstBatchCancelThenExplicitSendNoRepeat() {
    Fixture f;PqMigration c(f.wallet,f.setup,f.prefs);
    c.preview("1","0.20",true);f.rpc.drain();
    QCOMPARE(c.view()["state"].toString(),QString("review"));
    QVERIFY(f.bytes().isEmpty());c.approve();QVERIFY(!f.rpc.queue.empty());
    c.discardPreview();f.rpc.drain();QVERIFY(f.bytes().isEmpty());
    QVERIFY(!f.rpc.calls.contains("sign"));QVERIFY(!f.rpc.calls.contains("send_raw_transaction"));
    c.preview("1","0.20",true);f.rpc.drain();c.approve();f.rpc.drain();
    QCOMPARE(f.rpc.calls.count("send_raw_transaction"),1);QCOMPARE(c.view()["lastTxid"].toString(),NEW);
    f.rpc.calls.clear();c.refreshStatus();f.rpc.drain();QVERIFY(f.noSpend());
}
void statusAfterVisibilityRevocationNeverReactivatesApproval() {
    Fixture f;f.seen=Fixture::Confirmed;QCOMPARE(f.journal().approve({300000000,200000000},old),j::Result::Ok);
    PqMigration c(f.wallet,f.setup,f.prefs);c.refreshStatus();f.rpc.drain();
    f.prefs.visibility="private";emit f.prefs.amountVisibilityChanged();
    f.rpc.calls.clear();c.refreshStatus();f.rpc.drain();
    QCOMPARE(c.view()["lastTxid"].toString(),OLD);QVERIFY(c.view()["paused"].toBool());QVERIFY(f.noSpend());
    f.prefs.visibility="public";emit f.prefs.amountVisibilityChanged();c.preview("1","0.20",true);c.approve();f.rpc.drain();
    QCoreApplication::processEvents();f.rpc.drain();QVERIFY(f.noSpend());
    j::Snapshot disk;QCOMPARE(f.journal().read(disk),j::Result::Ok);QCOMPARE(disk.control,j::Control::Paused);
}
void stopBetweenReviewAndPendingApproveThenRestart() {
    Fixture f;f.seen=Fixture::Confirmed;QCOMPARE(f.journal().approve({300000000,200000000},old),j::Result::Ok);
    {
        PqMigration c(f.wallet,f.setup,f.prefs);c.refreshStatus();f.rpc.drain();c.startNewBatch();f.rpc.drain();c.preview("1","0.20",true);f.rpc.drain();
        c.approve();QVERIFY(!f.rpc.queue.empty());
        c.stop();f.rpc.calls.clear();f.rpc.drain();QVERIFY(f.rpc.calls.empty());
        j::Snapshot disk;QCOMPARE(f.journal().read(disk),j::Result::Ok);QCOMPARE(disk.control,j::Control::Stopped);
        QCOMPARE(disk.entries.size(),1);
    }
    PqMigration restart(f.wallet,f.setup,f.prefs);
    restart.refreshStatus();f.rpc.drain();
    QCOMPARE(restart.view()["lastTxid"].toString(),OLD);QVERIFY(restart.view()["stopped"].toBool());QVERIFY(f.noSpend());
    restart.preview("1","0.20",true);restart.approve();f.rpc.drain();QVERIFY(f.noSpend());
}
void stopAfterJournalCommitBeforeRelayCallback() {
    Fixture f;f.seen=Fixture::Confirmed;QCOMPARE(f.journal().approve({300000000,200000000},old),j::Result::Ok);
    PqMigration c(f.wallet,f.setup,f.prefs);c.refreshStatus();f.rpc.drain();c.startNewBatch();f.rpc.drain();c.preview("1","0.20",true);f.rpc.drain();c.approve();
    for(int i=0;i<70 && c.view()["lastTxid"].toString()!=NEW;i++){
        QVERIFY(!f.rpc.queue.empty());auto cb=std::move(f.rpc.queue.front());f.rpc.queue.pop_front();cb();
    }
    QCOMPARE(c.view()["lastTxid"].toString(),NEW);QVERIFY(!f.rpc.calls.contains("send_raw_transaction"));
    c.stop();f.rpc.drain();QVERIFY(!f.rpc.calls.contains("send_raw_transaction"));
    j::Snapshot disk;QCOMPARE(f.journal().read(disk),j::Result::Ok);QCOMPARE(disk.control,j::Control::Stopped);QCOMPARE(disk.entries.size(),2);
}
void equalCapsRejectedBeforeWalletTransport() {
    Fixture f;PqMigration c(f.wallet,f.setup,f.prefs);
    c.preview("1","1",true);f.rpc.drain();
    QCOMPARE(c.view()["state"].toString(),QString("limits"));QVERIFY(f.rpc.calls.empty());
}
void reviewShowsActualDebitAndUnsentAmount_data() {
    QTest::addColumn<QString>("limit");QTest::addColumn<QString>("principal");QTest::addColumn<QString>("fee");
    QTest::addColumn<QString>("source");QTest::addColumn<QString>("change");
    QTest::addColumn<QString>("debit");QTest::addColumn<QString>("unused");
    QTest::newRow("change-is-not-spent")<<QString("2")<<QString("80000000")<<QString("10000000")
        <<QString("100000000")<<QString("10000000")<<QString("0.90000000")<<QString("1.10000000");
    QTest::newRow("reported-large-batch")<<QString("275479.28614923")<<QString("1484833510700")<<QString("7808850")
        <<QString("1484841319550")<<QString("0")<<QString("14848.41319550")<<QString("260630.87295373");
}
void reviewShowsActualDebitAndUnsentAmount() {
    QFETCH(QString,limit);QFETCH(QString,principal);QFETCH(QString,fee);QFETCH(QString,source);QFETCH(QString,change);
    QFETCH(QString,debit);QFETCH(QString,unused);
    Fixture f;const auto ordinary=f.rpc.answer;
    f.rpc.answer=[&](QString method,QJsonObject params){
        auto result=ordinary(method,params);
        if(method=="cath_prepare_pq_sweep"||method=="cath_inspect_pq_migration"){
            result["principal_atoms"]=principal;result["fee_atoms"]=fee;result["source_atoms"]=source;result["change_atoms"]=change;
        }
        return result;
    };
    PqMigration c(f.wallet,f.setup,f.prefs);c.preview(limit,"0.20",true);f.rpc.drain();
    QVERIFY(c.view()["hasDraft"].toBool());QCOMPARE(c.view()["debit"].toString(),debit);
    QCOMPARE(c.view()["unusedAmount"].toString(),unused);QVERIFY(c.view()["partialBatch"].toBool());
    QVERIFY(f.bytes().isEmpty());QVERIFY(!f.rpc.calls.contains("sign"));QVERIFY(!f.rpc.calls.contains("send_raw_transaction"));
}
void manualScanDoesNotStayCurrentAcrossHeightOrObservedTipChanges() {
    Fixture f;f.seen=Fixture::Confirmed;f.wallet.m_networkBlocks=4658;
    const auto ordinary=f.rpc.answer;
    f.rpc.answer=[&](QString method,QJsonObject params)->QJsonObject{
        const auto text=[](QJsonObject value){return QString::fromUtf8(QJsonDocument(value).toJson(QJsonDocument::Compact));};
        if(method=="get_last_block_header")return {{"status","OK"},{"block_header",QJsonObject{
            {"height",4657},{"hash",f.changedTip?NEW:TIP},{"orphan_status",false}}}};
        if(method=="get_block_header_by_height"&&params["height"].toInteger()==4656)
            return {{"status","OK"},{"block_header",QJsonObject{{"height",4656},{"hash",BLOCK},{"orphan_status",false}}}};
        if(method=="get_block"){
            const QJsonObject miner{{"version",2},{"unlock_time",0},{"vin",QJsonArray{QJsonObject{}}},{"vout",QJsonArray{}}};
            return {{"status","OK"},{"block_header",QJsonObject{{"height",4657},{"hash",f.changedTip?NEW:TIP},{"prev_hash",BLOCK},{"orphan_status",false}}},
                {"miner_tx_hash",QString(64,'f')},{"tx_hashes",QJsonArray{OLD}},
                {"json",text({{"miner_tx",miner},{"tx_hashes",QJsonArray{OLD}}})}};
        }
        if(method=="get_transactions"){
            const auto lock=GEN+f.setup.owner()+QStringLiteral("804a5d0500000000"); // 0.90000000 CATH, little endian.
            const QJsonObject tx{{"version",5},{"unlock_time",0},{"vin",QJsonArray{QJsonObject{}}},
                {"vout",QJsonArray{QJsonObject{{"amount",0},{"target",QJsonObject{{"script",QJsonObject{{"script",lock}}}}}}}}};
            return {{"status","OK"},{"txs",QJsonArray{QJsonObject{{"tx_hash",OLD},{"as_hex",QString::fromLatin1(OLD_WIRE.toHex())},
                {"as_json",text(tx)},{"in_pool",false},{"block_height",4657}}}},{"missed_tx",QJsonArray{}}};
        }
        return ordinary(method,params);
    };
    QCOMPARE(f.journal().approve({100000000,10000000},old),j::Result::Ok);const auto before=f.bytes();
    PqMigration c(f.wallet,f.setup,f.prefs);c.refreshStatus();f.rpc.drain();
    QCoreApplication::processEvents();f.rpc.drain();
    c.scan();f.rpc.drain();QCOMPARE(c.view()["pqTotal"].toString(),QString("0.90000000"));
    QCOMPARE(c.view()["scanTip"].toString(),TIP);
    ++f.wallet.m_networkBlocks;emit f.wallet.syncChanged();
    QVERIFY(c.view()["pqTotal"].toString().isEmpty());QVERIFY(c.view()["scanTip"].toString().isEmpty());
    --f.wallet.m_networkBlocks;c.scan();f.rpc.drain();QVERIFY(!c.view()["pqTotal"].toString().isEmpty());
    f.changedTip=true;c.refreshStatus();f.rpc.drain();
    QVERIFY(c.view()["pqTotal"].toString().isEmpty());QVERIFY(c.view()["scanTip"].toString().isEmpty());
    // A slow scan that finishes after the wallet advances must not republish
    // its old snapshot. None of these refresh paths can sign or relay anything.
    f.changedTip=false;c.scan();++f.wallet.m_networkBlocks;emit f.wallet.syncChanged();f.rpc.drain();
    QVERIFY(c.view()["pqTotal"].toString().isEmpty());QVERIFY(c.view()["scanTip"].toString().isEmpty());
    QVERIFY(f.noSpend());QCOMPARE(f.bytes(),before);
}
void refusesZeroPrincipalEvenUnderValidCaps() {
    Fixture f;f.invalidAmount=true;PqMigration c(f.wallet,f.setup,f.prefs);
    c.preview("1","0.20",true);f.rpc.drain();
    QCOMPARE(c.view()["state"].toString(),QString("inspect"));c.approve();f.rpc.drain();
    QVERIFY(!f.rpc.calls.contains("sign"));QVERIFY(!f.rpc.calls.contains("send_raw_transaction"));
}
void newConsentAfterExhaustedPlan_data() {
    QTest::addColumn<int>("control");
    QTest::newRow("active-exhausted")<<int(j::Control::Active);
    QTest::newRow("stopped-confirmed")<<int(j::Control::Stopped);
    QTest::newRow("paused-confirmed")<<int(j::Control::Paused);
}
void newConsentAfterExhaustedPlan() {
    QFETCH(int,control);
    Fixture f;f.seen=Fixture::Confirmed;
    QCOMPARE(f.journal().approve({100000000,10000000},old),j::Result::Ok);
    if(control==int(j::Control::Stopped))QCOMPARE(f.journal().stop(),j::Result::Ok);
    if(control==int(j::Control::Paused))QCOMPARE(f.journal().pause(),j::Result::Ok);
    const auto original=f.bytes();QVERIFY(original.startsWith(QByteArray("CATH-PQ-MIGRATION-JOURNAL\x01")));
    {
        PqMigration c(f.wallet,f.setup,f.prefs);c.refreshStatus();f.rpc.drain();
        QVERIFY(c.view()["canStartNewBatch"].toBool());QVERIFY(!c.view()["canPreview"].toBool());
        c.preview("2","0.20",true);c.approve();f.rpc.drain();QVERIFY(f.noSpend());QCOMPARE(f.bytes(),original);
        c.startNewBatch();f.rpc.drain();
        QVERIFY(c.view()["newBatch"].toBool());QVERIFY(c.view()["canPreview"].toBool());
        QCOMPARE(c.view()["state"].toString(),QString("new_batch"));QVERIFY(f.noSpend());QCOMPARE(f.bytes(),original);
        // The timer/status path must neither reactivate the old consent nor hide the new preparation.
        c.refreshStatus();f.rpc.drain();QCOMPARE(c.view()["state"].toString(),QString("new_batch"));
        QCOMPARE(f.bytes(),original);QVERIFY(f.noSpend());
        c.preview("2","0.20",true);f.rpc.drain();QVERIFY(c.view()["hasDraft"].toBool());
        QVERIFY(!f.rpc.calls.contains("sign"));QVERIFY(!f.rpc.calls.contains("send_raw_transaction"));QCOMPARE(f.bytes(),original);
        c.discardPreview();f.rpc.drain();QVERIFY(!c.view()["newBatch"].toBool());QVERIFY(!c.view()["hasDraft"].toBool());
        QCOMPARE(f.bytes(),original);c.approve();f.rpc.drain();QVERIFY(!f.rpc.calls.contains("sign"));
        c.startNewBatch();f.rpc.drain();c.preview("2","0.20",true);f.rpc.drain();c.approve();f.rpc.drain();
        QCOMPARE(f.rpc.calls.count("send_raw_transaction"),1);QCOMPARE(c.view()["lastTxid"].toString(),NEW);
        QVERIFY(!c.view()["newBatch"].toBool());
        j::Snapshot saved;QCOMPARE(f.journal().read(saved),j::Result::Ok);
        QCOMPARE(saved.control,j::Control::Active);QCOMPARE(saved.entries.size(),2);
        QCOMPARE(saved.entries.first().tx.txid,OLD);QCOMPARE(saved.entries.first().tx.blob,OLD_WIRE);
        QCOMPARE(saved.budget.maxSource,quint64(100000000));QCOMPARE(saved.budget.maxFee,quint64(10000000));
        QCOMPARE(saved.consents.size(),1);QCOMPARE(saved.consents.first().firstEntry,qsizetype(1));
        QCOMPARE(saved.consents.first().budget.maxSource,quint64(200000000));
        QCOMPARE(saved.consents.first().budget.maxFee,quint64(20000000));
        QVERIFY(f.bytes().startsWith(QByteArray("CATH-PQ-MIGRATION-JOURNAL\x02")));
    }
    f.rpc.calls.clear();const auto after=f.bytes();
    PqMigration restarted(f.wallet,f.setup,f.prefs);restarted.refreshStatus();f.rpc.drain();
    QCOMPARE(restarted.view()["lastTxid"].toString(),NEW);QVERIFY(!restarted.view()["newBatch"].toBool());
    QVERIFY(f.noSpend());QCOMPARE(f.bytes(),after);
}
void staleHistoryCannotOpenOrApproveNewConsent() {
    for(const auto seen:{Fixture::Missing,Fixture::Pool}) {
        Fixture f;f.seen=Fixture::Confirmed;QCOMPARE(f.journal().approve({100000000,10000000},old),j::Result::Ok);
        QCOMPARE(f.journal().stop(),j::Result::Ok);const auto original=f.bytes();
        PqMigration c(f.wallet,f.setup,f.prefs);c.refreshStatus();f.rpc.drain();
        f.seen=seen;c.startNewBatch();f.rpc.drain();
        QVERIFY(!c.view()["newBatch"].toBool());QVERIFY(!c.view()["canPreview"].toBool());
        QCOMPARE(f.bytes(),original);QVERIFY(f.noSpend());
        f.seen=Fixture::Confirmed;c.refreshStatus();f.rpc.drain();c.startNewBatch();f.rpc.drain();
        c.preview("2","0.20",true);f.rpc.drain();QVERIFY(c.view()["hasDraft"].toBool());
        f.seen=seen;c.approve();f.rpc.drain();
        QVERIFY(!f.rpc.calls.contains("sign"));QVERIFY(!f.rpc.calls.contains("send_raw_transaction"));QCOMPARE(f.bytes(),original);
    }
}
void changedTipAndStopCancelNewPreparation() {
    Fixture f;f.seen=Fixture::Confirmed;QCOMPARE(f.journal().approve({100000000,10000000},old),j::Result::Ok);
    QCOMPARE(f.journal().stop(),j::Result::Ok);const auto original=f.bytes();
    PqMigration c(f.wallet,f.setup,f.prefs);c.refreshStatus();f.rpc.drain();f.rpc.calls.clear();
    c.startNewBatch();
    for(int i=0;i<30 && !f.rpc.calls.contains("get_block");++i){
        QVERIFY(!f.rpc.queue.empty());auto cb=std::move(f.rpc.queue.front());f.rpc.queue.pop_front();cb();
    }
    QVERIFY(f.rpc.calls.contains("get_block"));f.changedTip=true;f.rpc.drain();
    QVERIFY(!c.view()["newBatch"].toBool());QVERIFY(!c.view()["canPreview"].toBool());QVERIFY(f.noSpend());QCOMPARE(f.bytes(),original);
    f.changedTip=false;c.refreshStatus();f.rpc.drain();c.startNewBatch();c.stop();f.rpc.drain();
    QVERIFY(!c.view()["newBatch"].toBool());QVERIFY(f.noSpend());QCOMPARE(f.bytes(),original);
    c.refreshStatus();f.rpc.drain();c.startNewBatch();f.rpc.drain();c.preview("2","0.20",true);f.rpc.drain();c.approve();c.stop();f.rpc.drain();
    QVERIFY(!f.rpc.calls.contains("sign"));QVERIFY(!f.rpc.calls.contains("send_raw_transaction"));QCOMPARE(f.bytes(),original);
}
void reopenedWalletCanContinueWithSignedHistoricalOwner() {
    Fixture f;f.seen=Fixture::Confirmed;f.setup.proof=false;
    QCOMPARE(f.journal().approve({100000000,10000000},old),j::Result::Ok);
    const auto before=f.bytes();
    PqMigration c(f.wallet,f.setup,f.prefs);c.refreshStatus();f.rpc.drain();
    QVERIFY(c.view()["canStartNewBatch"].toBool());QVERIFY(f.noSpend());
    c.startNewBatch();f.rpc.drain();QVERIFY(c.view()["canPreview"].toBool());QVERIFY(f.noSpend());
    c.preview("2","0.20",true);f.rpc.drain();
    QVERIFY(c.view()["hasDraft"].toBool());QCOMPARE(f.rpc.calls.count("get_attribute"),1);
    QVERIFY(!f.rpc.calls.contains("sign"));QVERIFY(!f.rpc.calls.contains("send_raw_transaction"));
    QCOMPARE(f.bytes(),before);
    c.approve();f.rpc.drain();
    QCOMPARE(f.rpc.calls.count("get_attribute"),2);QCOMPARE(f.rpc.calls.count("send_raw_transaction"),1);
    QCOMPARE(c.view()["lastTxid"].toString(),NEW);
}
void missingOrInvalidHistoricalConsentCannotPrepareOrSend() {
    for(int failure:{0,1,2}) {
        Fixture f;f.seen=Fixture::Confirmed;f.setup.proof=false;
        f.missingHistoricalConsent=failure==1;f.invalidHistoricalConsent=failure==0;
        if(failure==2)f.rpc.walletErrorMethod="get_attribute";
        QCOMPARE(f.journal().approve({100000000,10000000},old),j::Result::Ok);
        const auto before=f.bytes();
        PqMigration c(f.wallet,f.setup,f.prefs);c.refreshStatus();f.rpc.drain();
        c.startNewBatch();f.rpc.drain();c.preview("2","0.20",true);f.rpc.drain();
        QCOMPARE(c.view()["state"].toString(),QString("owner_proof"));
        QCOMPARE(c.view()["readiness"].toString(),QString("verify"));
        QVERIFY(!c.view()["hasDraft"].toBool());
        c.approve();f.rpc.drain();
        QVERIFY(!f.rpc.calls.contains("cath_prepare_pq_sweep"));QVERIFY(!f.rpc.calls.contains("sign"));
        QVERIFY(!f.rpc.calls.contains("send_raw_transaction"));QCOMPARE(f.bytes(),before);
    }
}
void historicalConsentMustStillVerifyAtApproval() {
    Fixture f;f.seen=Fixture::Confirmed;f.setup.proof=false;
    QCOMPARE(f.journal().approve({100000000,10000000},old),j::Result::Ok);
    const auto before=f.bytes();
    PqMigration c(f.wallet,f.setup,f.prefs);c.refreshStatus();f.rpc.drain();
    c.startNewBatch();f.rpc.drain();c.preview("2","0.20",true);f.rpc.drain();
    QVERIFY(c.view()["hasDraft"].toBool());f.invalidHistoricalConsent=true;
    c.approve();f.rpc.drain();
    QVERIFY(!f.rpc.calls.contains("sign"));QVERIFY(!f.rpc.calls.contains("send_raw_transaction"));
    QCOMPARE(c.view()["state"].toString(),QString("owner_proof"));QCOMPARE(f.bytes(),before);
}
void historicalConsentCannotAuthenticateAlteredOriginalBudget() {
    Fixture f;f.seen=Fixture::Confirmed;f.setup.proof=false;
    // The stored native signature belongs to the original 1 CATH / 0.1 CATH
    // consent. A different valid journal budget must not retrieve that proof.
    QCOMPARE(f.journal().approve({200000000,10000000},old),j::Result::Ok);
    const auto before=f.bytes();
    PqMigration c(f.wallet,f.setup,f.prefs);c.refreshStatus();f.rpc.drain();
    c.startNewBatch();f.rpc.drain();c.preview("2","0.20",true);f.rpc.drain();
    QCOMPARE(c.view()["state"].toString(),QString("owner_proof"));
    QVERIFY(!f.rpc.calls.contains("cath_prepare_pq_sweep"));
    QVERIFY(!f.rpc.calls.contains("sign"));QVERIFY(!f.rpc.calls.contains("send_raw_transaction"));
    QCOMPARE(f.bytes(),before);
}
void tipChangeAfterConsentLeavesHistoricalJournalUntouched() {
    Fixture f;f.seen=Fixture::Confirmed;f.setup.proof=false;
    QCOMPARE(f.journal().approve({100000000,10000000},old),j::Result::Ok);
    const auto before=f.bytes();
    PqMigration c(f.wallet,f.setup,f.prefs);c.refreshStatus();f.rpc.drain();
    c.startNewBatch();f.rpc.drain();c.preview("2","0.20",true);f.rpc.drain();
    c.approve();
    for(int i=0;i<80 && !f.rpc.calls.contains("store");++i) {
        QVERIFY(!f.rpc.queue.empty());auto cb=std::move(f.rpc.queue.front());f.rpc.queue.pop_front();cb();
    }
    QVERIFY(f.rpc.calls.contains("store"));f.changedTip=true;f.rpc.drain();
    QCOMPARE(c.view()["state"].toString(),QString("waiting"));
    QVERIFY(!f.rpc.calls.contains("send_raw_transaction"));QCOMPARE(f.bytes(),before);
}
void nativeStateChangeDuringConsentCannotCommitAnUnsentBatch_data() {
    QTest::addColumn<int>("change");
    QTest::newRow("native-sync")<<0;QTest::newRow("native-busy")<<1;
    QTest::newRow("other-payment")<<2;QTest::newRow("pq-stake")<<3;
}
void nativeStateChangeDuringConsentCannotCommitAnUnsentBatch() {
    QFETCH(int,change);
    Fixture f;f.seen=Fixture::Confirmed;f.setup.proof=false;
    QCOMPARE(f.journal().approve({100000000,10000000},old),j::Result::Ok);
    const auto before=f.bytes();
    PqMigration c(f.wallet,f.setup,f.prefs);c.refreshStatus();f.rpc.drain();
    c.startNewBatch();f.rpc.drain();c.preview("2","0.20",true);f.rpc.drain();
    c.approve();
    for(int i=0;i<80 && !f.rpc.calls.contains("store");++i) {
        QVERIFY(!f.rpc.queue.empty());auto cb=std::move(f.rpc.queue.front());f.rpc.queue.pop_front();cb();
    }
    QVERIFY(f.rpc.calls.contains("store"));
    if(change==0)f.wallet.ready=false;
    if(change==1)f.wallet.working=true;
    if(change==2)f.wallet.pending.append("unrelated-payment");
    if(change==3)f.wallet.staking=true;
    emit f.wallet.syncChanged();emit f.wallet.changed();f.rpc.drain();
    QCOMPARE(c.view()["state"].toString(),QString("waiting"));
    QVERIFY(!c.view()["hasDraft"].toBool());QVERIFY(c.view()["newBatch"].toBool());
    QVERIFY(!f.rpc.calls.contains("send_raw_transaction"));QCOMPARE(f.bytes(),before);
    // A fresh preparation can be requested once the native wallet
    // is ready, without leaving an unbroadcast signed batch in the journal.
    f.wallet.ready=true;f.wallet.working=f.wallet.staking=false;f.wallet.pending.clear();
    emit f.wallet.syncChanged();emit f.wallet.changed();
    QVERIFY(c.view()["canPreview"].toBool());
    c.preview("2","0.20",true);f.rpc.drain();QVERIFY(c.view()["hasDraft"].toBool());
    c.approve();f.rpc.drain();
    QCOMPARE(f.rpc.calls.count("send_raw_transaction"),1);
    QCOMPARE(c.view()["lastTxid"].toString(),NEW);
}
void replacementBudgetWhileApprovingCannotChangeTheSavedPlan() {
    Fixture f;f.seen=Fixture::Confirmed;f.setup.proof=false;
    QCOMPARE(f.journal().approve({100000000,10000000},old),j::Result::Ok);
    PqMigration c(f.wallet,f.setup,f.prefs);c.refreshStatus();f.rpc.drain();
    c.startNewBatch();f.rpc.drain();c.preview("2","0.20",true);f.rpc.drain();
    c.approve();
    for(int i=0;i<80 && !f.rpc.calls.contains("store");++i) {
        QVERIFY(!f.rpc.queue.empty());auto cb=std::move(f.rpc.queue.front());f.rpc.queue.pop_front();cb();
    }
    QVERIFY(f.rpc.calls.contains("store"));
    QVERIFY(QFile::remove(QDir(f.tmp.path()).filePath("pq-migration-v1.journal")));
    QCOMPARE(f.journal().approve({200000000,10000000},old),j::Result::Ok);
    const auto replacement=f.bytes();f.rpc.drain();
    QCOMPARE(c.view()["state"].toString(),QString("journal"));
    QVERIFY(!f.rpc.calls.contains("send_raw_transaction"));QCOMPARE(f.bytes(),replacement);
}
void lockingDuringHistoricalAuthenticationCancelsPreparation() {
    Fixture f;f.seen=Fixture::Confirmed;f.setup.proof=false;
    QCOMPARE(f.journal().approve({100000000,10000000},old),j::Result::Ok);
    const auto before=f.bytes();
    PqMigration c(f.wallet,f.setup,f.prefs);c.refreshStatus();f.rpc.drain();
    c.startNewBatch();f.rpc.drain();c.preview("2","0.20",true);
    for(int i=0;i<60 && !f.rpc.calls.contains("get_attribute");++i) {
        QVERIFY(!f.rpc.queue.empty());auto cb=std::move(f.rpc.queue.front());f.rpc.queue.pop_front();cb();
    }
    QVERIFY(f.rpc.calls.contains("get_attribute"));
    f.setup.visible=false;emit f.setup.changed();f.rpc.drain();
    QCOMPARE(c.view()["readiness"].toString(),QString("locked"));
    QVERIFY(!c.view()["newBatch"].toBool());QVERIFY(!c.view()["hasDraft"].toBool());
    QVERIFY(!f.rpc.calls.contains("cath_prepare_pq_sweep"));
    QVERIFY(!f.rpc.calls.contains("sign"));QVERIFY(!f.rpc.calls.contains("send_raw_transaction"));
    QCOMPARE(f.bytes(),before);
}
void firstMigrationStillRequiresLiveBackupProof() {
    Fixture f;f.setup.proof=false;
    PqMigration c(f.wallet,f.setup,f.prefs);
    QCOMPARE(c.view()["readiness"].toString(),QString("verify"));
    c.preview("2","0.20",true);c.approve();f.rpc.drain();
    QVERIFY(f.noSpend());QVERIFY(f.bytes().isEmpty());
}
void proofRevocationCancelsNewPreparation() {
    Fixture f;f.seen=Fixture::Confirmed;QCOMPARE(f.journal().approve({100000000,10000000},old),j::Result::Ok);
    QCOMPARE(f.journal().stop(),j::Result::Ok);const auto original=f.bytes();
    PqMigration c(f.wallet,f.setup,f.prefs);c.refreshStatus();f.rpc.drain();c.startNewBatch();f.rpc.drain();
    c.preview("2","0.20",true);f.setup.proof=false;emit f.setup.changed();f.rpc.drain();
    QVERIFY(!c.view()["newBatch"].toBool());QVERIFY(!c.view()["hasDraft"].toBool());QVERIFY(!c.view()["canStartNewBatch"].toBool());
    QVERIFY(!f.rpc.calls.contains("sign"));QVERIFY(!f.rpc.calls.contains("send_raw_transaction"));QCOMPARE(f.bytes(),original);
    // A later read-only history refresh may offer explicit continuation, but
    // must not resume the cancelled preparation or reactivate the old budget.
    QCoreApplication::processEvents();f.rpc.drain();
    QVERIFY(c.view()["canStartNewBatch"].toBool());QVERIFY(!c.view()["newBatch"].toBool());
    QVERIFY(!c.view()["hasDraft"].toBool());QCOMPARE(f.bytes(),original);
    QVERIFY(!f.rpc.calls.contains("sign"));QVERIFY(!f.rpc.calls.contains("send_raw_transaction"));
}
};
QTEST_GUILESS_MAIN(Tests)
#include "main.moc"
