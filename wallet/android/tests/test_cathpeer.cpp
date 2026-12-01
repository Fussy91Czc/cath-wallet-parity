#include "../cathpeer.h"
#include <QtTest>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrlQuery>
#include <limits>

namespace {
QString hash(const QByteArray &v) { return QString::fromLatin1(QCryptographicHash::hash(v, QCryptographicHash::Sha256).toHex()); }
cath_peer::Network profile() { return {"isolated-cath-peer-test", hash("genesis"), "fakechain", {}, -1, -1}; }
int freePort() { QTcpServer s; if (!s.listen(QHostAddress::LocalHost, 0)) return 0; return s.serverPort(); }
QString address(int port) { return QStringLiteral("http://127.0.0.1:%1").arg(port); }
QByteArray blob(const QJsonObject &o) { return QJsonDocument(o).toJson(QJsonDocument::Compact).toHex(); }
class Node : public QTcpServer {
public:
    QList<QJsonObject> chain;
    QHash<QString, QString> pool;
    QSet<QString> privateTx;
    bool failImport = false, failAdopt = false, badGenesis = false;
    QString nettype = "fakechain";
    qint64 staking = -1, rules = -1;
    int imports = 0, adoptions = 0, submissions = 0;
    explicit Node(QObject *p = nullptr) : QTcpServer(p) {
        chain.append({{"height", 0}, {"hash", profile().genesis}, {"wide_cumulative_difficulty", "0x1"}, {"prev_hash", QString(64, '0')}});
        listen(QHostAddress::LocalHost, 0);
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (hasPendingConnections()) {
                auto *s = nextPendingConnection(); auto buffer = std::make_shared<QByteArray>();
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
                connect(s, &QTcpSocket::readyRead, this, [this, s, buffer] {
                    buffer->append(s->readAll()); const auto n = buffer->indexOf("\r\n\r\n"); if (n < 0) return;
                    qint64 length = 0;
                    for (auto line : buffer->left(n).split('\n')) if (line.trimmed().toLower().startsWith("content-length:")) length = line.trimmed().mid(15).trimmed().toLongLong();
                    if (buffer->size() < n + 4 + length) return;
                    auto request = QJsonDocument::fromJson(buffer->mid(n + 4, length)).object();
                    const auto path = buffer->split(' ')[1]; QJsonObject result;
                    if (path == "/json_rpc") {
                        auto r = rpc(request.value("method").toString(), request.value("params").toObject());
                        result = r.value("status") == "OK" ? QJsonObject{{"result", r}} : QJsonObject{{"error", QJsonObject{{"message", "Rejected"}}}};
                    } else if (path == "/get_transaction_pool") {
                        QJsonArray rows;
                        for (auto it = pool.begin(); it != pool.end(); ++it) rows.append(QJsonObject{{"id_hash", it.key()}, {"tx_blob", it.value()}, {"do_not_relay", privateTx.contains(it.key())}});
                        result = {{"status", "OK"}, {"transactions", rows}};
                    } else if (path == "/send_raw_transaction") {
                        ++submissions;
                        const auto hex = request.value("tx_as_hex").toString();
                        if (hex != "aabbcc" && hex != "ddffee") result = {{"status", "Failed"}, {"invalid_input", true}};
                        else { pool[hash(hex.toLatin1())] = hex; result = {{"status", "OK"}}; }
                    }
                    const auto data = QJsonDocument(result).toJson(QJsonDocument::Compact);
                    s->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " + QByteArray::number(data.size()) + "\r\n\r\n" + data);
                    s->disconnectFromHost();
                });
            }
        });
    }
    void extend(int rounds, const QByteArray &label) {
        for (int i = 0; i < rounds * 3; ++i) {
            const int h = chain.size();
            chain.append({{"height", h}, {"hash", hash(label + QByteArray::number(h))}, {"wide_cumulative_difficulty", "0x" + QString::number(h + 1, 16)}, {"prev_hash", chain.last().value("hash")}});
        }
    }
    bool apply(QList<QJsonObject> &destination, const QJsonObject &payload) {
        const auto blocks = payload.value("blocks").toArray();
        if (blocks.size() != 3) return false;
        for (const auto &v : blocks) {
            const auto o = QJsonDocument::fromJson(QByteArray::fromHex(v.toString().toLatin1())).object();
            if (o.value("height").toInteger(-1) != destination.size() || o.value("prev_hash") != destination.last().value("hash")) return false;
            destination.append(o);
        }
        return true;
    }
    QJsonObject rpc(const QString &method, const QJsonObject &params) {
        QJsonObject r{{"status", "OK"}};
        if (method == "get_info") {
            r["nettype"] = nettype; r["height"] = chain.size();
            if (staking >= 0) r["cath_staking_activation_height"] = staking;
            if (rules >= 0) r["cath_rules_version"] = rules;
        }
        else if (method == "get_last_block_header") r["block_header"] = chain.last();
        else if (method == "get_block_header_by_height") {
            int h = params.value("height").toInt(-1); if (h < 0 || h >= chain.size()) return {};
            auto header = chain[h]; if (h == 0 && badGenesis) header["hash"] = QString(64, 'f');
            r["block_header"] = header;
        } else if (method == "get_cath_round") {
            int h = params.value("start_height").toInt(-1);
            if (h < 1 || h + 3 > chain.size() || (h - 1) % 3 || params.value("previous_block") != chain[h - 1].value("hash")) return {};
            QJsonArray blocks; for (int i = h; i < h + 3; ++i) blocks.append(QString::fromLatin1(blob(chain[i])));
            r["blocks"] = blocks; r["transactions"] = QJsonArray{}; r["next_height"] = h + 3; r["last_block"] = chain[h + 2].value("hash");
        } else if (method == "import_cath_round") {
            ++imports; auto copy = chain;
            if (failImport || !apply(copy, params)) return {};
            chain = copy; r["next_height"] = chain.size(); r["last_block"] = chain.last().value("hash");
        } else if (method == "adopt_cath_branch") {
            ++adoptions;
            if (failAdopt || params.value("expected_tip") != chain.last().value("hash")) return {};
            const auto rounds = params.value("rounds").toArray(); if (rounds.isEmpty()) return {};
            const auto first = QJsonDocument::fromJson(QByteArray::fromHex(rounds.first().toObject().value("blocks").toArray().first().toString().toLatin1())).object();
            const auto h = first.value("height").toInt(-1); if (h < 1 || h > chain.size()) return {};
            auto copy = chain.mid(0, h);
            for (const auto &round : rounds) if (!apply(copy, round.toObject())) return {};
            if (copy.last().value("hash") != params.value("candidate_tip") || copy.size() <= chain.size()) return {};
            chain = copy; r["next_height"] = chain.size(); r["last_block"] = chain.last().value("hash");
        } else return {};
        return r;
    }
};
struct HttpResult { int code = 0; QJsonObject value; };
HttpResult get(int port, const QByteArray &path, const QByteArray &body = {}) {
    QNetworkAccessManager net; QNetworkRequest req(QUrl(address(port) + QString::fromLatin1(path)));
    req.setRawHeader("Content-Type", "application/json"); req.setTransferTimeout(4000);
    auto *reply = body.isEmpty() ? net.get(req) : net.post(req, body);
    QSignalSpy done(reply, &QNetworkReply::finished);
    if (!reply->isFinished()) done.wait(5000);
    return {reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), QJsonDocument::fromJson(reply->readAll()).object()};
}
void setup(CathPeer &p, Node &n, int port, int otherPort) {
    p.setListenPort(port); p.setShareEnabled(true);
    p.setPeers({address(otherPort)}); p.setLocalEndpoint(address(n.serverPort()));
}
}
class CathPeerTest : public QObject {
    Q_OBJECT
private slots:
    void exactWorkAndInputLimits() {
        cath_peer::Head a, b;
        QJsonObject o{{"height", 1}, {"hash", QString(64, 'b')}, {"wide_cumulative_difficulty", "0x20000000000001"}};
        QVERIFY(cath_peer::parseHeader(o, a)); o["wide_cumulative_difficulty"] = "0x20000000000000";
        QVERIFY(cath_peer::parseHeader(o, b)); QVERIFY(a.outranks(b)); QVERIFY(!b.outranks(a));
        o["wide_cumulative_difficulty"] = "0xffffffffffffffffffffffffffffffff"; QVERIFY(cath_peer::parseHeader(o, b)); QVERIFY(b.outranks(a));
        o["wide_cumulative_difficulty"] = "0x100000000000000000000000000000000"; QVERIFY(!cath_peer::parseHeader(o, b));
        for (auto invalid : {QString("0x0"), QString("0xzz"), QString("100"), QString("0x-1")}) { o["wide_cumulative_difficulty"] = invalid; QVERIFY(!cath_peer::parseHeader(o, b)); }
        o["wide_cumulative_difficulty"] = "0x1"; o["height"] = 1.5; QVERIFY(!cath_peer::parseHeader(o, b));
        o["height"] = QJsonValue(std::numeric_limits<qint64>::max()); QVERIFY(!cath_peer::parseHeader(o, b));
        cath_peer::Head end{4, QString(64, 'c'), {}}; QJsonObject payload; qint64 next; QString id; qsizetype size;
        QJsonObject round{{"blocks", QJsonArray{"aa", "bb", "cc"}}, {"next_height", 4}, {"last_block", end.hash}};
        QVERIFY(cath_peer::readRound(round, 1, end, payload, next, id, size)); QCOMPARE(size, 6);
        round["transactions"] = QJsonArray{"a"}; QVERIFY(!cath_peer::readRound(round, 1, end, payload, next, id, size));
        round["transactions"] = QJsonArray{}; round["next_height"] = 5; QVERIFY(!cath_peer::readRound(round, 1, end, payload, next, id, size));
        round["next_height"] = 4; round["last_block"] = QString(64, 'd'); QVERIFY(!cath_peer::readRound(round, 1, end, payload, next, id, size));
    }
    void independentPeersSyncAndRelay() {
        Node a, b; a.extend(2, "A");
        CathPeer pa(profile()), pb(profile()); const int aport = freePort(), bport = freePort(); QVERIFY(aport != bport);
        setup(pa, a, aport, bport); setup(pb, b, bport, aport);
        QSignalSpy state(&pb, &CathPeer::stateChanged), relay(&pa, &CathPeer::transactionRelayed);
        QTRY_COMPARE_WITH_TIMEOUT(b.chain.size(), a.chain.size(), 15000);
        QCOMPARE(b.chain.last(), a.chain.last()); QCOMPARE(b.imports, 2);
        const auto id = hash("aabbcc"); a.pool[id] = "aabbcc"; pa.requestRelay();
        QTRY_VERIFY_WITH_TIMEOUT(b.pool.contains(id), 12000);
        QTRY_VERIFY_WITH_TIMEOUT(relay.count() > 0, 10000);
        QVERIFY(relay.last().at(1).toBool());
        const int submissions = b.submissions; pa.requestRelay(); QTest::qWait(400); QCOMPARE(b.submissions, submissions);
        auto status = get(aport, "/?action=tip"); QCOMPARE(status.code, 200);
        QVERIFY(status.value.value("capabilities").toArray().contains("submit"));
        QCOMPARE(get(aport, "/?action=stop_daemon").code, 404);
        QCOMPARE(get(aport, "/json_rpc").code, 404);
        QCOMPARE(get(aport, "/?action=submit", "{\"tx_as_hex\":\"ffff\"}").code, 422);
        QVERIFY(!a.pool.contains(hash("ffff")));
        a.pool[hash("ddffee")] = "ddffee"; a.privateTx.insert(hash("ddffee"));
        const auto publicPool = get(aport, "/?action=pool"); QCOMPARE(publicPool.code, 200);
        const auto transactions = publicPool.value.value("result").toObject().value("transactions").toArray();
        QCOMPARE(transactions.size(), 1); QCOMPARE(transactions.first().toObject().value("id_hash").toString(), id);
        pa.setShareEnabled(false); QCOMPARE(pa.activePort(), 0);
    }
    void atomicForkAndNativeRejection() {
        Node a, b; a.extend(3, "A"); b.extend(2, "B"); b.failAdopt = true;
        const auto original = b.chain;
        CathPeer pa(profile()), pb(profile()); const int ap = freePort(), bp = freePort();
        setup(pa, a, ap, bp); setup(pb, b, bp, ap);
        QTRY_VERIFY_WITH_TIMEOUT(b.adoptions > 0, 15000);
        QCOMPARE(b.chain, original); QCOMPARE(b.imports, 0);
        b.failAdopt = false;
        // Explicit peer configuration refresh clears the bad-peer cooldown.
        pb.setPeers({}); pb.setPeers({address(ap)});
        QTRY_COMPARE_WITH_TIMEOUT(b.chain.size(), a.chain.size(), 15000);
        QCOMPARE(b.chain, a.chain); QCOMPARE(b.adoptions, 2);
    }
    void forkLimitLeavesTheNativeChainUntouched() {
        Node a, b; a.extend(513, "long-fork"); b.extend(2, "original");
        a.chain.last()["wide_cumulative_difficulty"] = "0x100001";
        b.chain.last()["wide_cumulative_difficulty"] = "0x100000";
        const auto original = b.chain;
        CathPeer pa(profile()), pb(profile()); const int ap = freePort(), bp = freePort();
        QSignalSpy state(&pb, &CathPeer::stateChanged);
        setup(pa, a, ap, bp); setup(pb, b, bp, ap);
        auto bounded = [&state] {
            for (const auto &row : state) if (row.at(4).toString().contains("512")) return true;
            return false;
        };
        // A real event loop processes this chain of 513 async round requests
        // without adding QTRY's polling sleep to each network callback.
        QEventLoop loop; QTimer deadline; deadline.setSingleShot(true);
        connect(&pb, &CathPeer::stateChanged, &loop, [&] { if (bounded()) loop.quit(); });
        connect(&deadline, &QTimer::timeout, &loop, &QEventLoop::quit);
        deadline.start(65000);
        if (!bounded()) loop.exec();
        QVERIFY(bounded());
        QCOMPARE(b.chain, original); QCOMPARE(b.adoptions, 0); QCOMPARE(b.imports, 0);
    }
    void publicHttpRejectsAmbiguousBodies() {
        Node node; CathPeer peer(profile()); const int port = freePort();
        setup(peer, node, port, freePort());
        QTRY_COMPARE_WITH_TIMEOUT(get(port, "/?action=tip").code, 200, 3000);
        const int submissions = node.submissions;
        QCOMPARE(get(port, "/?action=submit&action=tip", "{\"tx_as_hex\":\"aabbcc\"}").code, 400);
        QCOMPARE(get(port, "/?action=submit", "{\"tx_as_hex\":\"aabbcc\",\"do_not_relay\":true}").code, 400);
        QCOMPARE(get(port, "/?action=tip", "{}").code, 405);
        QCOMPARE(get(port, "/?action=header&height=-1").code, 400);
        QCOMPARE(get(port, "/?action=round&height=1&parent=wrong").code, 400);
        QTcpSocket raw; raw.connectToHost(QHostAddress::LocalHost, port); QVERIFY(raw.waitForConnected(1000));
        raw.write("POST /?action=submit HTTP/1.1\r\nHost: localhost\r\nContent-Type: application/json\r\nContent-Length: 2\r\nContent-Length: 2\r\n\r\n{}");
        QSignalSpy ready(&raw, &QTcpSocket::readyRead); QVERIFY(ready.wait(2000));
        QVERIFY(raw.readAll().startsWith("HTTP/1.1 400")); QCOMPARE(node.submissions, submissions);
    }
    void mainnetChecksTheNativeStakingField() {
        Node node; const auto mainnet = cath_peer::Network::mainnet();
        node.nettype = "mainnet"; node.staking = mainnet.stakingHeight; node.rules = mainnet.rulesVersion;
        node.chain[0]["hash"] = mainnet.genesis;
        CathPeer peer; const int port = freePort(); setup(peer, node, port, freePort());
        // This case checks local identity. An unrelated unreachable remote
        // peer must not keep the first sync cycle busy when pollNow is called.
        peer.setPeers({});
        QTRY_COMPARE_WITH_TIMEOUT(get(port, "/?action=tip").code, 200, 3000);
        node.staking = 9999; peer.pollNow();
        QTRY_COMPARE_WITH_TIMEOUT(get(port, "/?action=tip").code, 503, 3000);
    }
    void wrongIdentityAndSelfPeerDoNotBecomeReady() {
        Node node; CathPeer peer(profile()); const int port = freePort();
        QSignalSpy state(&peer, &CathPeer::stateChanged);
        setup(peer, node, port, port);
        QTest::qWait(800);
        for (const auto &s : state) QVERIFY(!s.at(0).toBool());
        node.badGenesis = true; peer.pollNow(); QTest::qWait(300);
        QCOMPARE(get(port, "/?action=tip").code, 503);
        peer.setLocalEndpoint("http://192.0.2.1:8080"); peer.pollNow();
        QVERIFY(!state.last().at(0).toBool());
    }
};
QTEST_GUILESS_MAIN(CathPeerTest)
#include "test_cathpeer.moc"
