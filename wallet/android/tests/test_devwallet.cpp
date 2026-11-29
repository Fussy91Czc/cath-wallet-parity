#include "../devwallet.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>

namespace {
QString fixture()
{
    return QStringLiteral("ctd1n2e6abyblcksp4vp7pxntipohyhr2ahq3nbjfbxjf7xwefdy26qaa2431dbd");
}

void serve(QTcpServer &server, QByteArray body, int status = 200)
{
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&server, body, status] {
        auto *socket = server.nextPendingConnection();
        QObject::connect(socket, &QTcpSocket::readyRead, socket, [socket, body, status] {
            if (!socket->peek(socket->bytesAvailable()).contains("\r\n\r\n"))
                return;
            socket->readAll();
            socket->write("HTTP/1.1 " + QByteArray::number(status) +
                          " Test\r\nConnection: close\r\nContent-Type: application/json\r\n"
                          "Location: https://invalid.invalid\r\nContent-Length: " +
                          QByteArray::number(body.size()) + "\r\n\r\n" + body);
            socket->disconnectFromHost();
        });
    });
}

QByteArray fixtureJson()
{
    QFile file(QStringLiteral(":/qt/qml/CathWallet/assets/payment-demo.json"));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}
}

class DevWalletTest : public QObject {
    Q_OBJECT

private slots:
    void ownAddressAndEncryptedPersistence()
    {
        QVERIFY(DevWallet::validAddress(fixture()));
        QVERIFY(!DevWallet::validAddress(fixture().chopped(1) + "0"));
        QTemporaryDir folder;
        const auto path = folder.filePath("dev-key.json");
        DevWallet wallet(path);
        const QString secret = "test account passphrase";
        QVERIFY(!wallet.createKey("short").isEmpty());
        QVERIFY(!wallet.hasKey());
        QVERIFY(wallet.createKey(secret).isEmpty());
        const auto address = wallet.address();
        QVERIFY(DevWallet::validAddress(address));
        QVERIFY(wallet.hasKey());
        QFile stored(path);
        QVERIFY(stored.open(QIODevice::ReadOnly));
        const auto saved = stored.readAll();
        stored.close();
        QVERIFY(!saved.contains(secret.toUtf8()));
        QCOMPARE(QJsonDocument::fromJson(saved).object().size(), 6);
        QVERIFY(!wallet.createKey("a second test passphrase").isEmpty());

        DevWallet reopened(path);
        QVERIFY(reopened.hasKey());
        QVERIFY(reopened.address().isEmpty());
        QVERIFY(!reopened.unlock("incorrect test phrase").isEmpty());
        QVERIFY(reopened.address().isEmpty());
        QVERIFY(reopened.unlock(secret).isEmpty());
        QCOMPARE(reopened.address(), address);

        auto data = QJsonDocument::fromJson(saved).object();
        data["address"] = fixture();
        QVERIFY(stored.open(QIODevice::WriteOnly | QIODevice::Truncate));
        stored.write(QJsonDocument(data).toJson());
        stored.close();
        DevWallet tampered(path);
        QVERIFY(!tampered.unlock(secret).isEmpty());
        QVERIFY(tampered.address().isEmpty());
    }

    void bundledViewAndNumericPrecision()
    {
        DevWallet wallet("unused-key.json");
        wallet.demo();
        QVERIFY(wallet.error().isEmpty());
        QVERIFY(wallet.view().value("demo").toBool());
        QCOMPARE(wallet.view().value("spendable").toString(), QStringLiteral("11,2499"));
        QCOMPARE(wallet.view().value("history").toList().size(), 2);
    }

    void networkValidation()
    {
        QTcpServer valid;
        QVERIFY(valid.listen(QHostAddress::LocalHost));
        const auto body = fixtureJson();
        QVERIFY(!body.isEmpty());
        serve(valid, body);
        const auto endpoint = "http://127.0.0.1:" + QString::number(valid.serverPort());
        DevWallet wallet("unused-key.json");
        wallet.refresh(endpoint, fixture());
        QTRY_VERIFY(!wallet.busy());
        QVERIFY2(wallet.error().isEmpty(), qPrintable(wallet.error()));
        QCOMPARE(wallet.view().value("address").toString(), fixture());
        QVERIFY(!wallet.view().value("demo").toBool());

        auto wrong = QJsonDocument::fromJson(body).object();
        wrong["chain_id"] = QString(64, '0');
        QTcpServer wrongChain;
        QVERIFY(wrongChain.listen(QHostAddress::LocalHost));
        serve(wrongChain, QJsonDocument(wrong).toJson());
        wallet.refresh("http://127.0.0.1:" + QString::number(wrongChain.serverPort()), fixture());
        QTRY_VERIFY(!wallet.busy());
        QVERIFY(wallet.view().isEmpty());
        QVERIFY(!wallet.error().isEmpty());

        QTcpServer redirect;
        QVERIFY(redirect.listen(QHostAddress::LocalHost));
        serve(redirect, body, 302);
        wallet.refresh("http://127.0.0.1:" + QString::number(redirect.serverPort()), fixture());
        QTRY_VERIFY(!wallet.busy());
        QVERIFY(wallet.view().isEmpty());
        wallet.refresh("http://example.org", fixture());
        QVERIFY(!wallet.busy());
        QVERIFY(!wallet.error().isEmpty());
    }

    void liveDevnetIfConfigured()
    {
        const auto endpoint = qEnvironmentVariable("CATH_WALLET_TEST_ENDPOINT");
        if (endpoint.isEmpty())
            QSKIP("Live HTP peer was not configured for this run");
        DevWallet wallet("unused-key.json");
        wallet.refresh(endpoint, fixture());
        QTRY_VERIFY(!wallet.busy());
        QVERIFY2(wallet.error().isEmpty(), qPrintable(wallet.error()));
        QCOMPARE(wallet.view().value("height").toString(), QStringLiteral("18"));
        QCOMPARE(wallet.view().value("spendable").toString(), QStringLiteral("11,2499"));
        QCOMPARE(wallet.view().value("history").toList().size(), 2);
    }
};

QTEST_GUILESS_MAIN(DevWalletTest)
#include "test_devwallet.moc"
