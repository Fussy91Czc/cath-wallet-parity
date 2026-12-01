#include "cathpeer.h"
#include "cathnetwork.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QSet>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrlQuery>
#include <QUuid>
#include <algorithm>
#include <functional>
#include <limits>

namespace {
constexpr qsizetype MaxResponse = 72 * 1024 * 1024;
constexpr qsizetype MaxBranchHex = 64 * 1024 * 1024;
constexpr qsizetype MaxTxHex = 2 * 1024 * 1024;
constexpr qsizetype MaxPoolPage = 4 * 1024 * 1024;
constexpr int MaxBranchRounds = 512;
constexpr int MaxConnections = 8;
qint64 now() { return QDateTime::currentMSecsSinceEpoch(); }
bool integer(const QJsonValue &v, qint64 &out) {
    if (!v.isDouble()) return false;
    out = v.toInteger(-1);
    return out >= 0 && out < std::numeric_limits<qint64>::max();
}
QString fingerprint(const QString &hex) {
    return QString::fromLatin1(QCryptographicHash::hash(QByteArray::fromHex(hex.toLatin1()), QCryptographicHash::Sha256).toHex());
}
bool accepted(const QJsonObject &o) {
    if (o.value("status") != "OK") return false;
    for (const char *key : {"low_mixin", "double_spend", "invalid_input", "invalid_output", "too_big", "overspend",
             "fee_too_low", "too_few_outputs", "sanity_check_failed", "tx_extra_too_big", "nonzero_unlock_time"})
        if (o.value(key).toBool()) return false;
    return true; // not_relayed is expected for an already-known transaction.
}
QUrl actionUrl(const QString &base, const QString &action, const QUrlQuery &parameters = {}) {
    QUrl u(base); QUrlQuery q(u);
    for (const auto &key : {"action", "height", "parent", "after"}) q.removeAllQueryItems(key);
    q.addQueryItem("action", action);
    for (const auto &row : parameters.queryItems()) q.addQueryItem(row.first, row.second);
    u.setQuery(q); return u;
}
bool peerUrl(const QString &text) {
    const QUrl u(text, QUrl::StrictMode);
    return text.size() <= 2048 && u.isValid() && (u.scheme() == "http" || u.scheme() == "https") &&
        !u.host().isEmpty() && u.userInfo().isEmpty() && !u.hasFragment() && u.port(80) > 0;
}
}

namespace cath_peer {
Network Network::mainnet() {
    return {"cath-htp-mainnet", QString::fromLatin1(cath_mainnet::genesis), "mainnet",
            QString::fromLatin1(cath_mainnet::gateway), cath_mainnet::staking_height, cath_mainnet::rules_version};
}
bool validHash(const QString &s) {
    if (s.size() != 64) return false;
    for (auto c : s) if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}
bool validHex(const QString &s, qsizetype maximum) {
    if (s.isEmpty() || s.size() > maximum || (s.size() & 1)) return false;
    for (auto c : s) if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    return true;
}
bool Head::operator==(const Head &o) const { return height == o.height && hash == o.hash && work == o.work; }
bool Head::outranks(const Head &o) const { return work > o.work || (work == o.work && hash < o.hash); }
bool parseHeader(const QJsonObject &o, Head &h) {
    qint64 index;
    auto hash = o.value("hash").toString();
    auto work = o.value("wide_cumulative_difficulty").toString();
    if (!integer(o.value("height"), index) || !validHash(hash) || !work.startsWith("0x") ||
            work.size() < 3 || work.size() > 34) return false;
    work = work.mid(2).toLower();
    for (auto c : work) if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    work = work.rightJustified(32, '0');
    if (work == QString(32, '0')) return false;
    h = {index + 1, hash, work}; return true;
}
bool readRound(const QJsonObject &o, qint64 pos, const Head &end,
               QJsonObject &payload, qint64 &next, QString &hash, qsizetype &size) {
    if (!o.value("blocks").isArray() || (o.contains("transactions") && !o.value("transactions").isArray())) return false;
    const auto blocks = o.value("blocks").toArray(), txs = o.value("transactions").toArray();
    if ((blocks.size() != 2 && blocks.size() != 3) || txs.size() > 32768 ||
        pos > std::numeric_limits<qint64>::max() - 3 || !integer(o.value("next_height"), next) ||
        next != pos + blocks.size() || next > end.height) return false;
    hash = o.value("last_block").toString();
    if (!validHash(hash) || (next == end.height && hash != end.hash)) return false;
    size = 0;
    for (const auto &array : {blocks, txs}) for (const auto &value : array) {
        if (!value.isString() || !validHex(value.toString(), MaxBranchHex - size)) return false;
        size += value.toString().size();
    }
    payload = {{"blocks", blocks}, {"transactions", txs}}; return true;
}
}

struct CathPeer::Impl {
    using Done = std::function<void(QJsonObject, QString)>;
    using TipDone = std::function<void(cath_peer::Head, QString)>;
    struct Candidate { QString url; cath_peer::Head tip; };
    struct Plan {
        Candidate peer;
        cath_peer::Head old;
        qint64 pos = 0, detached = 0;
        QString parent;
        QJsonArray branch;
        qsizetype branchSize = 0;
        int rounds = 0;
    };
    struct PoolRow { QString id, blob; };
    CathPeer *q;
    cath_peer::Network network;
    QNetworkAccessManager localNet, remoteNet;
    QTcpServer server;
    QTimer cycleTimer, poolTimer;
    QSet<QNetworkReply *> replies;
    QSet<QTcpSocket *> sockets;
    QString endpoint;
    const QString instance = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QStringList urls;
    QHash<QString, qint64> cooldown, delivered, retryAfter;
    QHash<QString, QString> remoteCursor;
    QSet<QString> txPeers, previousPool;
    QList<Candidate> reachable;
    cath_peer::Head localHead;
    qint64 targetHeight = 0, verifiedAt = 0;
    int generation = 0, port = 39480, goodPeers = 0, poolOffset = 0, peerOffset = 0;
    bool sharing = false, syncing = false, pooling = false, identity = false, ready = false;

    Impl(CathPeer *owner, const cath_peer::Network &n) : q(owner), network(n) {
        localNet.setProxy(QNetworkProxy::NoProxy);
        cycleTimer.setSingleShot(true); poolTimer.setSingleShot(true);
        QObject::connect(&cycleTimer, &QTimer::timeout, q, [this] { poll(); });
        QObject::connect(&poolTimer, &QTimer::timeout, q, [this] { pollPool(); });
        QObject::connect(&server, &QTcpServer::newConnection, q, [this] { acceptConnections(); });
    }
    ~Impl() {
        ++generation; cycleTimer.stop(); poolTimer.stop();
        const auto pending = replies; for (auto *r : pending) r->abort();
        const auto clients = sockets;
        for (auto *s : clients) { QObject::disconnect(s, nullptr, q, nullptr); s->abort(); s->deleteLater(); }
        sockets.clear(); QObject::disconnect(&server, nullptr, q, nullptr); server.close();
    }
    void publish(bool ok, const QString &status) {
        ready = ok;
        emit q->stateChanged(ok, localHead.height, std::max(localHead.height, targetHeight), goodPeers, status);
    }
    void reset() {
        ++generation; cycleTimer.stop(); poolTimer.stop();
        auto copy = replies; for (auto *r : copy) r->abort();
        auto clients = sockets; for (auto *s : clients) s->abort();
        syncing = pooling = identity = ready = false; goodPeers = 0; verifiedAt = 0;
        reachable.clear(); txPeers.clear(); localHead = {}; targetHeight = 0;
        delivered.clear(); retryAfter.clear(); remoteCursor.clear(); previousPool.clear();
        publish(false, endpoint.isEmpty() ? q->tr("Místní uzel není spuštěn.") : q->tr("Ověřuji místní uzel a spojení s peery…"));
        if (!endpoint.isEmpty()) { cycleTimer.start(0); poolTimer.start(1200); }
    }
    void request(const QUrl &url, const QByteArray &method, const QJsonObject &body,
                 qsizetype limit, int timeout, bool local, Done done, bool gateway = false) {
        QNetworkRequest req(url);
        req.setTransferTimeout(timeout);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        req.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
        req.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
        req.setRawHeader("Accept", "application/json");
        req.setRawHeader("Cache-Control", "no-cache, no-store");
        req.setRawHeader("Content-Type", "application/json");
        auto &manager = local ? localNet : remoteNet;
        auto *reply = method == "GET" ? manager.get(req) : manager.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
        reply->setReadBufferSize(256 * 1024);
        replies.insert(reply);
        const int epoch = generation;
        auto data = std::make_shared<QByteArray>();
        auto oversize = std::make_shared<bool>(false);
        auto consume = [reply, data, oversize, limit] {
            if (*oversize || !reply->isOpen()) return;
            const auto part = reply->read(limit - data->size() + 1);
            if (data->size() + part.size() > limit) { *oversize = true; reply->abort(); return; }
            data->append(part);
        };
        auto *deadline = new QTimer(reply); deadline->setSingleShot(true);
        QObject::connect(deadline, &QTimer::timeout, reply, &QNetworkReply::abort); deadline->start(timeout);
        QObject::connect(reply, &QNetworkReply::readyRead, q, consume);
        QObject::connect(reply, &QNetworkReply::finished, q,
            [this, reply, epoch, data, oversize, consume, done = std::move(done), gateway] {
                consume(); replies.remove(reply); reply->deleteLater();
                if (epoch != generation) return;
                if (*oversize) return done({}, q->tr("Odpověď překročila bezpečný limit."));
                if (reply->error() != QNetworkReply::NoError || reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200)
                    return done({}, q->tr("Uzel neodpověděl včas nebo požadavek odmítl."));
                if (gateway && (reply->rawHeader("X-CATH-Genesis") != network.genesis.toLatin1() ||
                    reply->rawHeader("X-CATH-Rules") != QByteArray::number(network.rulesVersion) ||
                    reply->rawHeader("X-CATH-Staking-Height") != QByteArray::number(network.stakingHeight)))
                    return done({}, q->tr("Nesouhlasí identita záložního uzlu."));
                QJsonParseError error; const auto doc = QJsonDocument::fromJson(*data, &error);
                if (error.error != QJsonParseError::NoError || !doc.isObject()) return done({}, q->tr("Neplatná odpověď uzlu."));
                done(doc.object(), {});
            });
    }
    void rpc(const QString &method, const QJsonObject &params, Done done, int timeout = 12000) {
        if (endpoint.isEmpty()) return done({}, q->tr("Místní uzel není připojen."));
        QUrl u(endpoint); u.setPath("/json_rpc"); u.setQuery(QString());
        request(u, "POST", {{"jsonrpc", "2.0"}, {"id", "cath-peer"}, {"method", method}, {"params", params}},
                MaxResponse, timeout, true, [done = std::move(done)](QJsonObject o, QString error) {
            const auto result = o.value("result").toObject();
            if (!error.isEmpty()) return done({}, error);
            if (o.contains("error") || !o.value("result").isObject() || result.value("status") != "OK")
                return done({}, QStringLiteral("Místní CATH uzel požadavek neověřil."));
            done(result, {});
        });
    }
    void route(const QString &path, const QJsonObject &params, Done done, int timeout = 12000) {
        QUrl u(endpoint); u.setPath('/' + path); u.setQuery(QString());
        request(u, "POST", params, MaxResponse, timeout, true,
            [done = std::move(done)](QJsonObject o, QString error) {
                if (!error.isEmpty()) return done({}, error);
                if (o.value("status") != "OK") return done(o, QStringLiteral("Místní CATH uzel požadavek odmítl."));
                done(o, {});
            });
    }
    bool envelopeMatches(const QJsonObject &o) const {
        return o.value("peer_id") != instance && o.value("network") == network.wireName && o.value("genesis") == network.genesis &&
            (network.stakingHeight < 0 || o.value("staking_activation_height").toInteger(-1) == network.stakingHeight) &&
            (network.rulesVersion < 0 || o.value("cath_rules_version").toInteger(-1) == network.rulesVersion) && o.value("result").isObject();
    }
    QJsonObject envelope(const QJsonObject &result) const {
        QJsonObject o{{"network", network.wireName}, {"genesis", network.genesis}, {"result", result},
                      {"peer_protocol", 2}, {"peer_id", instance}, {"capabilities", QJsonArray{"pool", "submit"}}};
        if (network.stakingHeight >= 0) o["staking_activation_height"] = network.stakingHeight;
        if (network.rulesVersion >= 0) o["cath_rules_version"] = network.rulesVersion;
        return o;
    }
    void remote(const QString &url, const QString &action, const QUrlQuery &params, Done done,
                const QJsonObject &body = {}, bool post = false) {
        request(actionUrl(url, action, params), post ? "POST" : "GET", body,
                action == "round" ? MaxResponse : (action == "pool" ? MaxPoolPage + 128 * 1024 : 128 * 1024),
                action == "round" ? 30000 : 8000, false,
                [this, url, done = std::move(done)](QJsonObject o, QString error) {
            if (!error.isEmpty()) return done({}, error);
            if (!envelopeMatches(o)) return done({}, q->tr("Peer má jinou síť, genesis nebo pravidla."));
            const auto caps = o.value("capabilities").toArray();
            if (caps.contains("pool") && caps.contains("submit")) txPeers.insert(url);
            done(o.value("result").toObject(), {});
        });
    }
    void localTip(TipDone done) {
        rpc("get_info", {}, [this, done = std::move(done)](QJsonObject info, QString error) {
            if (!error.isEmpty()) return done({}, error);
            qint64 count;
            if (info.value("nettype") != network.nettype || !integer(info.value("height"), count) || count < 1 ||
                (network.stakingHeight >= 0 && info.value("cath_staking_activation_height").toInteger(-1) != network.stakingHeight) ||
                (network.rulesVersion >= 0 && info.value("cath_rules_version").toInteger(-1) != network.rulesVersion))
                return done({}, q->tr("Místní uzel má jinou síť nebo pravidla."));
            rpc("get_block_header_by_height", {{"height", 0}}, [this, done](QJsonObject o, QString e) {
                if (!e.isEmpty()) return done({}, e);
                if (o.value("block_header").toObject().value("hash") != network.genesis)
                    return done({}, q->tr("Nesouhlasí genesis místního uzlu."));
                rpc("get_last_block_header", {}, [this, done](QJsonObject value, QString e2) {
                    cath_peer::Head head;
                    if (!e2.isEmpty()) return done({}, e2);
                    if (!cath_peer::parseHeader(value.value("block_header").toObject(), head))
                        return done({}, q->tr("Místní hlavička není platná."));
                    identity = true; verifiedAt = now(); localHead = head; done(head, {});
                });
            });
        });
    }
    void localHeader(qint64 index, TipDone done) {
        rpc("get_block_header_by_height", {{"height", index}}, [index, done = std::move(done)](QJsonObject o, QString e) {
            cath_peer::Head head;
            if (!e.isEmpty()) return done({}, e);
            if (!cath_peer::parseHeader(o.value("block_header").toObject(), head) || head.height != index + 1)
                return done({}, QStringLiteral("Neplatná místní hlavička."));
            done(head, {});
        });
    }
    void peerHeader(const QString &url, qint64 index, TipDone done) {
        remote(url, "header", QUrlQuery({{"height", QString::number(index)}}),
            [index, done = std::move(done)](QJsonObject o, QString e) {
                cath_peer::Head head;
                if (!e.isEmpty()) return done({}, e);
                if (!cath_peer::parseHeader(o, head) || head.height != index + 1)
                    return done({}, QStringLiteral("Peer vrátil neplatnou hlavičku."));
                done(head, {});
            });
    }
    void poll() {
        if (syncing || endpoint.isEmpty()) return;
        syncing = true;
        localTip([this](cath_peer::Head head, QString error) {
            if (!error.isEmpty()) {
                identity = false; goodPeers = 0; reachable.clear(); syncing = false;
                publish(false, error); cycleTimer.start(5000); return;
            }
            auto candidates = std::make_shared<QList<Candidate>>();
            auto pending = std::make_shared<int>(0);
            QStringList active;
            for (const auto &url : urls) if (cooldown.value(url) <= now()) active.append(url);
            *pending = active.size();
            if (active.isEmpty()) return candidatesReady(head, {});
            for (const auto &url : active) remote(url, "tip", {}, [this, head, url, candidates, pending](QJsonObject o, QString e) {
                cath_peer::Head h;
                if (e.isEmpty() && cath_peer::parseHeader(o, h)) candidates->append({url, h});
                if (--*pending == 0) candidatesReady(head, *candidates);
            });
        });
    }
    void candidatesReady(const cath_peer::Head &head, QList<Candidate> candidates) {
        reachable = candidates; goodPeers = candidates.size(); targetHeight = head.height;
        if (candidates.isEmpty()) {
            syncing = false; publish(false, q->tr("Čekám na ověřitelného CATH peera. Zkontrolujte adresy a připojení."));
            cycleTimer.start(5000); return;
        }
        std::sort(candidates.begin(), candidates.end(), [](const Candidate &a, const Candidate &b) { return a.tip.outranks(b.tip); });
        const auto best = candidates.first();
        targetHeight = best.tip.height;
        if (best.tip == head || !best.tip.outranks(head)) {
            syncing = false; publish(true, q->tr("Místní řetězec je ověřený a aktuální.")); cycleTimer.start(5000); requestPoolSoon(); return;
        }
        publish(false, q->tr("Ověřuji a stahuji celá HTP kola…"));
        auto plan = std::make_shared<Plan>(); plan->peer = best; plan->old = head; plan->pos = head.height; plan->parent = head.hash;
        if (head.height > best.tip.height) return common(plan, 0, std::min(head.height, best.tip.height) - 1);
        peerHeader(best.url, head.height - 1, [this, plan](cath_peer::Head h, QString error) {
            if (!error.isEmpty()) return failPlan(plan, error);
            if (h.hash != plan->parent) return common(plan, 0, std::min(plan->old.height, plan->peer.tip.height) - 1);
            nextRound(plan);
        });
    }
    void common(std::shared_ptr<Plan> p, qint64 low, qint64 high) {
        if (low >= high) return boundary(p, low + 1, 0);
        const qint64 mid = low + (high - low + 1) / 2;
        peerHeader(p->peer.url, mid, [this, p, low, high, mid](cath_peer::Head remoteHead, QString error) {
            if (!error.isEmpty()) return failPlan(p, error);
            localHeader(mid, [this, p, low, high, mid, remoteHead](cath_peer::Head local, QString error2) {
                if (!error2.isEmpty()) return failPlan(p, error2);
                common(p, remoteHead.hash == local.hash ? mid : low, remoteHead.hash == local.hash ? high : mid - 1);
            });
        });
    }
    void boundary(std::shared_ptr<Plan> p, qint64 height, int tries) {
        localHeader(height - 1, [this, p, height, tries](cath_peer::Head h, QString error) {
            if (!error.isEmpty()) return failPlan(p, error);
            rpc("get_cath_round", {{"start_height", height}, {"previous_block", h.hash}},
                [this, p, height, tries, h](QJsonObject, QString e) {
                    if (!e.isEmpty()) {
                        if (tries >= 2 || height <= 1) return failPlan(p, q->tr("Společný předek není na hranici úplného HTP kola."));
                        return boundary(p, height - 1, tries + 1);
                    }
                    p->pos = height; p->parent = h.hash; p->detached = p->old.height - height; nextRound(p);
                });
        });
    }
    void nextRound(std::shared_ptr<Plan> p) {
        if (p->pos == p->peer.tip.height) {
            return localTip([this, p](cath_peer::Head h, QString e) {
                if (!e.isEmpty() || !(h == p->peer.tip)) return failPlan(p, e.isEmpty() ? q->tr("Nezávisle ověřená práce nebo vrchol řetězce nesouhlasí.") : e);
                syncing = false; publish(true, q->tr("Místní řetězec je ověřený a aktuální.")); cycleTimer.start(5000); requestPoolSoon();
            });
        }
        remote(p->peer.url, "round", QUrlQuery({{"height", QString::number(p->pos)}, {"parent", p->parent}}),
            [this, p](QJsonObject o, QString error) {
                if (!error.isEmpty()) return failPlan(p, error);
                QJsonObject payload; qint64 next; QString hash; qsizetype size;
                if (!cath_peer::readRound(o, p->pos, p->peer.tip, payload, next, hash, size))
                    return failPlan(p, q->tr("Peer vrátil neúplné HTP kolo nebo změnil větev."));
                if (!p->detached) return commit(p, payload, next, hash, false);
                if (p->branch.size() >= MaxBranchRounds || size > MaxBranchHex - p->branchSize)
                    return failPlan(p, q->tr("Větev překročila bezpečné okno 512 kol / 64 MiB."));
                p->branch.append(payload); p->branchSize += size;
                if (next == p->peer.tip.height) return commit(p, {}, next, hash, true);
                peerHeader(p->peer.url, next - 1, [this, p, next, hash](cath_peer::Head h, QString e) {
                    if (!e.isEmpty() || h.hash != hash) return failPlan(p, q->tr("Peer změnil rozpracovanou větev."));
                    if (h.outranks(p->old)) return commit(p, {}, next, hash, true);
                    p->pos = next; p->parent = hash; ++p->rounds; nextRound(p);
                });
            });
    }
    void commit(std::shared_ptr<Plan> p, QJsonObject payload, qint64 next, const QString &hash, bool adopt) {
        if (adopt) payload = {{"expected_tip", p->old.hash}, {"candidate_tip", hash}, {"rounds", p->branch}};
        rpc(adopt ? "adopt_cath_branch" : "import_cath_round", payload,
            [this, p, next, hash, adopt](QJsonObject o, QString error) {
                qint64 ack;
                if (!error.isEmpty()) return failPlan(p, error);
                if (!integer(o.value("next_height"), ack) || ack != next || o.value("last_block") != hash)
                    return failPlan(p, q->tr("Nesouhlasí potvrzení místního zápisu HTP kola."));
                p->pos = next; p->parent = hash; ++p->rounds;
                if (adopt) { p->detached = 0; p->branch = {}; p->branchSize = 0; }
                localHead.height = next; localHead.hash = hash;
                publish(false, q->tr("Ověřuji HTP kola: %1 / %2 bloků.").arg(next).arg(p->peer.tip.height));
                nextRound(p);
            }, adopt ? 180000 : 60000);
    }
    void failPlan(const std::shared_ptr<Plan> &p, const QString &error) {
        cooldown[p->peer.url] = now() + 30000;
        syncing = false; publish(false, error); cycleTimer.start(1000);
    }

    void remember(QHash<QString, qint64> &cache, const QString &key, qint64 expiry) {
        if (cache.size() >= 4096 && !cache.contains(key)) cache.erase(cache.begin());
        cache[key] = expiry;
    }
    void requestPoolSoon() { if (!pooling && !endpoint.isEmpty()) poolTimer.start(100); }
    void readPool(std::function<void(QList<PoolRow>, QString)> done) {
        route("get_transaction_pool", {}, [this, done = std::move(done)](QJsonObject o, QString error) {
            if (!error.isEmpty()) return done({}, error);
            if (o.contains("transactions") && !o.value("transactions").isArray()) return done({}, QStringLiteral("Neplatný mempool."));
            const auto values = o.value("transactions").toArray();
            if (values.size() > 32768) return done({}, QStringLiteral("Mempool překročil bezpečný limit."));
            QList<PoolRow> rows; QSet<QString> seen;
            for (const auto &v : values) {
                if (!v.isObject()) return done({}, QStringLiteral("Neplatný mempool."));
                const auto row = v.toObject();
                // A wallet may intentionally stage a transaction without broadcasting it.
                if (row.value("do_not_relay").toBool()) continue;
                auto id = row.value("id_hash").toString(), blob = row.value("tx_blob").toString();
                if (!cath_peer::validHash(id) || !cath_peer::validHex(blob, MaxTxHex) || seen.contains(id))
                    return done({}, QStringLiteral("Neplatná transakce v mempoolu."));
                seen.insert(id); rows.append({id, blob.toLower()});
                remember(delivered, QStringLiteral("local:") + fingerprint(blob), now() + 60000);
            }
            std::sort(rows.begin(), rows.end(), [](const PoolRow &a, const PoolRow &b) { return a.id < b.id; });
            done(rows, {});
        });
    }
    void pollPool() {
        if (pooling || endpoint.isEmpty()) return;
        if (!identity || now() - verifiedAt > 30000) { poolTimer.start(5000); return; }
        pooling = true;
        // Bounded retry memory; the durable source is the native mempool itself.
        for (auto it = delivered.begin(); it != delivered.end();) it = it.value() < now() ? delivered.erase(it) : ++it;
        for (auto it = retryAfter.begin(); it != retryAfter.end();) it = it.value() < now() ? retryAfter.erase(it) : ++it;
        if (delivered.size() > 4096) delivered.clear();
        if (retryAfter.size() > 4096) retryAfter.clear();
        readPool([this](QList<PoolRow> rows, QString error) {
            if (!error.isEmpty()) { pooling = false; poolTimer.start(5000); return; }
            QStringList targets;
            for (const auto &peer : reachable) if (txPeers.contains(peer.url)) targets.append(peer.url);
            if (!targets.isEmpty()) {
                const int shift = peerOffset++ % targets.size();
                std::rotate(targets.begin(), targets.begin() + shift, targets.end());
            }
            auto selected = std::make_shared<QList<PoolRow>>();
            QSet<QString> current, picked;
            // A new wallet payment must not wait behind an old, large mempool.
            for (const auto &row : rows) {
                current.insert(row.id);
                if (!previousPool.contains(row.id) && selected->size() < 8) { selected->append(row); picked.insert(row.id); }
            }
            previousPool = current;
            int advanced = 0;
            while (advanced < rows.size() && selected->size() < 8) {
                const auto &row = rows[(poolOffset + advanced++) % rows.size()];
                if (!picked.contains(row.id)) { selected->append(row); picked.insert(row.id); }
            }
            if (!rows.isEmpty()) poolOffset = (poolOffset + std::max<int>(advanced, selected->size())) % rows.size();
            auto finish = [this, targets] { pullPool(targets, 0); };
            if (selected->isEmpty()) return finish();
            auto remaining = std::make_shared<int>(selected->size());
            for (const auto &row : *selected) relay(row, targets, 0, [finish, remaining] { if (--*remaining == 0) finish(); });
        });
    }
    void relay(const PoolRow &row, const QStringList &targets, int index, std::function<void()> done) {
        const QString print = fingerprint(row.blob);
        if (index >= std::min<int>(targets.size(), 4)) {
            const auto key = QStringLiteral("gateway:") + print;
            if (delivered.value(key) > now()) { emit q->transactionRelayed(row.id, true); return done(); }
            if (network.fallbackGateway.isEmpty() || retryAfter.value(key) > now()) {
                emit q->transactionRelayed(row.id, false); return done();
            }
            QUrl u(network.fallbackGateway); QUrlQuery query(u); query.removeAllQueryItems("route");
            query.addQueryItem("route", "send_raw_transaction"); u.setQuery(query);
            request(u, "POST", {{"tx_as_hex", row.blob}, {"do_not_relay", false}}, 128 * 1024, 8000, false,
                [this, row, key, done](QJsonObject o, QString error) {
                    const bool ok = error.isEmpty() && accepted(o);
                    if (ok) remember(delivered, key, now() + 300000); else remember(retryAfter, key, now() + 15000);
                    emit q->transactionRelayed(row.id, ok); done();
                }, true);
            return;
        }
        const QString peer = targets[index], key = peer + ':' + print;
        if (delivered.value(key) > now()) { emit q->transactionRelayed(row.id, true); return done(); }
        if (retryAfter.value(key) > now()) return relay(row, targets, index + 1, std::move(done));
        remote(peer, "submit", {}, [this, row, targets, index, print, key, done](QJsonObject o, QString error) {
            if (error.isEmpty() && accepted(o) && o.value("tx_fingerprint") == print) {
                remember(delivered, key, now() + 300000); emit q->transactionRelayed(row.id, true); done();
            } else {
                remember(retryAfter, key, now() + 15000); relay(row, targets, index + 1, done);
            }
        }, {{"tx_as_hex", row.blob}}, true);
    }
    void pullPool(const QStringList &targets, int index) {
        if (index >= std::min<int>(targets.size(), 2)) { pooling = false; poolTimer.start(5000); return; }
        const QString url = targets[index];
        QUrlQuery params; if (!remoteCursor.value(url).isEmpty()) params.addQueryItem("after", remoteCursor.value(url));
        remote(url, "pool", params, [this, targets, index, url](QJsonObject o, QString error) {
            const auto list = o.value("transactions").toArray();
            const auto cursor = o.value("next").toString();
            if (!error.isEmpty() || !o.value("transactions").isArray() || list.size() > 64 ||
                (!cursor.isEmpty() && !cath_peer::validHash(cursor))) {
                remoteCursor.remove(url); return pullPool(targets, index + 1);
            }
            QList<PoolRow> rows; QString previous = remoteCursor.value(url); qsizetype total = 0;
            for (const auto &value : list) {
                const auto row = value.toObject();
                const auto id = row.value("id_hash").toString(), hex = row.value("tx_blob").toString();
                if (!cath_peer::validHash(id) || id <= previous || !cath_peer::validHex(hex, MaxTxHex) ||
                        hex.size() > MaxPoolPage - total) { remoteCursor.remove(url); return pullPool(targets, index + 1); }
                total += hex.size(); previous = id; rows.append({id, hex.toLower()});
            }
            if (!cursor.isEmpty() && (rows.isEmpty() || cursor != rows.last().id)) {
                remoteCursor.remove(url); return pullPool(targets, index + 1);
            }
            remoteCursor[url] = cursor;
            importPool(rows, 0, [this, targets, index] { pullPool(targets, index + 1); });
        });
    }
    void importPool(const QList<PoolRow> &rows, int index, std::function<void()> done) {
        if (index >= rows.size()) return done();
        // Remote txid is only a pagination hint, never a proof of blob identity.
        const auto row = rows[index]; const auto key = QStringLiteral("local:") + fingerprint(row.blob);
        if (delivered.value(key) > now() || retryAfter.value(key) > now()) return importPool(rows, index + 1, std::move(done));
        route("send_raw_transaction", {{"tx_as_hex", row.blob}, {"do_not_relay", false}},
            [this, rows, index, key, done](QJsonObject o, QString error) {
                if (error.isEmpty() && accepted(o)) remember(delivered, key, now() + 60000);
                else remember(retryAfter, key, now() + 30000);
                importPool(rows, index + 1, done);
            });
    }

    void configureServer() {
        server.close();
        const auto clients = sockets; for (auto *s : clients) s->abort();
        if (!sharing) { emit q->listenChanged(0, q->tr("Sdílení uzlu je vypnuté.")); return; }
        if (!server.listen(QHostAddress::AnyIPv4, quint16(port))) {
            emit q->listenChanged(0, q->tr("Port komunitního uzlu nelze otevřít.")); return;
        }
        emit q->listenChanged(server.serverPort(), q->tr("Komunitní CATH peer naslouchá na portu %1.").arg(server.serverPort()));
    }
    void respond(QPointer<QTcpSocket> socket, int code, const QJsonObject &body) {
        if (!socket || socket->state() != QAbstractSocket::ConnectedState) return;
        QByteArray data = QJsonDocument(body).toJson(QJsonDocument::Compact);
        if (data.size() > MaxResponse) { code = 503; data = "{\"error\":\"Response limit\"}"; }
        QByteArray header = "HTTP/1.1 " + QByteArray::number(code) + (code == 200 ? " OK\r\n" : " Error\r\n");
        header += "Content-Type: application/json\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: " + QByteArray::number(data.size()) + "\r\n\r\n";
        socket->write(header); socket->write(data); socket->disconnectFromHost();
    }
    void reject(QPointer<QTcpSocket> socket, int code) { respond(socket, code, {{"error", "Request unavailable"}}); }
    void acceptConnections() {
        while (server.hasPendingConnections()) {
            auto *socket = server.nextPendingConnection();
            if (sockets.size() >= MaxConnections) { socket->abort(); socket->deleteLater(); continue; }
            sockets.insert(socket); socket->setReadBufferSize(MaxTxHex + 32768);
            socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
            QObject::connect(socket, &QTcpSocket::disconnected, q, [this, socket] { sockets.remove(socket); socket->deleteLater(); });
            auto *timer = new QTimer(socket); timer->setSingleShot(true); timer->start(20000);
            QObject::connect(timer, &QTimer::timeout, socket, &QTcpSocket::abort);
            auto buffer = std::make_shared<QByteArray>(); auto handling = std::make_shared<bool>(false);
            QObject::connect(socket, &QTcpSocket::readyRead, q, [this, socket, buffer, handling] {
                if (*handling) { socket->abort(); return; }
                buffer->append(socket->read(MaxTxHex + 32769 - buffer->size()));
                if (buffer->size() > MaxTxHex + 32768) { *handling = true; return reject(socket, 413); }
                const auto end = buffer->indexOf("\r\n\r\n");
                if (end < 0) { if (buffer->size() > 16384) { *handling = true; reject(socket, 413); } return; }
                if (end > 16384) { *handling = true; return reject(socket, 413); }
                const auto lines = buffer->left(end).split('\n');
                const auto requestLine = lines.first().trimmed().split(' ');
                if (requestLine.size() != 3 || (requestLine[2] != "HTTP/1.1" && requestLine[2] != "HTTP/1.0")) {
                    *handling = true; return reject(socket, 400);
                }
                qint64 length = 0; bool hasLength = false; QByteArray contentType;
                for (int i = 1; i < lines.size(); ++i) {
                    const auto line = lines[i].trimmed(); const auto colon = line.indexOf(':');
                    if (colon < 1) { *handling = true; return reject(socket, 400); }
                    const auto name = line.left(colon).trimmed().toLower(), value = line.mid(colon + 1).trimmed();
                    if (name == "transfer-encoding" || name == "content-encoding") { *handling = true; return reject(socket, 400); }
                    if (name == "content-length") {
                        bool ok = !value.isEmpty(); for (auto c : value) ok &= c >= '0' && c <= '9';
                        if (hasLength || !ok || value.size() > 8) { *handling = true; return reject(socket, 400); }
                        length = value.toLongLong(&ok); hasLength = true;
                        if (!ok || length > MaxTxHex + 256) { *handling = true; return reject(socket, 413); }
                    }
                    if (name == "content-type") contentType = value.toLower();
                }
                const qint64 total = end + 4 + length;
                if (buffer->size() < total) return;
                *handling = true;
                if (buffer->size() != total) return reject(socket, 400);
                if (requestLine[0] == "GET" && length != 0) return reject(socket, 400);
                if (requestLine[0] == "POST" && (!hasLength || contentType != "application/json")) return reject(socket, 400);
                dispatch(socket, requestLine[0], requestLine[1], buffer->mid(end + 4));
            });
        }
    }
    void dispatch(QPointer<QTcpSocket> socket, const QByteArray &method, const QByteArray &target, const QByteArray &body) {
        if (!identity || endpoint.isEmpty() || now() - verifiedAt > 30000) return reject(socket, 503);
        const auto url = QUrl::fromEncoded(target, QUrl::StrictMode);
        if (!url.isValid() || !url.isRelative() || !url.host().isEmpty() || url.hasFragment() ||
            (url.path() != "/" && url.path() != "/peer")) return reject(socket, 404);
        const QUrlQuery params(url); QSet<QString> keys;
        for (const auto &item : params.queryItems()) {
            if (keys.contains(item.first) || (item.first != "action" && item.first != "height" && item.first != "parent" && item.first != "after"))
                return reject(socket, 400);
            keys.insert(item.first);
        }
        const QString action = params.queryItemValue("action");
        if ((action == "submit" && method != "POST") || (action != "submit" && method != "GET")) return reject(socket, 405);
        if (action == "tip") {
            return rpc("get_last_block_header", {}, [this, socket](QJsonObject o, QString error) {
                cath_peer::Head h; const auto header = o.value("block_header").toObject();
                if (!error.isEmpty() || !cath_peer::parseHeader(header, h)) return reject(socket, 503);
                respond(socket, 200, envelope(header));
            });
        }
        if (action == "header" || action == "round") {
            const auto raw = params.queryItemValue("height");
            bool valid = !raw.isEmpty() && raw.size() < 19 && (raw.size() == 1 || raw[0] != '0');
            for (auto c : raw) valid &= c >= '0' && c <= '9';
            bool ok = false; const auto height = raw.toLongLong(&ok);
            if (!valid || !ok) return reject(socket, 400);
            if (action == "header") {
                return rpc("get_block_header_by_height", {{"height", height}}, [this, socket](QJsonObject o, QString e) {
                    if (!e.isEmpty()) return reject(socket, 404);
                    respond(socket, 200, envelope(o.value("block_header").toObject()));
                });
            }
            const auto parent = params.queryItemValue("parent");
            if (height < 1 || !cath_peer::validHash(parent)) return reject(socket, 400);
            return rpc("get_cath_round", {{"start_height", height}, {"previous_block", parent}}, [this, socket](QJsonObject o, QString e) {
                if (!e.isEmpty()) return reject(socket, 404);
                QJsonObject result{{"blocks", o.value("blocks")}, {"transactions", o.value("transactions").toArray()},
                    {"next_height", o.value("next_height")}, {"last_block", o.value("last_block")}};
                respond(socket, 200, envelope(result));
            });
        }
        if (action == "pool") {
            const auto after = params.queryItemValue("after");
            if (!after.isEmpty() && !cath_peer::validHash(after)) return reject(socket, 400);
            return readPool([this, socket, after](QList<PoolRow> rows, QString error) {
                if (!error.isEmpty()) return reject(socket, 503);
                QJsonArray list; QString last, cursor; qsizetype size = 0;
                for (const auto &row : rows) {
                    if (row.id <= after) continue;
                    if (list.size() >= 16 || row.blob.size() > MaxPoolPage - size) { cursor = last; break; }
                    list.append(QJsonObject{{"id_hash", row.id}, {"tx_blob", row.blob}}); last = row.id; size += row.blob.size();
                }
                respond(socket, 200, envelope({{"transactions", list}, {"next", cursor}}));
            });
        }
        if (action == "submit") {
            const auto doc = QJsonDocument::fromJson(body);
            if (!doc.isObject() || doc.object().size() != 1 || !doc.object().value("tx_as_hex").isString()) return reject(socket, 400);
            const auto hex = doc.object().value("tx_as_hex").toString();
            if (!cath_peer::validHex(hex, MaxTxHex)) return reject(socket, 400);
            return route("send_raw_transaction", {{"tx_as_hex", hex}, {"do_not_relay", false}},
                [this, socket, hex](QJsonObject o, QString error) {
                    if (!error.isEmpty() || !accepted(o)) return reject(socket, 422);
                    remember(delivered, QStringLiteral("local:") + fingerprint(hex), now() + 60000);
                    respond(socket, 200, envelope({{"status", "OK"}, {"tx_fingerprint", fingerprint(hex)}}));
                    requestPoolSoon();
                });
        }
        reject(socket, 404);
    }
};

CathPeer::CathPeer(QObject *parent) : CathPeer(cath_peer::Network::mainnet(), parent) {}
CathPeer::CathPeer(const cath_peer::Network &network, QObject *parent) : QObject(parent), d(new Impl(this, network)) {}
CathPeer::~CathPeer() = default;
int CathPeer::activePort() const { return d->server.isListening() ? d->server.serverPort() : 0; }
void CathPeer::setLocalEndpoint(const QString &text) {
    QString endpoint = text;
    if (!text.isEmpty()) {
        const QUrl url(text, QUrl::StrictMode); QHostAddress host;
        if (!url.isValid() || url.scheme() != "http" || !host.setAddress(url.host()) || !host.isLoopback() ||
            !url.userInfo().isEmpty() || url.hasQuery() || url.hasFragment() || url.port() < 1 ||
            (!url.path().isEmpty() && url.path() != "/")) endpoint.clear();
    }
    if (d->endpoint == endpoint) return;
    d->endpoint = endpoint; d->reset();
}
void CathPeer::setPeers(const QStringList &values) {
    QStringList urls;
    for (const auto &value : values) {
        const auto url = value.trimmed();
        if (!peerUrl(url) || urls.contains(url) || urls.size() >= 16) continue;
        urls.append(url);
    }
    if (d->urls == urls) return;
    d->urls = urls; d->cooldown.clear(); d->reset();
}
void CathPeer::setListenPort(int port) {
    if (port < 1 || port > 65535 || d->port == port) return;
    d->port = port; d->configureServer();
}
void CathPeer::setShareEnabled(bool enabled) {
    if (d->sharing == enabled) return;
    d->sharing = enabled; d->configureServer();
}
void CathPeer::pollNow() { if (!d->syncing) { d->cycleTimer.stop(); d->poll(); } }
void CathPeer::requestRelay() { d->requestPoolSoon(); }
