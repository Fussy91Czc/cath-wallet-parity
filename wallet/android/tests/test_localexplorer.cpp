#include "localexplorer.h"

#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>
#include <functional>

namespace {
const auto kHash = QString(64, 'a');
const auto kOther = QString(64, 'b');

class Fixture : public QTcpServer {
public:
    Fixture()
    {
        connect(this, &QTcpServer::newConnection, this, [this] {
            auto *socket = nextPendingConnection();
            if (!socket) return;
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, this, [this, socket, buf = QByteArray{}]() mutable {
                buf += socket->readAll();
                const int split = buf.indexOf("\r\n\r\n");
                if (split < 0 || !buf.endsWith('}')) return;
                ++requests;
                const auto header = buf.left(split);
                path = header.split(' ').value(1);
                request = QJsonDocument::fromJson(buf.mid(split + 4)).object();
                const QByteArray response = body ? body() : QByteArray();
                if (defer) return;
                socket->write("HTTP/1.1 " + status + "\r\nConnection: close\r\nContent-Type: application/json\r\n"
                              + extra + "Content-Length: " + QByteArray::number(response.size()) + "\r\n\r\n" + response);
                socket->disconnectFromHost();
            });
        });
    }
    QString endpoint() const { return QStringLiteral("http://127.0.0.1:%1").arg(serverPort()); }
    QByteArray path, extra;
    QByteArray status = "200 OK";
    QJsonObject request;
    std::function<QByteArray()> body;
    bool defer = false;
    int requests = 0;
};

QByteArray block(const QString &hash = kHash, int height = 37, const char *id = "local-explorer")
{
    const QJsonObject header{{"height", height}, {"hash", hash}, {"timestamp", 12345678}, {"num_txes", 2}, {"orphan_status", false}};
    return QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", id}, {"result", QJsonObject{{"status", "OK"}, {"block_header", header}}}})
        .toJson(QJsonDocument::Compact);
}

QByteArray tx(const QString &hash, bool pending)
{
    const QJsonObject row{{"tx_hash", hash}, {"block_height", pending ? -1 : 38}, {"in_pool", pending}, {"as_hex", "never exposed"}};
    return QJsonDocument(QJsonObject{{"status", "OK"}, {"txs", QJsonArray{row}}}).toJson(QJsonDocument::Compact);
}
}

class NodeDisplay : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool ready READ ready CONSTANT)
public:
    bool ready() const { return true; }
};

class ExplorerTest : public QObject {
    Q_OBJECT
private slots:
    void verifiedLoopbackOnly()
    {
        LocalExplorer explorer;
        for (const auto *bad : {"http://localhost:9000", "https://127.0.0.1:42", "http://127.0.0.2:42",
                                "http://127.0.0.1:70000", "http://127.0.0.1:00042", "http://127.0.0.1:2/",
                                "http://user@127.0.0.1:42", "http://127.0.0.1:42?x=1", "http://192.0.2.1:90", ""}) {
            explorer.setVerifiedEndpoint(QString::fromLatin1(bad));
            QVERIFY(!explorer.available());
            explorer.latest();
            QVERIFY(!explorer.error().isEmpty());
            QVERIFY(!explorer.busy());
        }
    }

    void blockLookups()
    {
        Fixture f;
        QVERIFY(f.listen(QHostAddress::LocalHost));
        f.body = [] { return block(); };
        LocalExplorer e;
        e.setVerifiedEndpoint(f.endpoint());
        e.latest();
        QTRY_VERIFY(!e.busy());
        QCOMPARE(f.path, "/json_rpc");
        QCOMPARE(f.request.value("method").toString(), "get_last_block_header");
        QCOMPARE(e.result().value("hash").toString(), kHash);
        e.findHeight("37");
        QTRY_VERIFY(!e.busy());
        QCOMPARE(f.request.value("method").toString(), "get_block_header_by_height");
        QCOMPARE(f.request.value("params").toObject().value("height").toInt(), 37);
        QCOMPARE(e.result().value("height").toInt(), 37);
        e.findBlock(kHash.toUpper());
        QTRY_VERIFY(!e.busy());
        QCOMPARE(f.request.value("method").toString(), "get_block_header_by_hash");
        QCOMPARE(f.request.value("params").toObject().value("hash").toString(), kHash);
        QVERIFY(!e.result().isEmpty());
        e.findBlock(kOther);
        QTRY_VERIFY(!e.busy());
        QVERIFY(e.result().isEmpty());
        QVERIFY(!e.error().isEmpty());
        f.body = [] { return block(kHash, 37, "stale-id"); };
        e.latest();
        QTRY_VERIFY(!e.busy());
        QVERIFY(e.result().isEmpty());
    }

    void transactionLookups()
    {
        Fixture f;
        QVERIFY(f.listen(QHostAddress::LocalHost));
        LocalExplorer e;
        e.setVerifiedEndpoint(f.endpoint());
        f.body = [] { return tx(kHash, false); };
        e.findTransaction(kHash);
        QTRY_VERIFY(!e.busy());
        QCOMPARE(f.path, "/get_transactions");
        QCOMPARE(f.request.value("txs_hashes").toArray().at(0).toString(), kHash);
        QVERIFY(f.request.value("prune").toBool());
        QVERIFY(!f.request.value("decode_as_json").toBool(true));
        QCOMPARE(e.result().value("height").toInt(), 38);
        QVERIFY(!e.result().contains("as_hex"));
        f.body = [] { return tx(kHash, true); };
        e.findTransaction(kHash);
        QTRY_VERIFY(!e.busy());
        QVERIFY(e.result().value("pending").toBool());
        QVERIFY(!e.result().contains("height"));
        e.findTransaction(kOther);
        QTRY_VERIFY(!e.busy());
        QVERIFY(e.result().isEmpty());
    }

    void invalidInputAndEndpointRevocation()
    {
        Fixture f;
        QVERIFY(f.listen(QHostAddress::LocalHost));
        LocalExplorer e;
        e.setVerifiedEndpoint(f.endpoint());
        e.findHeight("-1");
        QVERIFY(!e.error().isEmpty());
        e.findBlock(QString(64, 'z'));
        QVERIFY(!e.error().isEmpty());
        e.findTransaction(QString(100000, 'a'));
        QVERIFY(!e.error().isEmpty());
        QCOMPARE(f.requests, 0);
        f.defer = true;
        e.latest();
        QTRY_COMPARE(f.requests, 1);
        e.setVerifiedEndpoint({});
        QVERIFY(!e.available());
        QVERIFY(!e.busy());
        QVERIFY(e.result().isEmpty());
        QVERIFY(e.error().isEmpty());
    }

    void noRedirectsAndBoundedResponse()
    {
        Fixture f, redirect;
        QVERIFY(f.listen(QHostAddress::LocalHost));
        QVERIFY(redirect.listen(QHostAddress::LocalHost));
        LocalExplorer e;
        e.setVerifiedEndpoint(f.endpoint());
        f.extra = "Location: " + redirect.endpoint().toLatin1() + "/new\r\n";
        f.status = "307 Temporary Redirect";
        e.latest();
        QTRY_VERIFY(!e.busy());
        QCOMPARE(redirect.requests, 0);
        QVERIFY(!e.error().isEmpty());
        QVERIFY(e.result().isEmpty());
        f.status = "200 OK";
        f.extra.clear();
        f.body = [] { return QByteArray(1024 * 1024 + 128, 'x'); };
        e.latest();
        QTRY_VERIFY(!e.busy());
        QVERIFY(!e.error().isEmpty());
        QVERIFY(e.result().isEmpty());
    }

    void visualLookup()
    {
        Fixture f;
        QVERIFY(f.listen(QHostAddress::LocalHost));
        f.body = [] { return block(); };
        NodeDisplay node;
        LocalExplorer e;
        e.setVerifiedEndpoint(f.endpoint());
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("localExplorer", &e);
        engine.rootContext()->setContextProperty("cathNodeHost", &node);
        QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(CATH_EXPLORER_QML)));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        std::unique_ptr<QObject> panel(component.create());
        QVERIFY(panel);
        auto *open = panel->findChild<QObject *>("openLocalExplorer");
        auto *latest = panel->findChild<QObject *>("localExplorerLatest");
        auto *result = panel->findChild<QObject *>("localExplorerResult");
        QVERIFY(open && latest && result);
        QVERIFY(QMetaObject::invokeMethod(open, "clicked"));
        QVERIFY(QMetaObject::invokeMethod(latest, "clicked"));
        QTRY_VERIFY(result->property("text").toString().contains(kHash));
        QVERIFY(result->property("text").toString().contains("37"));
        QVERIFY(QMetaObject::invokeMethod(open, "clicked"));
        QTRY_VERIFY(e.result().isEmpty());
    }

    void nativeFixture()
    {
        const auto endpoint = qEnvironmentVariable("CATH_EXPLORER_NATIVE_QA_ENDPOINT");
        const auto expected = qEnvironmentVariable("CATH_EXPLORER_NATIVE_QA_GENESIS");
        const auto minerTx = qEnvironmentVariable("CATH_EXPLORER_NATIVE_QA_COINBASE");
        if (endpoint.isEmpty() || expected.isEmpty() || minerTx.isEmpty()) QSKIP("No disposable native LAB2 daemon declared");
        LocalExplorer e;
        e.setVerifiedEndpoint(endpoint);
        QVERIFY(e.available());
        e.latest();
        QTRY_VERIFY(!e.busy());
        QCOMPARE(e.result().value("hash").toString(), expected);
        e.findHeight("0");
        QTRY_VERIFY(!e.busy());
        QCOMPARE(e.result().value("hash").toString(), expected);
        e.findBlock(expected);
        QTRY_VERIFY(!e.busy());
        QCOMPARE(e.result().value("height").toInt(), 0);
        e.findTransaction(minerTx);
        QTRY_VERIFY(!e.busy());
        QCOMPARE(e.result().value("hash").toString(), minerTx);
        QCOMPARE(e.result().value("height").toInt(), 0);
        QVERIFY(!e.result().value("pending").toBool());
    }

    void stalledBodyTimesOut()
    {
        Fixture f;
        QVERIFY(f.listen(QHostAddress::LocalHost));
        f.defer = true;
        LocalExplorer e;
        e.setVerifiedEndpoint(f.endpoint());
        e.latest();
        QTRY_VERIFY_WITH_TIMEOUT(!e.busy(), 6500);
        QVERIFY(!e.error().isEmpty());
        QVERIFY(e.result().isEmpty());
    }
};

QTEST_MAIN(ExplorerTest)
#include "test_localexplorer.moc"
