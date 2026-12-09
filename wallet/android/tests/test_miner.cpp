#include "../cathnetwork.h"
#include "../embedded_miner.h"
#include "../classicwork.h"
#include "../randomx_policy.h"
#include <QJsonArray>

#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>

class MinerTest : public QObject {
    Q_OBJECT
private slots:
    void classicProofs() {
        QByteArray header(80,Qt::Uninitialized);for(int i=0;i<80;++i)header[i]=char(i);
        unsigned char out[32];
        QVERIFY(cath_classic::hash(cath_classic::Algorithm::Sha256d,header,out));
        QCOMPARE(QByteArray(reinterpret_cast<const char*>(out),32).toHex(),QByteArray("852c98044fb00507122ff63bda7b529566348fc204f72b00dff1afd7b40501e4"));
        QVERIFY(cath_classic::hash(cath_classic::Algorithm::Scrypt,header,out));
        QCOMPARE(QByteArray(reinterpret_cast<const char*>(out),32).toHex(),QByteArray("bc540a1a801df96e493005c71e010e2d387607fbf0fec416fd3c2645aa1ba9d2"));
    }
    void sha256dMidstate() {
        cath_classic::Sha256dWork midstate;
        unsigned char reference[32], optimized[32];
        QVERIFY(!midstate.hash(0, optimized));
        QVERIFY(!midstate.prepare(QByteArray(79, '\0')));
        for (int job=0; job<4; ++job) {
            QByteArray header(80, Qt::Uninitialized);
            for (int i=0; i<80; ++i) header[i] = char((i * (11 + job) + job * 7) & 255);
            QVERIFY(midstate.prepare(header));
            const quint32 testNonces[] = {0, 1, 0x01000000u, 0x01020304u, 0x80000000u, 0xffffffffu};
            for (auto nonce : testNonces) {
                qToLittleEndian(nonce, header.data()+76);
                QVERIFY(cath_classic::hash(cath_classic::Algorithm::Sha256d,header,reference));
                QVERIFY(midstate.hash(nonce, optimized));
                QCOMPARE(QByteArray(reinterpret_cast<char *>(optimized),32),
                         QByteArray(reinterpret_cast<char *>(reference),32));
            }
        }
        QVERIFY(!midstate.prepare(QByteArray()));
        QVERIFY(!midstate.hash(0, optimized));
    }
    void classicMemoryDoesNotUseRandomXReserve() {
        using namespace mobile_rx;
        const DeviceState nearReserve{6144 * MiB, 700 * MiB, 170 * MiB, false, 0};
        QVERIFY(pressure(nearReserve));
        QVERIFY(!classicPressure(nearReserve));
        auto osLow = nearReserve;
        osLow.lowMemory = true;
        QVERIFY(classicPressure(osLow));
        auto atThreshold = nearReserve;
        atThreshold.available = atThreshold.threshold;
        QVERIFY(classicPressure(atThreshold));
        QVERIFY(pressure(DeviceState{}));
        QVERIFY(!classicPressure(DeviceState{}));
    }
    void classicShare_data(){
        QTest::addColumn<int>("lane");QTest::addColumn<QString>("mode");
        QTest::newRow("sha pool")<<0<<QString("x"); QTest::newRow("sha solo")<<0<<QString("solo");
        QTest::newRow("scrypt pool")<<1<<QString("x"); QTest::newRow("scrypt solo")<<1<<QString("solo");
    }
    void classicShare(){
        QFETCH(int,lane);QFETCH(QString,mode);
        QTcpServer pool;QVERIFY(pool.listen(QHostAddress::LocalHost)); EmbeddedMiner miner;
        QSignalSpy stats(&miner,&EmbeddedMiner::stats);
        auto algo=static_cast<cath_classic::Algorithm>(lane);
        QVERIFY(miner.start("127.0.0.1",pool.serverPort(),"qa.mobile",mode,1,10,0,algo));
        QTRY_VERIFY(pool.hasPendingConnections());auto *client=pool.nextPendingConnection();
        auto reply=[&](QJsonObject obj){client->write(QJsonDocument(obj).toJson(QJsonDocument::Compact)+'\n');};
        auto line=[&]{return QJsonDocument::fromJson(client->readLine()).object();};
        QTRY_VERIFY(client->canReadLine());QCOMPARE(line()["method"].toString(),"mining.subscribe");
        reply({{"id",1},{"result",QJsonArray{QJsonArray{},"01020304",4}}});
        QTRY_VERIFY(client->canReadLine());const auto auth=line();QCOMPARE(auth["method"].toString(),"mining.authorize");QCOMPARE(auth["params"].toArray()[1].toString(),mode);
        reply({{"id",2},{"result",true}});
        const QString parent=QString("aabbccdd").repeated(8);
        for(int i=0;i<2;++i){
            const double diff=std::ldexp(1.0,lane==0?-20:-12)*(1+i);
            const QString job=QString::number(i+1);
            const QJsonArray params={job,parent,"0102","04",QJsonArray{},"20000001","1effffff","6a123456",true};
            reply({{"method","mining.set_difficulty"},{"params",QJsonArray{diff}}});
            reply({{"method","mining.notify"},{"params",params}});
            bool matched=false;
            QTRY_VERIFY_WITH_TIMEOUT(([&]{
                while(client->canReadLine()){
                    const auto m=line();const auto values=m["params"].toArray();
                    if (values.at(1).toString() != job) {
                        // A real Stratum server answers requests from the preceding job as well.
                        reply({{"id", m["id"]}, {"error", QJsonArray{21, "stale job", QJsonValue()}}});
                        continue;
                    }
                    cath_classic::Work proof;
                    if(m["method"]!="mining.submit" || values[0].toString()!="qa.mobile" || values[3].toString()!="6a123456" ||
                       !cath_classic::makeWork(params,QByteArray::fromHex("01020304"),QByteArray::fromHex(values[2].toString().toLatin1()),cath_classic::shareTarget(algo,diff),proof))return false;
                    if(proof.header.mid(4,4)!=QByteArray::fromHex("ddccbbaa"))return false;
                    qToLittleEndian(values[4].toString().toUInt(nullptr,16),proof.header.data()+76);
                    unsigned char out[32];if(!cath_classic::hash(algo,proof.header,out)||!cath_classic::meetsTarget(out,proof.target))return false;
                    reply({{"id",m["id"]},{"result",true}});matched=true;return true;
                }return matched;
            })(),8000);
            QTRY_VERIFY(!stats.isEmpty() && stats.last().at(1).toInt()>=i+1);
        }
        miner.stop();
    }
    void randomXShare_data() {
        QTest::addColumn<QString>("mode");
        QTest::newRow("shared") << QStringLiteral("x");
        QTest::newRow("solo") << QStringLiteral("solo");
    }

    void randomXShare() {
        QFETCH(QString, mode);
        QTcpServer pool;
        QVERIFY(pool.listen(QHostAddress::LocalHost));
        EmbeddedMiner miner;
        QSignalSpy stats(&miner, &EmbeddedMiner::stats);
        QVERIFY(miner.start("127.0.0.1", pool.serverPort(), "synthetic-worker", mode, 1, 10));
        QTRY_VERIFY(pool.hasPendingConnections());
        auto *client = pool.nextPendingConnection();
        QTRY_VERIFY(client->canReadLine());
        const auto login = QJsonDocument::fromJson(client->readLine()).object();
        QCOMPARE(login["method"].toString(), QStringLiteral("login"));
        QCOMPARE(login["params"].toObject()["pass"].toString(), mode);
        const auto reply = [client](QJsonObject message) {
            client->write(QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n');
        };
        const QJsonObject job{{"blob", QString(160, '0')}, {"seed_hash", cath_mainnet::genesis},
                              {"target", "ffffffffffffffff"}, {"job_id", "fixture"}, {"height", 1}};
        reply({{"id", 1}, {"result", QJsonObject{{"id", "test-session"}, {"job", job}}}});
        QTRY_VERIFY_WITH_TIMEOUT(client->canReadLine(), 25000);
        const auto share = QJsonDocument::fromJson(client->readLine()).object();
        QCOMPARE(share["method"].toString(), QStringLiteral("submit"));
        const QJsonObject params = share["params"].toObject();
        QCOMPARE(params["job_id"].toString(), QStringLiteral("fixture"));
        QVERIFY(QRegularExpression("^[0-9a-f]{8}$").match(params["nonce"].toString()).hasMatch());
        QVERIFY(QRegularExpression("^[0-9a-f]{64}$").match(params["result"].toString()).hasMatch());
        reply({{"id", share["id"]}, {"result", QJsonObject{{"status", "OK"}}}});
        QTRY_VERIFY(!stats.isEmpty() && stats.last().at(1).toInt() == 1);
        miner.stop();
    }
};

QTEST_GUILESS_MAIN(MinerTest)
#include "test_miner.moc"
