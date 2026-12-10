#include "nodebridge.h"
#include "cathnetwork.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkProxy>
#include <QJsonArray>
#include <QSet>
#include <QPointer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrlQuery>
#include <memory>

namespace {
constexpr int maximumBody = 2 * 1024 * 1024;
bool validGateway(QNetworkReply *reply)
{
    return reply->rawHeader("X-CATH-Genesis") == cath_mainnet::genesis &&
        reply->rawHeader("X-CATH-Rules") == QByteArray::number(cath_mainnet::rules_version) &&
        reply->rawHeader("X-CATH-Staking-Height") == QByteArray::number(cath_mainnet::staking_height);
}

QNetworkRequest peerRequest(const QUrl &base, const QString &route, bool local)
{
    QUrl endpoint(base);
    if (local) {
        endpoint.setPath(QStringLiteral("/") + route);
        endpoint.setQuery(QString());
    } else {
        QUrlQuery query;
        query.addQueryItem("route", route);
        endpoint.setQuery(query);
    }
    QNetworkRequest request(endpoint);
    request.setTransferTimeout(local ? 6000 : 24000);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    request.setRawHeader("Cache-Control", "no-cache, no-store");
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
    const auto method=QJsonDocument::fromJson(body).object().value("method").toString();
#ifdef CATH_WALLET_PQ_TRANSFER_SUPPORT
    if (method==QStringLiteral("get_cath_pq_policy")) return true;
#ifdef CATH_WALLET_PQ_STAKE_SUPPORT
    if (method==QStringLiteral("get_cath_pq_stake_fee_source")) return true;
#endif
#endif
    return methods.contains(method);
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

NodeBridge::NodeBridge(QObject *parent) : QTcpServer(parent), gatewayEndpoint(QString::fromLatin1(cath_mainnet::gateway))
{
    localNetwork.setProxy(QNetworkProxy::NoProxy);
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
void NodeBridge::setLocalEndpoint(const QString &endpoint)
{
    QUrl requested(endpoint, QUrl::StrictMode);
    if (!endpoint.isEmpty() && (!requested.isValid() || requested.scheme() != QStringLiteral("http") ||
        requested.host() != QStringLiteral("127.0.0.1") || requested.port() < 1 || requested.port() > 65535 ||
        !requested.userInfo().isEmpty() || requested.hasQuery() || requested.hasFragment() ||
        (!requested.path().isEmpty() && requested.path() != QStringLiteral("/")))) requested = QUrl{};
    if (endpoint.isEmpty()) requested = QUrl{};
    requested.setPath(QString());
    if (requested == candidateEndpoint && (requested.isEmpty() || requested == localEndpoint)) return;
    candidateEndpoint = requested;
    localEndpoint = QUrl{};
    const auto generation = ++revision;
    emit routeChanged();
    if (requested.isEmpty()) return;
    identityRead(requested, generation, QStringLiteral("get_info"), {}, [this, requested, generation](QJsonObject info) {
        if (info.value("nettype").toString() != QStringLiteral("mainnet") ||
#ifdef CATH_WALLET_PQ_MIGRATION_LAB
            (info.contains("cath_rules_version") && info.value("cath_rules_version").toInteger(-1)!=cath_mainnet::rules_version) ||
#else
            info.value("cath_rules_version").toInteger(-1) != cath_mainnet::rules_version ||
#endif
            info.value("cath_staking_activation_height").toInteger(-1) != cath_mainnet::staking_height ||
            info.value("height").toInteger(-1) < 1 || info.value("untrusted").toBool()) return;
        identityRead(requested, generation, QStringLiteral("get_block_header_by_height"), {{"height",0}},
            [this, requested, generation](QJsonObject result) {
                const auto header = result.value("block_header").toObject();
                if (generation != revision || header.value("height").toInteger(-1) != 0 ||
                    header.value("hash").toString() != QLatin1String(cath_mainnet::genesis) ||
                    header.value("orphan_status").toBool()) return;
                auto accept=[this,requested,generation] {
                    if(generation!=revision)return;
                    localEndpoint=requested;
                    ++revision;
                    emit routeChanged();
                };
#ifdef CATH_WALLET_PQ_MIGRATION_LAB
                identityRead(requested,generation,QStringLiteral("get_cath_pq_policy"),{},
                    [accept](QJsonObject policy){
                        const auto version=policy.value("schema_version").toInteger(-1);
                        if((version==1 || version==2) &&
                           policy.value("genesis").toString()==QLatin1String(cath_mainnet::genesis) &&
                           policy.value("migration_activation_height").toInteger(-1)==205 &&
                           policy.value("amounts_public").toBool())accept();
                    });
#else
                accept();
#endif
            });
    });
}

void NodeBridge::identityRead(const QUrl &endpoint, quint64 generation, const QString &method,
                              const QJsonObject &params, std::function<void(QJsonObject)> received)
{
    auto request = peerRequest(endpoint, QStringLiteral("json_rpc"), true);
    request.setRawHeader("Content-Type", "application/json");
    const QJsonObject payload{{"jsonrpc","2.0"},{"id","cath-node-identity"},{"method",method},{"params",params}};
    auto *reply = localNetwork.post(request, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    reply->setReadBufferSize(16385);
    connect(reply, &QNetworkReply::readyRead, reply, [reply] { if (reply->bytesAvailable() > 16384) reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation, received=std::move(received)] {
        reply->deleteLater();
        if (generation != revision) return;
        const bool valid = !reply->error() && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200 &&
            reply->bytesAvailable() <= 16384;
        const auto document = valid ? QJsonDocument::fromJson(reply->readAll()).object() : QJsonObject{};
        const auto result = document.value("result").toObject();
        received(!document.contains("error") && result.value("status").toString() == QStringLiteral("OK") ? result : QJsonObject{});
    });
}

void NodeBridge::post(const QString &route, const QByteArray &body, qsizetype limit, Bytes received, bool forceGateway)
{
    const auto generation = revision;
    const bool local = !forceGateway && !localEndpoint.isEmpty();
#ifdef CATH_WALLET_PQ_MIGRATION_LAB
    // The rehearsal wallet never invokes the public wallet gateway.
    if (!local) { received({});return; }
#endif
    auto request = peerRequest(local ? localEndpoint : gatewayEndpoint, route, local);
    request.setRawHeader("Content-Type", route.endsWith(QStringLiteral(".bin")) ? "application/octet-stream" : "application/json");
    auto *reply = (local ? localNetwork : network).post(request, body);
    reply->setReadBufferSize(limit + 1);
    connect(reply, &QNetworkReply::readyRead, reply, [reply,limit] {
        if (reply->bytesAvailable() > limit) reply->abort();
    });
    connect(reply, &QNetworkReply::metaDataChanged, reply, [reply,limit] {
        bool known = false;
        const auto size = reply->header(QNetworkRequest::ContentLengthHeader).toLongLong(&known);
        if (known && size > limit) reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this,
        [this,reply,generation,local,route,body,limit,received=std::move(received)]() mutable {
            reply->deleteLater();
            if (generation != revision) { received({}); return; }
            const bool valid = !reply->error() && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200 &&
                reply->bytesAvailable() <= limit && (local || validGateway(reply));
            if (valid) {
                const auto bytes = reply->readAll();
                if (local && (route == QStringLiteral("sendrawtransaction") || route == QStringLiteral("send_raw_transaction")) &&
                    QJsonDocument::fromJson(bytes).object().value("status").toString() == QStringLiteral("OK"))
                    emit localTransactionQueued();
                received(bytes); return;
            }
            // A read may use the verified public gateway during a local failure.
            // An uncertain broadcast belongs to the wallet's durable relay journal.
            if (local && route != QStringLiteral("sendrawtransaction") && route != QStringLiteral("send_raw_transaction")) {
#ifdef CATH_WALLET_PQ_MIGRATION_LAB
                received({});
#else
                post(route, body, limit, std::move(received), true);
#endif
                return;
            }
            received({});
        });
}

#ifdef CATH_WALLET_PQ_TRANSFER_SUPPORT
void NodeBridge::pqLocalPost(const QString &route,const QJsonObject &body,std::function<void(QJsonObject)> received)
{
    const auto data=QJsonDocument(body).toJson(QJsonDocument::Compact);
    if (localEndpoint.isEmpty() || (route!="get_transactions" && route!="is_key_image_spent" && route!="send_raw_transaction" && route!="json_rpc") ||
        !allowed(route.toLatin1(),data) || data.size()>maximumBody) {
        received({});return;
    }
    const auto generation=revision;
    const auto endpoint=localEndpoint;
    auto request=peerRequest(endpoint,route,true);
    request.setRawHeader("Content-Type","application/json");
    constexpr qsizetype limit=8*1024*1024;
    auto *reply=localNetwork.post(request,data);
    reply->setReadBufferSize(limit+1);
    connect(reply,&QNetworkReply::readyRead,reply,[reply]{if(reply->bytesAvailable()>limit)reply->abort();});
    connect(reply,&QNetworkReply::finished,this,[this,reply,generation,endpoint,route,received=std::move(received)]{
        reply->deleteLater();
        if(generation!=revision||endpoint!=localEndpoint||reply->error()||
           reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()!=200||reply->bytesAvailable()>limit){
            received({});return;
        }
        const auto result=QJsonDocument::fromJson(reply->readAll()).object();
        if(route=="send_raw_transaction"&&result.value("status").toString()=="OK")emit localTransactionQueued();
        received(result);
    });
}
#endif
void NodeBridge::blockCount(std::function<void(qint64)> received)
{
    post(QStringLiteral("get_height"), QByteArrayLiteral("{}"), 4096,
        [received=std::move(received)](QByteArray bytes) {
            const auto info = QJsonDocument::fromJson(bytes).object();
            const auto count = info.value("height").toInteger(-1);
            received(info.value("status").toString() == QStringLiteral("OK") && count > 0 ? count : -1);
        });
}

void NodeBridge::publicRead(const QString &route, const QJsonObject &body, std::function<void(QJsonObject)> received)
{
    if (route != QStringLiteral("get_transactions") && route != QStringLiteral("is_key_image_spent")) {
        received({}); return;
    }
    post(route, QJsonDocument(body).toJson(QJsonDocument::Compact), maximumBody,
        [received=std::move(received)](QByteArray bytes) {
            const auto result = QJsonDocument::fromJson(bytes).object();
            received(result.value("status").toString() == QStringLiteral("OK") ? result : QJsonObject{});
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
        auto route = request[1].mid(1);
        // Native wallet2 uses this upstream alias during scan_tx.
        if (route == "getblocks_by_height.bin") route = "get_blocks_by_height.bin";
        const auto body = input->mid(headerEnd + 4, length);
        if (!allowed(route, body)) return respond(s,404);
        s->setProperty("sent",true);
        input->clear();
        const QByteArray type = route.endsWith(".bin") ? "application/octet-stream" : "application/json";
        QPointer<QTcpSocket> socket(s);
        post(QString::fromLatin1(route), body, 16*1024*1024, [socket,type](QByteArray bytes) {
            if (!socket) return;
            if (bytes.isEmpty()) respond(socket,503);
            else respond(socket,200,bytes,type);
        });
    });
}
