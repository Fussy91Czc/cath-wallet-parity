#include "pqmigrationscan.h"
#include <QtTest/QTest>
#include <QJsonArray>
#include <QJsonDocument>

class ScanTest final:public QObject {
    Q_OBJECT
private slots:
    void suffix_data() {
        QTest::addColumn<QString>("fault");
        for(const QString name:{"ok","not-active","foreign-genesis","orphan-anchor","broken-anchor","changed-tip"})
            QTest::newRow(name.toLatin1().constData())<<name;
    }
    void suffix() {
        QFETCH(QString,fault);
        const QString genesis(64,'1'),anchor(64,'2'),tip(64,'3'),owner(64,'4'),other(64,'5'),mint(64,'6');
        const qint64 first=11000,last=fault=="not-active"?10999:11000;
        const QJsonObject miner{{"version",2},{"unlock_time",last+60},
            {"vin",QJsonArray{QJsonObject{}}},{"vout",QJsonArray{QJsonObject{{"target",QJsonObject{{"key",other}}},{"amount",5}}}}};
        const auto text=[](QJsonObject o){return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));};
        int tips=0,blocks=0,headers=0;bool finished=false,accepted=false;quint64 total=1;
        auto post=[&](const QString &route,const QJsonObject &req,cath_pq_scan::Answer next){
            QCOMPARE(route,QStringLiteral("json_rpc"));auto method=req["method"].toString();
            auto n=req["params"].toObject()["height"].toInteger(-1);
            QJsonObject out{{"status","OK"},{"untrusted",false}};
            if(method=="get_last_block_header"){
                ++tips;out["block_header"]=QJsonObject{{"height",last},{"hash",tips==2&&fault=="changed-tip"?other:tip},{"orphan_status",false}};
            }else if(method=="get_block_header_by_height"){
                ++headers;QVERIFY(n==0||n==first-1);
                out["block_header"]=QJsonObject{{"height",n},{"hash",n==0?(fault=="foreign-genesis"?other:genesis):anchor},
                    {"orphan_status",n>0&&fault=="orphan-anchor"}};
            }else{
                QCOMPARE(method,QStringLiteral("get_block"));QCOMPARE(n,first);++blocks;
                out["block_header"]=QJsonObject{{"height",n},{"hash",tip},{"prev_hash",fault=="broken-anchor"?other:anchor},{"orphan_status",false}};
                out["miner_tx_hash"]=mint;out["json"]=text({{"miner_tx",miner},{"tx_hashes",QJsonArray{}}});
            }
            next({{"result",out}});
        };
        cath_pq_scan::run(owner,genesis,post,[&](bool ok,quint64 balance,quint64,QString){finished=true;accepted=ok;total=balance;},first);
        QVERIFY(finished);QCOMPARE(accepted,fault=="ok"||fault=="not-active");QCOMPARE(total,quint64(0));
        if(fault=="not-active"){QCOMPARE(blocks,0);QCOMPARE(headers,1);}
        if(fault=="ok"){QCOMPARE(blocks,1);QCOMPARE(headers,2);}
    }
    void scan_data() {
        QTest::addColumn<QString>("fault");
        for(const QString name:{"ok","changed-tip","orphan","missing-tx","foreign-genesis","broken-link","unsupported","truncated-lock"})
            QTest::newRow(name.toLatin1().constData())<<name;
    }
    void scan() {
        QFETCH(QString,fault);
        const QString genesis(64,u'1'),tip(64,u'2'),owner(64,u'3'),receiver(64,u'4');
        const QString funding(64,u'5'),spend(64,u'6'),miner0(64,u'7'),miner1(64,u'8'),zero(64,u'0');
        auto fixed=[](QString owner,qint64 amount){return QJsonObject{{"target",QJsonObject{{"scripthash",owner}}},{"amount",amount}};};
        QJsonObject miner{{"version",2},{"unlock_time",100},{"vin",QJsonArray{QJsonObject{}}},{"vout",QJsonArray{fixed(owner,3)}}};
        auto lock=QByteArray::fromHex((genesis+owner).toLatin1());lock+=QByteArray::fromHex("c800000000000000");
        if(fault=="truncated-lock")lock.chop(1);
        QJsonObject migration{{"version",5},{"unlock_time",0},{"vin",QJsonArray{QJsonObject{}}},
            {"vout",QJsonArray{QJsonObject{{"amount",0},{"target",QJsonObject{{"script",QJsonObject{{"script",QString::fromLatin1(lock.toHex())}}}}}}}}};
        QJsonObject payment{{"version",fault=="unsupported"?7:6},{"unlock_time",0},
            {"vin",QJsonArray{QJsonObject{{"script",QJsonObject{{"prev",funding},{"prevout",0}}}}}},
            {"vout",QJsonArray{fixed(receiver,130),fixed(owner,60)}}};
        auto json=[](const QJsonObject &o){return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));};
        int tips=0;bool ran=false;bool result=false;quint64 total=0,available=0;
        auto post=[&](const QString &route,const QJsonObject &req,cath_pq_scan::Answer next) {
            QVERIFY(!json(req).contains(owner));
            QJsonObject r{{"status","OK"}};
            if(route=="json_rpc") {
                const auto method=req["method"].toString();
                if(method=="get_last_block_header") {
                    ++tips; r["block_header"]=QJsonObject{{"height",1},{"hash",fault=="changed-tip"&&tips==2?zero:tip},{"orphan_status",false}};
                }else{
                    QCOMPARE(method,QStringLiteral("get_block"));auto h=req["params"].toObject()["height"].toInt(-1);
                    r["block_header"]=QJsonObject{{"height",h},{"hash",h==0?(fault=="foreign-genesis"?zero:genesis):tip},
                        {"prev_hash",h==0?zero:(fault=="broken-link"?zero:genesis)},{"orphan_status",fault=="orphan"&&h==1}};
                    r["miner_tx_hash"]=h==0?miner0:miner1;
                    r["json"]=json({{"miner_tx",miner},{"tx_hashes",h==0?QJsonArray{}:QJsonArray{funding,spend}}});
                }
                next({{"result",r}});
            }else{
                QCOMPARE(route,QStringLiteral("get_transactions"));QJsonArray entries;
                for(QString id:{spend,funding})if(fault!="missing-tx"||id!=funding)
                    entries.append(QJsonObject{{"tx_hash",id},{"block_height",1},{"in_pool",false},{"as_json",json(id==spend?payment:migration)}});
                r["txs"]=entries;next(r);
            }
        };
        cath_pq_scan::run(owner,genesis,post,[&](bool a,quint64 t,quint64 unlocked,QString){
            ran=true;result=a;total=t;available=unlocked;
        });
        QVERIFY(ran);QCOMPARE(result,fault=="ok");QCOMPARE(total,fault=="ok"?66u:0u);QCOMPARE(available,fault=="ok"?60u:0u);
    }
};
QTEST_GUILESS_MAIN(ScanTest)
#include "test_pqmigrationscan.moc"
