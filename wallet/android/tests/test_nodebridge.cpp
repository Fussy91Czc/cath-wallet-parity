#include "../nodebridge.h"
#include "../cathnetwork.h"
#include <QJsonDocument>
#include <QNetworkReply>
#include <QPointer>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QtTest>

namespace {
QByteArray response(const QJsonObject &value, bool gateway = false, int code = 200)
{
    const auto body = QJsonDocument(value).toJson(QJsonDocument::Compact);
    QByteArray headers;
    if (gateway) headers = QByteArray("X-CATH-Genesis: ") + cath_mainnet::genesis +
        "\r\nX-CATH-Rules: 1\r\nX-CATH-Staking-Height: 10000\r\n";
    return "HTTP/1.1 " + QByteArray::number(code) + " Result\r\nContent-Type: application/json\r\n" + headers +
        "Content-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
}

void serve(QTcpServer &server, std::function<QByteArray(QByteArray,QJsonObject,QTcpSocket*)> handler)
{
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&server,handler] {
        while (server.hasPendingConnections()) {
            auto *socket = server.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [socket,handler] {
                if (socket->property("handled").toBool()) return;
                auto input = socket->property("input").toByteArray() + socket->readAll();
                socket->setProperty("input",input);
                const auto end = input.indexOf("\r\n\r\n");
                if (end < 0) return;
                const auto size = QRegularExpression(QStringLiteral("Content-Length:\\s*(\\d+)"),
                    QRegularExpression::CaseInsensitiveOption).match(QString::fromLatin1(input.first(end)));
                if (!size.hasMatch() || input.size() < end+4+size.captured(1).toInt()) return;
                socket->setProperty("handled",true);
                const auto target = input.first(input.indexOf('\n')).split(' ').value(1);
                const auto result = handler(target,QJsonDocument::fromJson(input.mid(end+4)).object(),socket);
                if (!result.isEmpty()) { socket->write(result); socket->disconnectFromHost(); }
            });
        }
    });
}

QString endpoint(const QTcpServer &server)
{
    return QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
}

QByteArray identity(const QJsonObject &request, const QString &genesis = QString::fromLatin1(cath_mainnet::genesis), int rules = 1)
{
    const auto method = request.value("method").toString();
    QJsonObject result{{"status","OK"}};
    if (method == QStringLiteral("get_info")) {
        result["nettype"] = "mainnet"; result["cath_rules_version"] = rules;
        result["cath_staking_activation_height"] = 10000;
        result["height"] = 321; result["untrusted"] = false;
    } else {
        result["block_header"] = QJsonObject{{"hash",genesis},{"height",0},{"orphan_status",false}};
    }
    return response({{"jsonrpc","2.0"},{"id","cath-node-identity"},{"result",result}});
}
}

class BridgeProof final : public QObject {
    Q_OBJECT
private slots:
#ifdef CATH_WALLET_PQ_MAINNET_CANDIDATE
    void pqNeverFallsBack() {
        QTcpServer node,gateway;
        QVERIFY(node.listen(QHostAddress::LocalHost));QVERIFY(gateway.listen(QHostAddress::LocalHost));
        int calls=0,gatewayCalls=0;
        serve(node,[&](QByteArray target,QJsonObject request,QTcpSocket*){
            if(target=="/json_rpc"&&request["method"].toString()=="get_cath_pq_policy"){
                ++calls;return response({{"error","unavailable"}},false,503);
            }
            if(target=="/json_rpc")return identity(request);
            ++calls;return response({{"error","unavailable"}},false,503);
        });
        serve(gateway,[&](QByteArray,QJsonObject,QTcpSocket*){++gatewayCalls;return response({{"status","OK"}},true);});
        NodeBridge bridge;bridge.gatewayEndpoint=QUrl(endpoint(gateway)+"/gateway");
        bridge.setLocalEndpoint(endpoint(node));QTRY_VERIFY(bridge.usingLocalNode());
        for(const auto route:{"json_rpc","get_transactions","send_raw_transaction"}){
            bool done=false;QJsonObject result;
            bridge.pqLocalPost(route,{{"method","get_cath_pq_policy"}},[&](QJsonObject r){result=r;done=true;});
            QTRY_VERIFY(done);QVERIFY(result.isEmpty());
        }
        QCOMPARE(calls,3);QCOMPARE(gatewayCalls,0);
        bool done=false;
        bridge.pqLocalPost("json_rpc",{{"method","import_cath_round"}},[&](QJsonObject r){QVERIFY(r.isEmpty());done=true;});
        QVERIFY(done);QCOMPARE(calls,3);
    }
#endif
    void localIdentityAndWalletRoutes()
    {
        QTcpServer node, gateway;
        QVERIFY(node.listen(QHostAddress::LocalHost)); QVERIFY(gateway.listen(QHostAddress::LocalHost));
        int localReads = 0, publicCalls = 0;
        serve(node,[&](QByteArray target,QJsonObject request,QTcpSocket*) {
            if (target == "/json_rpc") return identity(request);
            ++localReads;
            if (target == "/get_height") return response({{"status","OK"},{"height",321}});
            return response({{"status","OK"},{"origin","local"}});
        });
        serve(gateway,[&](QByteArray,QJsonObject,QTcpSocket*) { ++publicCalls;return response({{"status","OK"},{"height",999}},true); });
        NodeBridge bridge; bridge.gatewayEndpoint = QUrl(endpoint(gateway) + "/gateway");
        bridge.setLocalEndpoint(endpoint(node));
        QTRY_VERIFY(bridge.usingLocalNode());
        qint64 height = -2;
        bridge.blockCount([&](qint64 value) { height = value; }); QTRY_COMPARE(height,321);
        QJsonObject observed;
        bridge.publicRead("get_transactions",{},[&](QJsonObject value) { observed=value; });
        QTRY_COMPARE(observed.value("origin").toString(),QStringLiteral("local"));
        QCOMPARE(localReads,2); QCOMPARE(publicCalls,0);

        QVERIFY(bridge.start());
        QNetworkAccessManager http;
        auto *blocked = http.post(QNetworkRequest(QUrl(endpoint(bridge)+"/json_rpc")),
            QByteArrayLiteral("{\"jsonrpc\":\"2.0\",\"method\":\"stop_daemon\"}"));
        QTRY_VERIFY(blocked->isFinished());
        QCOMPARE(blocked->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(),404);
        QCOMPARE(localReads,2); blocked->deleteLater();
    }

    void wrongGenesisAndRulesAreRejected()
    {
        for (int variant = 0; variant < 2; ++variant) {
            QTcpServer node; QVERIFY(node.listen(QHostAddress::LocalHost));
            int requests = 0;
            serve(node,[&](QByteArray,QJsonObject request,QTcpSocket*) {
                ++requests;
                return identity(request,variant==0 ? QString(64,'0') : QString::fromLatin1(cath_mainnet::genesis),variant==1?2:1);
            });
            NodeBridge bridge; bridge.setLocalEndpoint(endpoint(node));
            QTRY_COMPARE(requests,variant==0?2:1);
            QCoreApplication::processEvents();
            QVERIFY(!bridge.usingLocalNode());
        }
        NodeBridge bridge;
        for (const auto &url : {"http://example.org:39471", "http://user:secret@127.0.0.1:39471",
                               "http://127.0.0.1:39471/other", "https://127.0.0.1:39471",
                               "http://127.0.0.1:39471/?redirect=x"}) {
            bridge.setLocalEndpoint(QString::fromLatin1(url));
            QVERIFY(bridge.candidateEndpoint.isEmpty()); QVERIFY(!bridge.usingLocalNode());
        }
    }

    void readFallbackDoesNotRepeatAnUncertainBroadcast()
    {
        QTcpServer node, gateway;
        QVERIFY(node.listen(QHostAddress::LocalHost)); QVERIFY(gateway.listen(QHostAddress::LocalHost));
        int publicCalls = 0;
        serve(node,[](QByteArray,QJsonObject request,QTcpSocket*) { return identity(request); });
        serve(gateway,[&](QByteArray,QJsonObject,QTcpSocket*) {
            ++publicCalls; return response({{"status","OK"},{"height",654}},true);
        });
        NodeBridge bridge; bridge.gatewayEndpoint = QUrl(endpoint(gateway)+"/gateway");
        bridge.setLocalEndpoint(endpoint(node)); QTRY_VERIFY(bridge.usingLocalNode());
        node.close();
        qint64 height = -2;
        bridge.blockCount([&](qint64 value) { height=value; }); QTRY_COMPARE(height,654);
        QCOMPARE(publicCalls,1);
        QVERIFY(bridge.start());
        QNetworkAccessManager http;
        auto *broadcast = http.post(QNetworkRequest(QUrl(endpoint(bridge)+"/send_raw_transaction")),
            QByteArrayLiteral("{\"tx_as_hex\":\"00\"}"));
        QTRY_VERIFY(broadcast->isFinished());
        QCOMPARE(broadcast->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(),503);
        QCOMPARE(publicCalls,1); broadcast->deleteLater();
    }

    void oldEndpointResponseCannotRefreshTheWallet()
    {
        QTcpServer node; QVERIFY(node.listen(QHostAddress::LocalHost));
        QPointer<QTcpSocket> pending;
        serve(node,[&](QByteArray target,QJsonObject request,QTcpSocket *socket) {
            if (target == "/json_rpc") return identity(request);
            pending=socket; return QByteArray{};
        });
        NodeBridge bridge; bridge.setLocalEndpoint(endpoint(node)); QTRY_VERIFY(bridge.usingLocalNode());
        qint64 height = -2;
        bridge.blockCount([&](qint64 value) { height=value; }); QTRY_VERIFY(pending);
        bridge.setLocalEndpoint(QString());
        pending->write(response({{"status","OK"},{"height",999}})); pending->disconnectFromHost();
        QTRY_COMPARE(height,-1); QVERIFY(!bridge.usingLocalNode());
    }

    void oversizedOrUnidentifiedGatewayReplyIsRejected()
    {
        QTcpServer gateway; QVERIFY(gateway.listen(QHostAddress::LocalHost));
        int variant = 0;
        serve(gateway,[&](QByteArray,QJsonObject,QTcpSocket*) {
            if (variant==0) return response({{"status","OK"},{"height",777}},false);
            return response({{"status","OK"},{"height",777},{"padding",QString(5000,'x')}},true);
        });
        NodeBridge bridge; bridge.gatewayEndpoint=QUrl(endpoint(gateway)+"/gateway");
        for (variant=0;variant<2;++variant) {
            qint64 height=-2;
            bridge.blockCount([&](qint64 value) { height=value; }); QTRY_COMPARE(height,-1);
        }
    }
};

QTEST_GUILESS_MAIN(BridgeProof)
#include "test_nodebridge.moc"
