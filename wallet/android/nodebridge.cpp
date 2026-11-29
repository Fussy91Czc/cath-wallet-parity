#include "nodebridge.h"
#include "cathnetwork.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QSet>
#include <QTcpSocket>
#include <QTimer>
#include <QUrlQuery>
#include <memory>

namespace {
constexpr int maximumBody = 2 * 1024 * 1024;
bool validPeer(QNetworkReply *reply)
{
    return !reply->error() &&
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200 &&
        reply->rawHeader("X-CATH-Genesis") == cath_mainnet::genesis &&
        reply->rawHeader("X-CATH-Rules") == QByteArray::number(cath_mainnet::rules_version) &&
        reply->rawHeader("X-CATH-Staking-Height") == QByteArray::number(cath_mainnet::staking_height);
}

QNetworkRequest peerRequest(const QString &route)
{
    QUrl endpoint(QString::fromLatin1(cath_mainnet::gateway));
    QUrlQuery query;
    query.addQueryItem("route", route);
    endpoint.setQuery(query);
    QNetworkRequest request(endpoint);
    request.setTransferTimeout(24000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    return request;
}

bool allowed(const QByteArray &path, const QByteArray &body)
{
    static const QSet<QByteArray> routes = {
        "getblocks.bin","get_blocks.bin","get_blocks_by_height.bin","gethashes.bin","get_hashes.bin","get_o_indexes.bin",
        "getouts.bin","get_outs.bin","get_output_distribution.bin","get_transaction_pool_hashes.bin","getinfo","get_info",
        "getheight","get_height","gettransactions","get_transactions","get_transaction_pool","get_transaction_pool_stats",
        "get_transaction_pool_hashes","is_key_image_spent","sendrawtransaction","send_raw_transaction","get_outs"
    };
    if (path != "json_rpc") return routes.contains(path);
    static const QSet<QString> methods = {"get_version","get_info","get_block_count","getblockcount","get_last_block_header",
        "get_block_header_by_height","get_block_header_by_hash","get_block_headers_range","get_output_distribution",
        "get_output_histogram","get_fee_estimate","hard_fork_info","get_lkct_stake","get_transaction_pool_backlog","get_block","getblock","get_height"};
    return methods.contains(QJsonDocument::fromJson(body).object().value("method").toString());
}
void respond(QTcpSocket *s, int code, const QByteArray &content = {}, const QByteArray &type = "application/json")
{
    if (s->state() != QAbstractSocket::ConnectedState)
        return;
    s->write("HTTP/1.1 " + QByteArray::number(code) + (code == 200 ? " OK\r\n" : " Error\r\n") +
             "Content-Type: " + type + "\r\nContent-Length: " + QByteArray::number(content.size()) +
             "\r\nConnection: close\r\n\r\n");
    s->write(content);
    s->disconnectFromHost();
}
}

NodeBridge::NodeBridge(QObject *parent) : QTcpServer(parent)
{
    connect(this, &QTcpServer::newConnection, this, [this] {
        while (hasPendingConnections()) attach(nextPendingConnection());
    });
}
bool NodeBridge::start() { return isListening() || listen(QHostAddress::LocalHost, 0); }
void NodeBridge::stop()
{
    close();
    for (auto *s : findChildren<QTcpSocket *>(QString(), Qt::FindDirectChildrenOnly)) s->abort();
}
void NodeBridge::blockCount(std::function<void(qint64)> received)
{
    auto request = peerRequest(QStringLiteral("get_height"));
    request.setRawHeader("Content-Type", "application/json");
    auto *reply = network.post(request, QByteArrayLiteral("{}"));
    reply->setReadBufferSize(4097);
    connect(reply, &QNetworkReply::readyRead, reply, [reply] {
        if (reply->bytesAvailable() > 4096)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [reply, received = std::move(received)] {
        reply->deleteLater();
        if (!validPeer(reply) || reply->bytesAvailable() > 4096) {
            received(-1);
            return;
        }
        const auto info = QJsonDocument::fromJson(reply->readAll()).object();
        const auto count = info.value("height").toInteger(-1);
        received(info.value("status").toString() == QStringLiteral("OK") && count > 0 ? count : -1);
    });
}

void NodeBridge::attach(QTcpSocket *s)
{
    s->setReadBufferSize(maximumBody + 16385);
    connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
    QTimer::singleShot(35000, s, [s] { s->abort(); });
    auto input = std::make_shared<QByteArray>();
    connect(s, &QTcpSocket::readyRead, s, [this, s, input] {
        if (s->property("sent").toBool()) return;
        input->append(s->readAll());
        const auto headerEnd = input->indexOf("\r\n\r\n");
        if (input->size() > maximumBody + 16384 || headerEnd > 16384 || (headerEnd < 0 && input->size() > 16384))
            return respond(s, 413);
        if (headerEnd < 0) return;
        const auto lines = input->first(headerEnd).split('\n');
        const auto request = lines.first().trimmed().split(' ');
        if (request.size() != 3 || request[0] != "POST" || !request[1].startsWith('/')) return respond(s, 405);
        qint64 length = -1;
        for (const auto &line : lines) {
            if (line.toLower().startsWith("transfer-encoding:")) return respond(s,400);
            if (!line.toLower().startsWith("content-length:")) continue;
            bool ok = false;
            if (length != -1) return respond(s,400);
            length = line.mid(line.indexOf(':')+1).trimmed().toLongLong(&ok);
            if (!ok || length < 0 || length > maximumBody) return respond(s,413);
        }
        if (length < 0) return respond(s, 411);
        if (input->size() < headerEnd + 4 + length) return;
        const auto route = request[1].mid(1);
        const auto body = input->mid(headerEnd + 4, length);
        if (!allowed(route, body)) return respond(s,404);
        s->setProperty("sent",true);
        input->clear();
        auto req = peerRequest(QString::fromLatin1(route));
        const QByteArray type = route.endsWith(".bin") ? "application/octet-stream" : "application/json";
        req.setRawHeader("Content-Type", type);
        auto *reply = network.post(req, body);
        connect(s, &QTcpSocket::disconnected, reply, [reply] {
            if (!reply->isFinished())
                reply->abort();
        });
        connect(reply, &QNetworkReply::finished, s, [s,reply,type] {
            const auto len = reply->bytesAvailable();
            if (!validPeer(reply) || len > 16*1024*1024)
                respond(s,503);
            else
                respond(s,200,reply->readAll(),type);
        });
        connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    });
}
