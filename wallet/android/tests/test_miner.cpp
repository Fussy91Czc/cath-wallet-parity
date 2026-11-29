#include "../cathnetwork.h"
#include "../embedded_miner.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>

class MinerTest : public QObject {
    Q_OBJECT
private slots:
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
