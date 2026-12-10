#include "pqstatusbadge.h"
#include "stubs.h"
#include "pqmigrationscan.h"
#include "cathnetwork.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QtTest>
#include <limits>

namespace {
struct Scan {
    Mock *mock=nullptr;
    quint64 atoms=26850566652539ULL;
    QString tip=QString(64,u'e');
    bool valid=true;
    int calls=0;
};
Scan *activeScan=nullptr;
}
void cath_pq_scan::runDetailed(const QString&,const QString&,Post,Detailed next,quint64){
    auto *scan=activeScan;
    ++scan->calls;
    scan->mock->queue.emplace_back([scan,next]{next(scan->valid,scan->atoms,scan->atoms,scan->tip,{});});
}

struct Fixture {
    Mock mock;
    NativeWallet wallet;
    PqSetup setup;
    Scan scan;
    QString nodeTip=QString(64,u'e');
    qint64 nodeCount=5686;
    QJsonValue strictBalance=qint64(27376373856997LL);
    bool policyValid=true;
    bool operationBusy=false;
    PqStatusBadge badge{wallet,setup,[this]{return operationBusy;}};
    Fixture(){
        wallet.bridge.mock=&mock;
        scan.mock=&mock;activeScan=&scan;
        mock.answer=[this](QString method,QJsonObject params){
            if(method=="get_balance"){
                if(params["strict"].toBool()&&params["account_index"].toInteger(-1)==0)
                    return QJsonObject{{"balance",strictBalance}};
                return QJsonObject{{"error","A summed balance must use strict accounting"}};
            }
            if(method=="get_last_block_header")return QJsonObject{{"status","OK"},{"untrusted",false},
                {"block_header",QJsonObject{{"height",nodeCount-1},{"hash",nodeTip},{"orphan_status",false}}}};
            if(method=="get_cath_pq_policy")return QJsonObject{
                {"status",policyValid?"OK":"FAILED"},{"untrusted",false},{"schema_version",2},
                {"genesis",QString::fromLatin1(cath_mainnet::genesis)},
                {"amounts_public",true},{"pq_spend_active",true},{"migration_active",true},{"pq_change_active",true},
                {"migration_activation_height",qint64(cath_mainnet::pq_migration_height)},
                {"pq_change_activation_height",qint64(cath_mainnet::pq_change_height)},
                {"next_block_height",nodeCount}};
            return QJsonObject{};
        };
    }
    void drain(){
        for(int i=0;i<100;++i){
            QCoreApplication::processEvents();
            if(mock.queue.empty())return;
            auto next=std::move(mock.queue.front());mock.queue.pop_front();next();
        }
        qFatal("Unexpected badge request loop");
    }
    void verify(){drain();wallet.completeRefresh();drain();}
};

class PqStatusProof:public QObject {
    Q_OBJECT
private slots:
    void totalWaitsForFreshNativeScanAndTipRecheck(){
        Fixture f;f.drain();
        QCOMPARE(f.wallet.refreshCalls,1);
        QVERIFY(!f.badge.balanceVerified());
        QVERIFY(!f.badge.confirmed());
        QVERIFY(f.badge.amount().isEmpty());
        QVERIFY(f.badge.combinedAmount().isEmpty());
        QVERIFY(f.badge.confirmedNativeAmount().isEmpty());
        QCOMPARE(f.badge.lastKnownAmount(),QString("268505.66652539"));
        f.wallet.completeRefresh();
        // Completion of native synchronization alone is not a verified pair.
        QVERIFY(f.badge.combinedAmount().isEmpty());
        QVERIFY(f.badge.confirmedNativeAmount().isEmpty());
        f.drain();
        QVERIFY(f.badge.balanceVerified());QVERIFY(f.badge.confirmed());
        QCOMPARE(f.badge.combinedAmount(),QString("542 269,405 095 36"));
        QCOMPARE(f.badge.confirmedNativeAmount(),QString("273 763,738 569 97"));
        QCOMPARE(f.scan.calls,1);
        QVERIFY(!f.mock.calls.contains("send_raw_transaction"));
        QVERIFY(!f.mock.calls.contains("relay_tx"));
    }
    void previousPairIsCoherentAndNeverBecomesCurrentWithoutVerification(){
        Fixture f;f.drain();
        QVERIFY(f.badge.lastCombinedAmount().isEmpty());
        QVERIFY(f.badge.lastConfirmedNativeAmount().isEmpty());
        QVERIFY(f.badge.lastPairedPqAmount().isEmpty());
        f.wallet.completeRefresh();f.drain();
        QCOMPARE(f.badge.lastCombinedAmount(),QString("542 269,405 095 36"));
        QCOMPARE(f.badge.lastConfirmedNativeAmount(),QString("273 763,738 569 97"));
        QCOMPARE(f.badge.lastPairedPqAmount(),QString("268505.66652539"));
        f.wallet.ready=false;++f.nodeCount;++f.wallet.m_networkBlocks;
        f.nodeTip=f.scan.tip=QString(64,u'f');
        f.strictBalance=qint64(100000000);f.scan.atoms=200000000;
        emit f.wallet.syncChanged();f.drain();
        QVERIFY(f.badge.combinedAmount().isEmpty());
        QCOMPARE(f.badge.lastCombinedAmount(),QString("542 269,405 095 36"));
        f.wallet.completeRefresh();f.drain();
        // A more recent PQ observation must not change the cached pair.
        QCOMPARE(f.badge.lastKnownAmount(),QString("2.00000000"));
        QCOMPARE(f.badge.lastPairedPqAmount(),QString("268505.66652539"));
        QVERIFY(f.badge.combinedAmount().isEmpty());
        f.wallet.completeRefresh();f.drain();
        QCOMPARE(f.badge.combinedAmount(),QString("3"));
        QCOMPARE(f.badge.lastCombinedAmount(),QString("3"));
        QCOMPARE(f.badge.lastConfirmedNativeAmount(),QString("1"));
        QCOMPARE(f.badge.lastPairedPqAmount(),QString("2.00000000"));
    }
    void previousPairSurvivesExpiryButNotIdentityChanges(){
        Fixture f;f.verify();
        f.badge.checkedAt=QDateTime::currentMSecsSinceEpoch()-15001;
        QVERIFY(f.badge.combinedAmount().isEmpty());
        QCOMPARE(f.badge.lastCombinedAmount(),QString("542 269,405 095 36"));
        f.setup.visible=false;emit f.setup.changed();
        QVERIFY(f.badge.lastCombinedAmount().isEmpty());
        QVERIFY(f.badge.lastConfirmedNativeAmount().isEmpty());
        QVERIFY(f.badge.lastPairedPqAmount().isEmpty());
        f.setup.visible=true;emit f.setup.changed();
        QVERIFY(f.badge.lastCombinedAmount().isEmpty());
    }
    void zeroIsVerifiedAndDifferentFromUnknown(){
        Fixture f;f.scan.atoms=0;f.verify();
        QVERIFY(f.badge.balanceVerified());QVERIFY(!f.badge.confirmed());
        QCOMPARE(f.badge.amount(),QString("0.00000000"));
        QCOMPARE(f.badge.combinedAmount(),QString("273 763,738 569 97"));
    }
    void atomicUnitArithmeticBeyondJavascriptIntegerRange(){
        Fixture f;f.strictBalance=qint64(9007199254740993LL);f.scan.atoms=1;f.verify();
        QCOMPARE(f.badge.combinedAmount(),QString("90 071 992,547 409 94"));
    }
    void integerOverflowHidesTotal(){
        Fixture f;f.strictBalance=qint64(1);f.scan.atoms=std::numeric_limits<quint64>::max();f.verify();
        QVERIFY(f.badge.balanceVerified());QVERIFY(f.badge.confirmed());
        QVERIFY(f.badge.combinedAmount().isEmpty());
        QVERIFY(f.badge.confirmedNativeAmount().isEmpty());
    }
    void invalidNativeRpcAmountCannotBeCertified(){
        for(const auto amount:{QJsonValue(QString("123")),QJsonValue(-1),QJsonValue(1.5),QJsonValue()}){
            Fixture f;f.strictBalance=amount;f.verify();
            QVERIFY(!f.badge.balanceVerified());QVERIFY(!f.badge.confirmed());
            QVERIFY(f.badge.combinedAmount().isEmpty());
        }
    }
    void unconfirmedNativeReceiptCannotDoubleCountProtectedInput(){
        Fixture f;
        f.wallet.m_balance="100"; // Includes an unconfirmed 10-CATH native receipt.
        f.strictBalance=qint64(9000000000LL);
        f.scan.atoms=1000000000ULL; // Its PQ input is still unspent on chain.
        f.verify();
        QCOMPARE(f.badge.confirmedNativeAmount(),QString("90"));
        QCOMPARE(f.badge.combinedAmount(),QString("100"));
    }
    void pendingMigrationKeepsVisibleComponentsConsistentUntilConfirmation(){
        Fixture f;
        // The ordinary native balance has already reserved the pending spend,
        // but the transaction is not yet in the canonical chain. The visible
        // confirmed component must still include those confirmed native inputs.
        f.wallet.m_balance="262 122,654 495 75";
        f.strictBalance=qint64(27697106769125LL);
        f.scan.atoms=26850566652539ULL;
        f.verify();
        QCOMPARE(f.badge.confirmedNativeAmount(),QString("276 971,067 691 25"));
        QCOMPARE(f.badge.amount(),QString("268505.66652539"));
        QCOMPARE(f.badge.combinedAmount(),QString("545 476,734 216 64"));

        // Once the same migration confirms, the 14848.33510700 CATH principal
        // moves to PQ and only the 0.07808850 CATH fee reduces the combined sum.
        f.wallet.ready=false;++f.nodeCount;++f.wallet.m_networkBlocks;
        f.nodeTip=f.scan.tip=QString(64,u'f');
        f.strictBalance=qint64(26212265449575LL);
        f.scan.atoms=28335400163239ULL;
        emit f.wallet.syncChanged();f.drain();
        QVERIFY(f.badge.combinedAmount().isEmpty());
        QVERIFY(f.badge.confirmedNativeAmount().isEmpty());
        f.wallet.completeRefresh();f.drain();
        QVERIFY(f.badge.confirmedNativeAmount().isEmpty());
        f.wallet.completeRefresh();f.drain();
        QCOMPARE(f.badge.confirmedNativeAmount(),QString("262 122,654 495 75"));
        QCOMPARE(f.badge.amount(),QString("283354.00163239"));
        QCOMPARE(f.badge.combinedAmount(),QString("545 476,656 128 14"));
        QVERIFY(!f.mock.calls.contains("send_raw_transaction"));
        QVERIFY(!f.mock.calls.contains("relay_tx"));
    }
    void sameHeightReorganizationDuringNativeScanCannotCreateTotal(){
        Fixture f;f.drain();
        f.nodeTip=QString(64,u'f');
        f.wallet.completeRefresh();f.drain();
        QVERIFY(!f.badge.balanceVerified());QVERIFY(!f.badge.confirmed());
        QVERIFY(f.badge.combinedAmount().isEmpty());
        QVERIFY(f.badge.confirmedNativeAmount().isEmpty());
        QCOMPARE(f.badge.lastKnownAmount(),QString("268505.66652539"));
        f.scan.tip=f.nodeTip;f.scan.atoms=100000000;
        f.badge.refresh();f.verify();
        QCOMPARE(f.badge.combinedAmount(),QString("273 764,738 569 97"));
    }
    void changedPolicyAfterNativeScanInvalidatesPair(){
        Fixture f;f.drain();f.policyValid=false;
        f.wallet.completeRefresh();f.drain();
        QVERIFY(!f.badge.balanceVerified());QVERIFY(f.badge.combinedAmount().isEmpty());
        QVERIFY(f.badge.confirmedNativeAmount().isEmpty());
    }
    void heightUpdateKeepsOnlyLabelledPreviousPqAmount(){
        Fixture f;f.verify();
        f.wallet.ready=false;++f.nodeCount;++f.wallet.m_networkBlocks;
        emit f.wallet.syncChanged();f.drain();
        QVERIFY(!f.badge.confirmed());QVERIFY(f.badge.amount().isEmpty());
        QVERIFY(f.badge.combinedAmount().isEmpty());
        QCOMPARE(f.badge.lastKnownAmount(),QString("268505.66652539"));
        f.nodeTip=f.scan.tip=QString(64,u'f');
        f.wallet.completeRefresh();f.drain();
        QCOMPARE(f.wallet.refreshCalls,2);
        QVERIFY(f.badge.combinedAmount().isEmpty());
        f.wallet.completeRefresh();f.drain();
        QVERIFY(f.badge.confirmed());
        QCOMPARE(f.badge.combinedAmount(),QString("542 269,405 095 36"));
    }
    void identityChangesClearPreviousAmountAndLateReplies_data(){
        QTest::addColumn<int>("change");
        QTest::newRow("wallet")<<0;QTest::newRow("owner")<<1;
        QTest::newRow("node")<<2;QTest::newRow("privacy-lock")<<3;
    }
    void identityChangesClearPreviousAmountAndLateReplies(){
        QFETCH(int,change);
        Fixture f;f.verify();
        f.badge.refresh(); // Leave a response queued under the old identity.
        if(change==0){f.wallet.m_address="another-wallet";emit f.wallet.changed();}
        if(change==1){f.setup.ownerKey=QString(64,u'c');emit f.setup.changed();}
        if(change==2){f.wallet.bridge.endpoint=QUrl();emit f.wallet.bridge.routeChanged();}
        if(change==3){f.setup.visible=false;emit f.setup.changed();}
        QVERIFY(!f.badge.confirmed());QVERIFY(f.badge.combinedAmount().isEmpty());
        QVERIFY(f.badge.confirmedNativeAmount().isEmpty());
        QVERIFY(f.badge.lastKnownAmount().isEmpty());
        QVERIFY(f.badge.lastCombinedAmount().isEmpty());
        QVERIFY(f.badge.lastConfirmedNativeAmount().isEmpty());
        QVERIFY(f.badge.lastPairedPqAmount().isEmpty());
        // Do not allow the old async response to repopulate the new identity.
        auto stale=std::move(f.mock.queue.front());f.mock.queue.pop_front();stale();
        QVERIFY(f.badge.lastKnownAmount().isEmpty());
        QVERIFY(f.badge.lastCombinedAmount().isEmpty());
    }
    void expiredProofRetainsOnlyHistoricalDisplay(){
        Fixture f;f.verify();
        f.badge.checkedAt=QDateTime::currentMSecsSinceEpoch()-15001;
        QVERIFY(!f.badge.balanceVerified());QVERIFY(!f.badge.confirmed());
        QVERIFY(f.badge.amount().isEmpty());QVERIFY(f.badge.combinedAmount().isEmpty());
        QVERIFY(f.badge.confirmedNativeAmount().isEmpty());
        QCOMPARE(f.badge.lastKnownAmount(),QString("268505.66652539"));
    }
    void nativeBalanceChangeInvalidatesTotalImmediately(){
        Fixture f;f.verify();f.wallet.m_balance="1";
        QVERIFY(f.badge.confirmed());QVERIFY(f.badge.combinedAmount().isEmpty());
        QVERIFY(f.badge.confirmedNativeAmount().isEmpty());
        f.strictBalance=qint64(100000000);
        f.badge.refresh();f.verify();
        QCOMPARE(f.badge.combinedAmount(),QString("268 506,666 525 39"));
    }
    void busyNativeWalletDefersSingleRefreshWithoutLoop(){
        Fixture f;f.wallet.working=true;f.drain();
        QCOMPARE(f.wallet.refreshCalls,0);QVERIFY(f.badge.combinedAmount().isEmpty());
        f.wallet.working=false;emit f.wallet.changed();emit f.wallet.syncChanged();f.drain();
        QCOMPARE(f.wallet.refreshCalls,1);
        f.wallet.completeRefresh();f.drain();
        QVERIFY(f.badge.confirmed());
        f.badge.refresh();f.drain();f.badge.refresh();f.drain();
        QCOMPARE(f.wallet.refreshCalls,1);QCOMPARE(f.scan.calls,1);
        QVERIFY(f.badge.confirmed());
    }
    void paymentReviewOrSigningDefersNativeRefresh_data(){
        QTest::addColumn<int>("operation");
        QTest::newRow("migration-or-pq-payment")<<0;
        QTest::newRow("native-payment-review")<<1;
        QTest::newRow("pq-staking")<<2;
    }
    void paymentReviewOrSigningDefersNativeRefresh(){
        QFETCH(int,operation);
        Fixture f;
        if(operation==0)f.operationBusy=true;
        if(operation==1)f.wallet.pending={{"id","reviewed-payment"}};
        if(operation==2)f.wallet.stakeOperation=true;
        f.drain();
        QVERIFY(!f.wallet.busy()); // A controller-owned operation still blocks the badge.
        QCOMPARE(f.wallet.refreshCalls,0);
        QCOMPARE(f.mock.calls.count("get_balance"),0);
        QVERIFY(f.badge.combinedAmount().isEmpty());
        f.operationBusy=false;f.wallet.pending={};f.wallet.stakeOperation=false;
        f.badge.requestNativeRefresh();f.wallet.completeRefresh();f.drain();
        QCOMPARE(f.wallet.refreshCalls,1);
        QCOMPARE(f.mock.calls.count("get_balance"),1);
        QVERIFY(f.badge.confirmed());
    }
    void operationStartingDuringNativeRefreshDefersStrictBalanceRead(){
        Fixture f;f.drain();
        QCOMPARE(f.wallet.refreshCalls,1);
        f.operationBusy=true;f.wallet.completeRefresh();f.drain();
        QCOMPARE(f.mock.calls.count("get_balance"),0);
        QVERIFY(f.badge.combinedAmount().isEmpty());
        f.operationBusy=false;f.badge.requestNativeRefresh();f.drain();
        QCOMPARE(f.wallet.refreshCalls,1);
        QCOMPARE(f.mock.calls.count("get_balance"),1);
        QVERIFY(f.badge.confirmed());
    }
    void operationStartingDuringStrictReadDiscardsThatRead(){
        Fixture f;f.drain();f.wallet.completeRefresh();
        QCoreApplication::processEvents(); // Queue the strict native RPC reply.
        QCOMPARE(f.mock.calls.count("get_balance"),1);
        f.operationBusy=true;f.drain();
        QVERIFY(!f.badge.balanceVerified());QVERIFY(f.badge.combinedAmount().isEmpty());
        f.operationBusy=false;f.badge.requestNativeRefresh();f.drain();
        QCOMPARE(f.wallet.refreshCalls,1);
        QCOMPARE(f.mock.calls.count("get_balance"),2);
        QVERIFY(f.badge.confirmed());
    }
};
QTEST_GUILESS_MAIN(PqStatusProof)
#include "main.moc"
