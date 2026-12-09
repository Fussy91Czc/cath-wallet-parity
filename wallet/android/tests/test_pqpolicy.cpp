#include "pqpolicy.h"
#include <QtTest/QTest>
class PolicyTest final:public QObject {
    Q_OBJECT
private slots:
    void schedule() {
        QJsonObject good{{"status","OK"},{"untrusted",false},{"schema_version",2},
          {"genesis",QString::fromLatin1(cath_mainnet::genesis)},{"amounts_public",true},
          {"pq_spend_active",true},{"migration_active",true},{"pq_change_active",true},
          {"migration_activation_height",qint64(cath_mainnet::pq_migration_height)},
          {"pq_change_activation_height",qint64(cath_mainnet::pq_change_height)},
          {"next_block_height",qint64(cath_mainnet::pq_change_height)}};
        if (cath_mainnet::pq_migration_height == 0 || cath_mainnet::pq_change_height == 0) {
            for (const qint64 height : {qint64(0),qint64(4356),qint64(10000),qint64(11000),qint64(100000)}) {
                good["next_block_height"]=height;
                QVERIFY(!cath_pq_policy::active(good));
                auto spoof=good;
                spoof["migration_activation_height"]=height;
                spoof["pq_change_activation_height"]=height;
                QVERIFY(!cath_pq_policy::active(spoof));
                spoof["pq_stake_active"]=true;
                spoof["pq_stake_activation_height"]=height;
                QVERIFY(!cath_pq_policy::stakeActive(spoof));
            }
            return;
        }
        QVERIFY(cath_pq_policy::active(good));
        auto stake=good;
        stake["next_block_height"]=qint64(cath_mainnet::pq_stake_height);
        stake["pq_stake_activation_height"]=qint64(cath_mainnet::pq_stake_height);
        stake["pq_stake_active"]=true;
        QVERIFY(cath_pq_policy::stakeActive(stake));
        stake["pq_stake_active"]=false;QVERIFY(!cath_pq_policy::stakeActive(stake));
        stake["pq_stake_active"]=true;stake["pq_stake_activation_height"]=0;QVERIFY(!cath_pq_policy::stakeActive(stake));
        auto bad=good;
        bad["next_block_height"]=qint64(cath_mainnet::pq_change_height)-1;QVERIFY(!cath_pq_policy::active(bad));
        for(const QString key:{"pq_spend_active","migration_active","pq_change_active","amounts_public"}) {
            bad=good;bad[key]=false;QVERIFY(!cath_pq_policy::active(bad));
            bad=good;bad[key]="true";QVERIFY(!cath_pq_policy::active(bad));
        }
        bad=good;bad["schema_version"]=1;QVERIFY(!cath_pq_policy::active(bad));
        bad=good;bad["migration_activation_height"]=0;QVERIFY(!cath_pq_policy::active(bad));
        bad=good;bad["pq_change_activation_height"]=205;QVERIFY(!cath_pq_policy::active(bad));
        bad=good;bad["genesis"]=QString(64,'a');QVERIFY(!cath_pq_policy::active(bad));
        bad=good;bad["untrusted"]=true;QVERIFY(!cath_pq_policy::active(bad));
        bad=good;bad.remove("untrusted");QVERIFY(!cath_pq_policy::active(bad));
        bad=good;bad["next_block_height"]="11000";QVERIFY(!cath_pq_policy::active(bad));
        for(const QString key:{"next_block_height","migration_activation_height","pq_change_activation_height"}) {
            for(const QJsonValue invalid:{QJsonValue(-1),QJsonValue(-0.5),QJsonValue(5000.5),QJsonValue("11000"),QJsonValue(true),QJsonValue()}) {
                bad=good;bad[key]=invalid;QVERIFY(!cath_pq_policy::active(bad));
            }
            bad=good;bad.remove(key);QVERIFY(!cath_pq_policy::active(bad));
        }

    }
};
QTEST_GUILESS_MAIN(PolicyTest)
#include "test_pqpolicy.moc"
