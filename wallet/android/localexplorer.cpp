#include "localexplorer.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QTimer>

namespace {
constexpr qint64 responseLimit = 1024 * 1024;
bool canonicalHash(const QString &value)
{
    static const QRegularExpression hex(QStringLiteral("\\A[0-9A-Fa-f]{64}\\z"));
    return value.size() == 64 && hex.match(value).hasMatch();
}
}

LocalExplorer::LocalExplorer(QObject *parent) : QObject(parent)
{
    m_network.setProxy(QNetworkProxy::NoProxy);
}

void LocalExplorer::cancel()
{
    auto *reply = m_reply.data();
    m_reply.clear();
    if (reply) {
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}

void LocalExplorer::clear()
{
    cancel();
    m_error.clear();
    m_result.clear();
    emit changed();
}

void LocalExplorer::setVerifiedEndpoint(const QString &endpoint)
{
    // Do not normalize other address syntax or permit URL features, DNS or redirects.
    static const QRegularExpression local(QStringLiteral("\\Ahttp://127\\.0\\.0\\.1:([1-9][0-9]{0,4})\\z"));
    const auto match = local.match(endpoint);
    const int port = match.captured(1).toInt();
    m_endpoint = match.hasMatch() && port <= 65535 ? QUrl(endpoint, QUrl::StrictMode) : QUrl();
    clear();
}

void LocalExplorer::latest() { query(Lookup::Latest); }
void LocalExplorer::findHeight(const QString &value) { query(Lookup::Height, value); }
void LocalExplorer::findBlock(const QString &value) { query(Lookup::Block, value); }
void LocalExplorer::findTransaction(const QString &value) { query(Lookup::Transaction, value); }

void LocalExplorer::query(Lookup lookup, const QString &input)
{
    cancel();
    m_error.clear();
    m_result.clear();
    const auto fail = [this](const QString &message) { m_error = message; emit changed(); };
    if (!available()) { fail(tr("Nenalezen běžící ověřený místní uzel.")); return; }
    if (input.size() > 96) { fail(tr("Neplatný formát hledání.")); return; }
    const auto value = input.trimmed().toLower();
    qint64 height = -1;
    QString method;
    QJsonObject params;
    switch (lookup) {
    case Lookup::Latest: method = QStringLiteral("get_last_block_header"); break;
    case Lookup::Height: {
        static const QRegularExpression decimal(QStringLiteral("\\A[0-9]{1,10}\\z"));
        if (!decimal.match(value).hasMatch()) { fail(tr("Zadej nezápornou výšku bloku.")); return; }
        height = value.toLongLong();
        method = QStringLiteral("get_block_header_by_height");
        params.insert("height", height);
        break;
    }
    case Lookup::Block:
    case Lookup::Transaction:
        if (!canonicalHash(value)) { fail(tr("Zadej hash o 64 šestnáctkových znacích.")); return; }
        if (lookup == Lookup::Block) {
            method = QStringLiteral("get_block_header_by_hash");
            params.insert("hash", value);
        }
        break;
    }

    QUrl url = m_endpoint;
    const bool transaction = lookup == Lookup::Transaction;
    url.setPath(transaction ? QStringLiteral("/get_transactions") : QStringLiteral("/json_rpc"));
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    const QJsonObject body = transaction
        ? QJsonObject{{"txs_hashes", QJsonArray{value}}, {"decode_as_json", false}, {"prune", true}}
        : QJsonObject{{"jsonrpc", "2.0"}, {"id", "local-explorer"}, {"method", method}, {"params", params}};
    auto *reply = m_network.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    m_reply = reply;
    reply->setReadBufferSize(responseLimit + 1);
    connect(reply, &QIODevice::readyRead, reply, [reply] {
        if (reply->bytesAvailable() > responseLimit)
            reply->abort();
    });
    QTimer::singleShot(4500, reply, [reply] { if (reply->isRunning()) reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, reply, transaction, lookup, height, value] {
        m_reply.clear();
        const auto bytes = reply->isOpen() ? reply->read(responseLimit + 1) : QByteArray{};
        const bool ok = reply->error() == QNetworkReply::NoError
            && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200
            && bytes.size() <= responseLimit;
        reply->deleteLater();
        if (!ok) {
            m_error = tr("Místní uzel neodpověděl nebo odpověď překročila bezpečný limit.");
            emit changed();
            return;
        }
        const auto json = QJsonDocument::fromJson(bytes).object();
        if (transaction) {
            const auto matches = json.value("txs").toArray();
            if (json.value("status").toString() == "OK" && matches.size() == 1) {
                const auto tx = matches.at(0).toObject();
                const auto inPool = tx.value("in_pool");
                const auto block = tx.value("block_height").toInteger(-1);
                if (tx.value("tx_hash").toString().compare(value, Qt::CaseInsensitive) == 0
                    && inPool.isBool() && (inPool.toBool() || block >= 0)) {
                    m_result = {{"type", "transaction"}, {"hash", value}, {"pending", inPool.toBool()}};
                    if (!inPool.toBool()) m_result.insert("height", block);
                }
            }
        } else {
            const auto result = json.value("result").toObject();
            const auto header = result.value("block_header").toObject();
            const auto block = header.value("height").toInteger(-1);
            const auto stamp = header.value("timestamp").toInteger(-1);
            const auto count = header.value("num_txes").toInteger(-1);
            const auto hash = header.value("hash").toString().toLower();
            const auto orphan = header.value("orphan_status");
            if (result.value("status").toString() == "OK" && !json.contains("error")
                && json.value("id").toString() == "local-explorer"
                && block >= 0 && stamp >= 0 && stamp <= 253402300799LL && count >= 0 && canonicalHash(hash)
                && orphan.isBool()
                && (lookup != Lookup::Height || block == height)
                && (lookup != Lookup::Block || hash == value)) {
                m_result = {{"type", "block"}, {"hash", hash}, {"height", block},
                            {"timestamp", stamp}, {"transactionCount", count}, {"orphan", orphan.toBool()}};
            }
        }
        if (m_result.isEmpty()) m_error = tr("Místní uzel záznam nenašel nebo ho nemohl ověřit.");
        emit changed();
    });
    emit changed();
}
