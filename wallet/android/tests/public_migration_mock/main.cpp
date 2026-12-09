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
