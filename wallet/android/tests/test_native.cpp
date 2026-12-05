#include "../nativewallet.h"
#include "../cathnetwork.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>

static void serveWallet(QTcpServer &server, std::function<QJsonObject(QString,QJsonObject)> handler)
{
    QObject::connect(&server,&QTcpServer::newConnection,&server,[&server,handler] {
        auto *socket=server.nextPendingConnection();
        QObject::connect(socket,&QTcpSocket::disconnected,socket,&QObject::deleteLater);
        QObject::connect(socket,&QTcpSocket::readyRead,socket,[socket,handler] {
            if (socket->property("answered").toBool()) return;
            const auto data=socket->property("input").toByteArray()+socket->readAll();
            socket->setProperty("input",data);
            const auto end=data.indexOf("\r\n\r\n"); if(end<0)return;
            const auto match=QRegularExpression("Content-Length:\\s*(\\d+)",QRegularExpression::CaseInsensitiveOption).match(QString::fromLatin1(data.left(end)));
            if(!match.hasMatch() || data.size()<end+4+match.captured(1).toInt())return;
            socket->setProperty("answered",true);
            const auto request=QJsonDocument::fromJson(data.mid(end+4)).object();
            const auto result=handler(request.value("method").toString(),request.value("params").toObject());
            const auto body=QJsonDocument(result).toJson(QJsonDocument::Compact);
            socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "+QByteArray::number(body.size())+"\r\n\r\n"+body);
            socket->disconnectFromHost();
        });
    });
}

class NativeProof : public QObject {
    Q_OBJECT
    static QString secret() {
        QString value;
        for (int i=0;i<8;i++) value+=QString::number(QRandomGenerator::system()->generate(),16);
        return value;
    }
    static bool save(const QString &path,const QByteArray &text) {
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly|QIODevice::Truncate)) return false;
        f.setPermissions(QFile::ReadOwner|QFile::WriteOwner);
        return f.write(text)==text.size();
    }
    static QByteArray read(const QString &path) {
        QFile f(path);return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray{};
    }
private slots:
    void paymentRecovery() {
        QTemporaryDir scratch; QVERIFY(scratch.isValid());
        const QString id(64,QLatin1Char('a'));
        const QString metadata=QStringLiteral("exact-approved-signed-bytes");
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost));
        NativeWallet wallet(scratch.path());
        wallet.m_address="test owner"; wallet.rpcPort=server.serverPort();
        wallet.m_networkBlocks=wallet.m_walletBlocks=wallet.m_balanceBlocks=3000;
        wallet.m_syncRequest=true; // isolate polling from the public network
        int state=0, relayCount=0, storeCount=0, scanCount=0;
        bool locallyKnown=false, storeFails=false, selfPayment=false;
        QJsonObject publicResult;
        const auto response=[&] {
            if (state==-1) return QJsonObject{};
            if (state==0) return QJsonObject{{"status","OK"},{"missed_tx",QJsonArray{id}}};
            return QJsonObject{{"status","OK"},{"txs",QJsonArray{QJsonObject{{"tx_hash",id},
                {"in_pool",state==1},{"double_spend_seen",false},{"confirmations",state==1?0:8},{"block_height",2992}}}}};
        };
        wallet.m_testPublicRead=[&](const QString &route,const QJsonObject &body,NativeWallet::Result next) {
            QCOMPARE(route,QStringLiteral("get_transactions"));
            QCOMPARE(body.value("txs_hashes").toArray(),QJsonArray{id});
            next(response());
        };
        serveWallet(server,[&](QString method,QJsonObject p) {
            if (method=="relay_tx") {
                ++relayCount;
                if (p.value("hex").toString()!=metadata) return QJsonObject{{"error",QJsonObject{{"code",-99}}}};
                return QJsonObject{{"error",QJsonObject{{"code",-4},{"message","uncertain transport"}}}};
            }
            if (method=="get_transfer_by_txid") {
                if (!locallyKnown) return QJsonObject{{"error",QJsonObject{{"code",-1}}}};
                if (selfPayment) {
                    const QJsonObject incoming{{"txid",id},{"type","in"}};
                    const QJsonObject outgoing{{"txid",id},{"type",state==1?"pending":"out"}};
                    return QJsonObject{{"result",QJsonObject{{"transfer",incoming},{"transfers",QJsonArray{incoming,outgoing}}}}};
                }
                return QJsonObject{{"result",QJsonObject{{"transfer",QJsonObject{{"txid",id},{"type",state==1?"pending":"out"}}}}}};
            }
            if (method=="scan_tx") { ++scanCount; locallyKnown=true; }
            if (method=="store") {
                ++storeCount;
                if(storeFails) return QJsonObject{{"error",QJsonObject{{"code",-1}}}};
            }
            return QJsonObject{{"result",QJsonObject{}}};
        });
        const auto journal=[&] {
            wallet.pending={{"id",id},{"owner",wallet.m_address},{"metadata",metadata},{"recipient","test recipient"},{"amount","400"}};
            wallet.committed=true; wallet.m_nextPendingCheck=wallet.m_nextRelayAttempt=0;
            wallet.m_forceScan=wallet.m_forceBalance=false;
            return save(scratch.filePath("relay.json"),QJsonDocument(wallet.pending).toJson(QJsonDocument::Compact));
        };
        QVERIFY(journal());
        const auto original=read(scratch.filePath("relay.json"));
        wallet.checkPendingPayment(); QTRY_VERIFY(!wallet.busy());
        QCOMPARE(relayCount,0); QVERIFY(wallet.committed); QCOMPARE(read(scratch.filePath("relay.json")),original);
        wallet.m_nextPendingCheck=0; wallet.maybeRecoverPayment();
        QTRY_COMPARE(relayCount,1); QTRY_VERIFY(!wallet.busy());
        QCOMPARE(read(scratch.filePath("relay.json")),original);
        QVERIFY(wallet.m_status.contains("RPC -4"));
        wallet.m_nextPendingCheck=0; wallet.maybeRecoverPayment(); QTRY_VERIFY(!wallet.busy());
        QCOMPARE(relayCount,1); // backoff, no busy loop
        state=1; locallyKnown=false;
        wallet.checkPendingPayment(); QTRY_VERIFY(!wallet.busy());
        QVERIFY(wallet.committed); QCOMPARE(storeCount,0); QCOMPARE(scanCount,0);
        locallyKnown=true; storeFails=true;
        wallet.checkPendingPayment(); QTRY_VERIFY(!wallet.busy());
        QVERIFY(wallet.committed); QVERIFY(QFile::exists(scratch.filePath("relay.json")));
        storeFails=false;
        wallet.checkPendingPayment(); QTRY_VERIFY(!wallet.busy());
        QVERIFY(wallet.pending.isEmpty()); QVERIFY(!wallet.committed);
        QVERIFY(!QFile::exists(scratch.filePath("relay.json"))); QCOMPARE(wallet.m_lastTx,id); QCOMPARE(relayCount,1);
        QVERIFY(journal()); state=-1;
        wallet.maybeRecoverPayment(); QTRY_VERIFY(!wallet.busy());
        QVERIFY(wallet.committed); QCOMPARE(relayCount,1);
        state=2; locallyKnown=false;
        wallet.checkPendingPayment(); QTRY_VERIFY(!wallet.busy());
        QCOMPARE(scanCount,1); QVERIFY(wallet.pending.isEmpty()); QCOMPARE(relayCount,1);
        QVERIFY(journal()); selfPayment=true; locallyKnown=true; state=1;
        wallet.checkPendingPayment(); QTRY_VERIFY(!wallet.busy());
        QVERIFY(wallet.pending.isEmpty()); QCOMPARE(scanCount,1); QCOMPARE(relayCount,1);
        QVERIFY(journal()); locallyKnown=false; state=2;
        wallet.checkPendingPayment(); QTRY_VERIFY(!wallet.busy());
        QVERIFY(wallet.pending.isEmpty()); QCOMPARE(scanCount,2); QCOMPARE(relayCount,1);
        const QJsonObject incomingOnly{{"transfer",QJsonObject{{"txid",id},{"type","in"}}},
            {"transfers",QJsonArray{QJsonObject{{"txid",QString(64,'b')},{"type","out"}}}}};
        QVERIFY(!NativeWallet::hasOutgoingTransfer(id,incomingOnly));
        auto r=response(); QCOMPARE(NativeWallet::verifiedPendingState(id,r),2);
        auto tx=r["txs"].toArray().first().toObject(); tx["tx_hash"]=QString(64,'b');r["txs"]=QJsonArray{tx};
        QCOMPARE(NativeWallet::verifiedPendingState(id,r),-1);
        tx["tx_hash"]=id;tx["double_spend_seen"]=true;r["txs"]=QJsonArray{tx};
        QCOMPARE(NativeWallet::verifiedPendingState(id,r),-1);
        tx.remove("double_spend_seen");r["txs"]=QJsonArray{tx};
        QCOMPARE(NativeWallet::verifiedPendingState(id,r),-1);
        QCOMPARE(NativeWallet::verifiedPendingState(id,{}),-1);
        wallet.syncTimer.stop();
    }
    void addressBook() {
        QTemporaryDir scratch; QVERIFY(scratch.isValid());
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost));
        NativeWallet wallet(scratch.path()); wallet.m_address="owner";wallet.rpcPort=server.serverPort();
        const QString address=QStringLiteral("C7joMjhQMdzePnw3Wwe2vcSgZKWpfUNeW6NyKzG8M6bgeTnznJZQX6bjSUaHDoJ97bVdcWg3zSqHkjM8oUgRrqQB5Netzjn");
        QJsonArray rows; int writes=0,stores=0; bool valid=true,failStore=false,malformed=false;
        serveWallet(server,[&](QString method,QJsonObject p) {
            QJsonObject result;
            // Real wallet-rpc omits entries for an empty native address book.
            if(method=="get_address_book") {
                if(malformed) result["entries"]=QJsonObject{};
                else if(!rows.isEmpty()) result["entries"]=rows;
            }
            if(method=="validate_address")result={{"valid",valid},{"nettype",valid?"mainnet":"testnet"}};
            if(method=="add_address_book") { ++writes;rows.append(QJsonObject{{"index",rows.size()},{"description",p["description"]},{"address",p["address"]}}); }
            if(method=="edit_address_book") { ++writes;rows[p["index"].toInt()]=QJsonObject{{"index",p["index"]},{"description",p["description"]},{"address",p["address"]}}; }
            if(method=="delete_address_book") { ++writes;rows.removeAt(p["index"].toInt()); }
            if(method=="store") { ++stores;if(failStore)return QJsonObject{{"error",QJsonObject{{"code",-1}}}}; }
            return QJsonObject{{"result",result}};
        });
        QSignalSpy saved(&wallet,&NativeWallet::contactSaved);
        wallet.loadContacts();QTRY_VERIFY(!wallet.busy());QVERIFY(wallet.m_contacts.isEmpty());
        QVERIFY(wallet.m_contactsStatus.isEmpty());QVERIFY(!wallet.m_contactsSavePending);
        wallet.saveContact("Příjemce",address);QTRY_VERIFY(!wallet.busy());
        QCOMPARE(writes,1);QCOMPARE(stores,1);QCOMPARE(saved.count(),1);QCOMPARE(wallet.m_contacts.size(),1);
        QCOMPARE(wallet.m_contacts.first().toMap()["name"].toString(),QStringLiteral("Příjemce"));
        wallet.saveContact("Duplicitní",address);QVERIFY(!wallet.busy());QCOMPARE(writes,1);
        wallet.saveContact("Upravené jméno",address,0);QTRY_VERIFY(!wallet.busy());QCOMPARE(writes,2);QCOMPARE(saved.count(),2);
        valid=false;wallet.saveContact("Jiná síť",address,0);QTRY_VERIFY(!wallet.busy());QCOMPARE(writes,2);
        valid=true;failStore=true;wallet.saveContact("Změna bez zápisu",address,0);QTRY_VERIFY(!wallet.busy());
        QCOMPARE(saved.count(),2);QVERIFY(wallet.m_contactsStatus.contains("disku"));
        QVERIFY(wallet.m_contactsSavePending);
        const auto editsBeforeRetry=writes,storesBeforeRetry=stores;
        wallet.deleteContact(0,address);wallet.saveContact("Must wait",address,0);
        QCOMPARE(writes,editsBeforeRetry);QCOMPARE(rows.size(),1);
        failStore=false;
        wallet.retryContactsStore();QTRY_VERIFY(!wallet.busy());
        QCOMPARE(writes,editsBeforeRetry);QCOMPARE(stores,storesBeforeRetry+1);
        QCOMPARE(saved.count(),3);QVERIFY(!wallet.m_contactsSavePending);
        // A malformed explicit entries value must not erase a verified list.
        malformed=true;wallet.loadContacts();QTRY_VERIFY(!wallet.busy());
        QCOMPARE(wallet.m_contacts.size(),1);QVERIFY(wallet.m_contactsStatus.contains("ověřit"));
        malformed=false;
        wallet.deleteContact(0,"wrong");QVERIFY(!wallet.busy());QCOMPARE(rows.size(),1);
        failStore=true;
        wallet.deleteContact(0,address);QTRY_VERIFY(!wallet.busy());
        QVERIFY(rows.isEmpty());QVERIFY(wallet.m_contacts.isEmpty());
        QVERIFY(wallet.m_contactsSavePending);QCOMPARE(saved.count(),3);
        const auto deletesBeforeRetry=writes,deleteStoresBeforeRetry=stores;
        failStore=false;wallet.retryContactsStore();QTRY_VERIFY(!wallet.busy());
        QCOMPARE(writes,deletesBeforeRetry);QCOMPARE(stores,deleteStoresBeforeRetry+1);
        QCOMPARE(saved.count(),4);QVERIFY(!wallet.m_contactsSavePending);
        QVERIFY(wallet.m_contacts.isEmpty());QVERIFY(wallet.m_contactsStatus.contains("odstraněný"));
        wallet.saveContact("",address);QVERIFY(!wallet.busy());QVERIFY(rows.isEmpty());
        // A failed store after add is retried as store, never as a second add.
        failStore=true;wallet.saveContact("Known",address);QTRY_VERIFY(!wallet.busy());
        QVERIFY(wallet.m_contactsSavePending);QCOMPARE(rows.size(),1);
        const auto addsBeforeRetry=writes,addStoresBeforeRetry=stores;
        wallet.saveContact("Known",address);QCOMPARE(writes,addsBeforeRetry);
        failStore=false;wallet.retryContactsStore();QTRY_VERIFY(!wallet.busy());
        QCOMPARE(writes,addsBeforeRetry);QCOMPARE(stores,addStoresBeforeRetry+1);
        QCOMPARE(rows.size(),1);QCOMPARE(wallet.m_contacts.size(),1);
        QVERIFY(!wallet.m_contactsSavePending);QCOMPARE(saved.count(),5);
        wallet.lock();QVERIFY(wallet.m_contacts.isEmpty());QVERIFY(!wallet.m_contactsSavePending);
    }
    void nativeSynchronization() {
        QTemporaryDir scratch;
        QVERIFY(scratch.isValid());
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        NativeWallet wallet(scratch.path());
        wallet.m_address = QStringLiteral("test wallet");
        wallet.m_networkBlocks = wallet.m_walletBlocks = wallet.m_balanceBlocks = 1485;
        wallet.m_balance = QStringLiteral("150000000");
        wallet.m_unlocked = wallet.m_balance;
        wallet.rpcPort = server.serverPort();
        QStringList methods;
        qint64 height = 1485;
        bool failRefresh = false;
        bool failBalance = false;
        bool remainBehind = false;
        connect(&server, &QTcpServer::newConnection, &server, [&] {
            auto *socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                QByteArray data = socket->property("request").toByteArray() + socket->readAll();
                socket->setProperty("request", data);
                const auto headerEnd = data.indexOf("\r\n\r\n");
                if (headerEnd < 0) return;
                const QRegularExpression length(QStringLiteral("Content-Length:\\s*(\\d+)"), QRegularExpression::CaseInsensitiveOption);
                const auto match = length.match(QString::fromLatin1(data.left(headerEnd)));
                if (!match.hasMatch() || data.size() < headerEnd + 4 + match.captured(1).toInt()) return;
                const auto req = QJsonDocument::fromJson(data.mid(headerEnd + 4)).object();
                const QString method = req.value("method").toString();
                methods.append(method);
                QJsonObject result, error;
                if (method == "get_height") result = {{"height", height}};
                else if (method == "refresh") {
                    if (failRefresh) error = {{"code",-1},{"message","QA refresh failure"}};
                    else {
                        if (!remainBehind) height = 1495;
                        result = {{"blocks_fetched", 10},{"received_money",true}};
                    }
                } else if (method == "get_balance") {
                    if (failBalance) error = {{"code",-1},{"message","QA balance failure"}};
                    else result = {{"balance",qint64(14999999999318610LL)},{"unlocked_balance",qint64(0)}};
                } else if (method == "get_transfers") {
                    result = {{"in",QJsonArray{}},{"out",QJsonArray{}},{"pending",QJsonArray{}},{"pool",QJsonArray{}}};
                } else if (method == "incoming_transfers") {
                    result = {{"transfers",QJsonArray{}}};
                }
                const auto body = QJsonDocument(error.isEmpty()?QJsonObject{{"result",result}}:QJsonObject{{"error",error}}).toJson(QJsonDocument::Compact);
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
                              + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
        QVERIFY(wallet.syncReady());
        wallet.m_syncRequest=true;
        wallet.syncAtCount(1495);
        QVERIFY(!wallet.syncReady());
        QTRY_VERIFY(!wallet.m_syncRequest);
        QVERIFY(wallet.syncReady());
        QCOMPARE(wallet.scannedBlocks(),qint64(1495));
        QCOMPARE(methods,QStringList({"get_height","refresh","get_height","get_balance","get_transfers","get_attribute","incoming_transfers","store"}));
        QCOMPARE(wallet.m_unlocked,QStringLiteral("0"));
        wallet.syncTimer.stop();
        methods.clear();
        // Manual refresh must scan even when both heights are equal.
        wallet.m_forceScan=wallet.m_forceBalance=true;
        wallet.m_syncRequest=true;
        failRefresh=true;
        wallet.syncAtCount(1495);
        QTRY_VERIFY(!wallet.m_syncRequest);
        QVERIFY(!wallet.syncReady());
        QVERIFY(wallet.m_syncStatus.contains("RPC -1"));
        QVERIFY(!wallet.busy());
        QCOMPARE(methods.count("refresh"),1);
        QCOMPARE(methods.count("get_balance"),0);
        const auto before=methods.size();
        wallet.prepare(QStringLiteral("C")+QString(94,QLatin1Char('A')),QStringLiteral("1"));
        QCOMPARE(methods.size(),before);
        wallet.syncTimer.stop();
        failRefresh=false;failBalance=true;methods.clear();
        wallet.m_syncRequest=true;
        wallet.syncAtCount(1495);
        QTRY_VERIFY(!wallet.m_syncRequest);
        QVERIFY(!wallet.syncReady());
        QVERIFY(!wallet.busy());
        QCOMPARE(methods.count("refresh"),1);
        QCOMPARE(methods.count("get_balance"),1);
        wallet.syncTimer.stop();
        failBalance=false;methods.clear();height=1494;remainBehind=true;
        wallet.m_syncRequest=true;
        wallet.syncAtCount(1495);
        QTRY_VERIFY(!wallet.m_syncRequest);
        QVERIFY(!wallet.syncReady());
        QCOMPARE(methods.count("get_balance"),0);
        wallet.syncTimer.stop();
        remainBehind=false;methods.clear();
        wallet.m_syncRequest=true;
        wallet.syncAtCount(1495);
        QTRY_VERIFY(!wallet.m_syncRequest);
        QVERIFY(wallet.syncReady());
        wallet.syncTimer.stop();
        QCOMPARE(methods.count("refresh"),1);
        QCOMPARE(methods.count("relay_tx"),0);
    }

    void genesisMigrationPreview() {
        QTemporaryDir scratch;
        QVERIFY(scratch.isValid());
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        NativeWallet wallet(scratch.path());
        const QString founder = QString::fromLatin1(cath_mainnet::founder);
        const QString genesis = QString::fromLatin1(cath_mainnet::genesis_transaction);
        const QString input(64, QLatin1Char('b')), txid(64, QLatin1Char('a'));
        constexpr qint64 principal = 15000000000000000LL, fee = 12345;
        wallet.m_address = founder;
        wallet.m_networkBlocks = wallet.m_walletBlocks = wallet.m_balanceBlocks = 1429;
        wallet.rpcPort = server.serverPort();
        QStringList methods;
        QJsonObject sweepRequest;
        bool wrongInput = false, spent = false;
        int chainSpent=0;
        wallet.m_testPublicRead=[&](const QString &route,const QJsonObject &body,NativeWallet::Result next) {
            if (route=="is_key_image_spent" && body.value("key_images").toArray()==QJsonArray{input})
                next({{"status","OK"},{"spent_status",QJsonArray{chainSpent}}});
            else next({});
        };
        connect(&server, &QTcpServer::newConnection, &server, [&] {
            auto *socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                QByteArray data = socket->property("request").toByteArray() + socket->readAll();
                socket->setProperty("request", data);
                const auto headerEnd = data.indexOf("\r\n\r\n");
                if (headerEnd < 0) return;
                const QRegularExpression length(QStringLiteral("Content-Length:\\s*(\\d+)"), QRegularExpression::CaseInsensitiveOption);
                const auto match = length.match(QString::fromLatin1(data.left(headerEnd)));
                if (!match.hasMatch() || data.size() < headerEnd + 4 + match.captured(1).toInt()) return;
                const auto req = QJsonDocument::fromJson(data.mid(headerEnd + 4)).object();
                const QString method = req.value("method").toString();
                methods.append(method);
                QJsonObject response;
                if (method == "incoming_transfers") {
                    QJsonObject output{{"tx_hash",genesis},{"key_image",input},{"amount",principal},
                                       {"block_height",0},{"spent",spent},{"unlocked",true},{"frozen",false}};
                    response.insert("transfers",QJsonArray{output});
                } else if (method == "sweep_dust") {
                    sweepRequest = req.value("params").toObject();
                    response = {{"tx_hash_list",QJsonArray{txid}},
                                {"tx_metadata_list",QJsonArray{"abcd"}},
                                {"amount_list",QJsonArray{principal-fee}},
                                {"fee_list",QJsonArray{fee}},
                                {"spent_key_images_list",QJsonArray{QJsonObject{{"key_images",QJsonArray{
                                    wrongInput ? QString(64,QLatin1Char('c')) : input}}}}}};
                }
                const auto body = QJsonDocument(QJsonObject{{"result",response}}).toJson(QJsonDocument::Compact);
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
                              + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
        wallet.prepareGenesisMigration();
        QTRY_VERIFY(!wallet.busy());
        QCOMPARE(wallet.review().value("kind").toString(),QStringLiteral("genesis-migration"));
        QCOMPARE(wallet.review().value("recipient").toString(),founder);
        QCOMPARE(wallet.review().value("id").toString(),txid);
        QVERIFY(sweepRequest.value("do_not_relay").toBool());
        QVERIFY(sweepRequest.value("get_tx_metadata").toBool());
        QCOMPARE(methods.count(QStringLiteral("relay_tx")),0);
        wallet.cancelReview();
        QVERIFY(wallet.review().isEmpty());
        wrongInput = true;
        wallet.prepareGenesisMigration();
        QTRY_VERIFY(!wallet.busy());
        QVERIFY(wallet.review().isEmpty());
        const int sweeps = methods.count(QStringLiteral("sweep_dust"));
        spent = true;
        wallet.prepareGenesisMigration();
        QTRY_VERIFY(!wallet.busy());
        QVERIFY(wallet.review().isEmpty());
        QCOMPARE(methods.count(QStringLiteral("sweep_dust")),sweeps);
        spent=false;chainSpent=1;
        wallet.prepareGenesisMigration();
        QTRY_VERIFY(!wallet.busy());
        QVERIFY(wallet.review().isEmpty());
        QCOMPARE(methods.count(QStringLiteral("sweep_dust")),sweeps);
        wallet.m_address = QStringLiteral("different wallet");
        wallet.prepareGenesisMigration();
        QVERIFY(wallet.review().isEmpty());
        QCOMPARE(methods.count(QStringLiteral("sweep_dust")),sweeps);
        QCOMPARE(methods.count(QStringLiteral("relay_tx")),0);
    }

    void genesisRecovery() {
        QTemporaryDir scratch;
        QVERIFY(scratch.isValid());
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        NativeWallet wallet(scratch.path());
        const QString founder=QString::fromLatin1(cath_mainnet::founder);
        const QString id(64,QLatin1Char('a')), input(64,QLatin1Char('b'));
        const QString migration=QString::fromLatin1(cath_mainnet::founder_migration);
        constexpr qint64 principal=15000000000000000LL, fee=681390;
        bool scanned=false;
        QVERIFY(save(scratch.filePath("cath"),"encrypted-test-cache"));
        wallet.m_address=founder;
        wallet.rpcPort=server.serverPort();
        QStringList methods;
        int chainSpent=0;
        bool found=false;
        wallet.m_testPublicRead=[&](const QString &route,const QJsonObject &request,NativeWallet::Result next) {
            if (route=="get_transactions") {
                if (request.value("txs_hashes").toArray()==QJsonArray{migration}) {
                    const QJsonObject decoded{{"version",2},{"vin",QJsonArray{QJsonObject{{"key",QJsonObject{{"amount",principal},{"k_image",input},{"key_offsets",QJsonArray{0}}}}}}},{"vout",QJsonArray{QJsonObject{},QJsonObject{}}},{"rct_signatures",QJsonObject{{"txnFee",fee}}}};
                    const QJsonObject tx{{"tx_hash",migration},{"in_pool",false},{"double_spend_seen",false},{"confirmations",25},{"block_height",1485},{"as_json",QString::fromUtf8(QJsonDocument(decoded).toJson(QJsonDocument::Compact))}};
                    qint64 amount=0;
                    QVERIFY(NativeWallet::matchesFounderMigration(tx,input,amount));
                    QCOMPARE(amount,principal-fee);
                    QVERIFY(!NativeWallet::matchesFounderMigration(tx,QString(64,QLatin1Char('c')),amount));
                    next({{"status","OK"},{"txs",QJsonArray{tx}}});
                } else if (found) next({{"status","OK"},{"txs",QJsonArray{QJsonObject{{"tx_hash",id},{"in_pool",false},{"confirmations",16},{"double_spend_seen",false}}}}});
                else next({{"status","OK"},{"missed_tx",QJsonArray{id}}});
            } else if (route=="is_key_image_spent") next({{"status","OK"},{"spent_status",QJsonArray{chainSpent}}});
            else next({});
        };
        connect(&server,&QTcpServer::newConnection,&server,[&] {
            auto *socket=server.nextPendingConnection();
            connect(socket,&QTcpSocket::disconnected,socket,&QObject::deleteLater);
            connect(socket,&QTcpSocket::readyRead,socket,[&,socket] {
                QByteArray data=socket->property("request").toByteArray()+socket->readAll();
                socket->setProperty("request",data);
                auto end=data.indexOf("\r\n\r\n");if(end<0)return;
                auto match=QRegularExpression("Content-Length:\\s*(\\d+)",QRegularExpression::CaseInsensitiveOption).match(QString::fromLatin1(data.left(end)));
                if(!match.hasMatch() || data.size()<end+4+match.captured(1).toInt())return;
                const auto request=QJsonDocument::fromJson(data.mid(end+4)).object();
                const QString method=request.value("method").toString();
                methods.append(method);
                QJsonObject result;
                if(method=="scan_tx") {
                    QCOMPARE(request.value("params").toObject().value("txids").toArray(),QJsonArray{migration});
                    scanned=true;
                }
                if(method=="incoming_transfers") {
                    QJsonArray rows{QJsonObject{{"tx_hash",QString::fromLatin1(cath_mainnet::genesis_transaction)},{"key_image",input},{"amount",principal},{"block_height",0},{"spent",scanned}}};
                    if (scanned) rows.append(QJsonObject{{"tx_hash",migration},{"amount",principal-fee},{"block_height",1485},{"spent",false}});
                    if (scanned) {
                        QVERIFY(NativeWallet::verifiedFounderOutputs(rows,input,principal-fee));
                        QVERIFY(!NativeWallet::verifiedFounderOutputs(rows,input,principal-fee+1));
                    }
                    result={{"transfers",rows}};
                }
                const auto body=QJsonDocument(QJsonObject{{"result",result}}).toJson(QJsonDocument::Compact);
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "+QByteArray::number(body.size())+"\r\n\r\n"+body);
                socket->disconnectFromHost();
            });
        });
        wallet.pending={{"kind","genesis-migration"},{"owner",founder},{"recipient",founder},{"id",id},{"metadata","abcd"}};
        wallet.committed=true;
        const QByteArray journal=QJsonDocument(wallet.pending).toJson(QJsonDocument::Compact);
        QVERIFY(save(scratch.filePath("relay.json"),journal));
        wallet.send(); // must check, never relay an uncertain founder migration
        QTRY_VERIFY(!wallet.busy());
        QVERIFY(wallet.committed);
        QVERIFY(QFile::exists(scratch.filePath("relay.json")));
        QCOMPARE(methods.count("relay_tx"),0);
        chainSpent=1;
        // Hold normal polling so the test cannot contact the public gateway.
        wallet.m_syncRequest=true;
        wallet.send();
        QTRY_VERIFY(!wallet.busy());
        QVERIFY(!wallet.committed);
        QVERIFY(wallet.pending.isEmpty());
        QVERIFY(!QFile::exists(scratch.filePath("relay.json")));
        QCOMPARE(read(scratch.filePath("relay-genesis-"+id+".json")),journal);
        QCOMPARE(methods.count("rescan_blockchain"),0);
        QCOMPARE(methods.count("scan_tx"),1);
        QVERIFY(scanned);
        QCOMPARE(wallet.m_lastTx,migration);
        QCOMPARE(methods.count("store"),2);
        const auto backups=QDir(scratch.path()).entryList({"cath.before-genesis-scan-*"},QDir::Files);
        QCOMPARE(backups.size(),1);
        QCOMPARE(read(scratch.filePath(backups.first())),QByteArray("encrypted-test-cache"));
        QCOMPARE(methods.count("relay_tx"),0);
        wallet.syncTimer.stop();
    }

    void batchPayment() {
        QTemporaryDir scratch;
        QVERIFY(scratch.isValid());
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        NativeWallet wallet(scratch.path());
        const QString first = QStringLiteral("C") + QString(94, QLatin1Char('A'));
        const QString second = QStringLiteral("C") + QString(94, QLatin1Char('B'));
        const QString transaction(64, QLatin1Char('a'));
        wallet.m_address = QStringLiteral("test wallet");
        wallet.m_networkBlocks = wallet.m_walletBlocks = wallet.m_balanceBlocks = 1429;
        wallet.rpcPort = server.serverPort();
        QList<QString> methods;
        QJsonObject requested;
        bool wrongAmounts = false;
        bool addressValid = true;
        connect(&server, &QTcpServer::newConnection, &server, [&] {
            auto *socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                QByteArray data = socket->property("request").toByteArray() + socket->readAll();
                socket->setProperty("request", data);
                const auto headerEnd = data.indexOf("\r\n\r\n");
                if (headerEnd < 0) return;
                static const QRegularExpression length(QStringLiteral("Content-Length:\\s*(\\d+)"),
                                                       QRegularExpression::CaseInsensitiveOption);
                const auto match = length.match(QString::fromLatin1(data.left(headerEnd)));
                if (!match.hasMatch() || data.size() < headerEnd + 4 + match.captured(1).toInt()) return;

                const auto request = QJsonDocument::fromJson(data.mid(headerEnd + 4)).object();
                const auto method = request.value("method").toString();
                methods.append(method);
                QJsonObject response;
                if (method == "validate_address") {response.insert("valid",addressValid);response.insert("nettype","mainnet");}
                if (method == "transfer") {
                    requested = request.value("params").toObject();
                    response = {{"tx_hash", transaction}, {"tx_metadata", "test-only"},
                                {"amount", 425000000}, {"fee", 12345},
                                {"amounts_by_dest", QJsonObject{{"amounts", wrongAmounts
                                    ? QJsonArray{275000001, 149999999} : QJsonArray{275000000, 150000000}}}}};
                }
                if (method == "relay_tx") response.insert("tx_hash", transaction);
                const auto body = QJsonDocument(QJsonObject{{"result", response}}).toJson(QJsonDocument::Compact);
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
                              + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });

        wallet.prepareBatch(first + ";1,5\n" + first + ";2.75");
        QVERIFY(wallet.review().isEmpty());
        QVERIFY(methods.isEmpty());
        wallet.prepareBatch(first + ";0.123456789\n" + second + ";2.75");
        QVERIFY(wallet.review().isEmpty());
        QVERIFY(methods.isEmpty());

        addressValid=false;
        wallet.prepare(first,"1.5");
        QTRY_VERIFY(!wallet.busy());
        QCOMPARE(methods.count(QStringLiteral("validate_address")),1);
        QCOMPARE(methods.count(QStringLiteral("transfer")),0);
        QVERIFY(wallet.review().isEmpty());
        methods.clear();
        addressValid=true;
        const QString valid = first + ";1,5\r\n" + second + ",2.75\n";
        wrongAmounts = true;
        wallet.prepareBatch(valid);
        QTRY_VERIFY(!wallet.busy());
        QVERIFY(wallet.review().isEmpty());
        QCOMPARE(methods.count(QStringLiteral("transfer")), 1);
        QCOMPARE(methods.count(QStringLiteral("relay_tx")), 0);

        wrongAmounts = false;
        wallet.prepareBatch(valid);
        QTRY_VERIFY(!wallet.busy());
        const auto review = wallet.review();
        QCOMPARE(review.value("kind").toString(), QStringLiteral("batch"));
        QCOMPARE(review.value("recipients").toList().size(), 2);
        QCOMPARE(review.value("id").toString(), transaction);
        QVERIFY(requested.value("do_not_relay").toBool());
        QVERIFY(requested.value("get_tx_metadata").toBool());
        const auto destinations = requested.value("destinations").toArray();
        QCOMPARE(destinations.size(), 2);
        QCOMPARE(destinations.at(0).toObject().value("address").toString(), first);
        QCOMPARE(destinations.at(0).toObject().value("amount").toInteger(), 150000000);
        QCOMPARE(destinations.at(1).toObject().value("address").toString(), second);
        QCOMPARE(destinations.at(1).toObject().value("amount").toInteger(), 275000000);
        QCOMPARE(methods.count(QStringLiteral("relay_tx")), 0);
        QVERIFY(!QFile::exists(scratch.filePath("relay.json")));

        wallet.send();
        QTRY_VERIFY(wallet.review().isEmpty());
        QCOMPARE(methods.count(QStringLiteral("relay_tx")), 1);
        QCOMPARE(methods.count(QStringLiteral("transfer_split")), 0);
        QVERIFY(!QFile::exists(scratch.filePath("relay.json")));
    }
    void mainnetHistory() {
        const QString id = QStringLiteral("bad7645db19a3ca35b1ee2bef4fdca4dc341a78d73585fbaa96ebc332433a435");
        const qint64 amount = 15000000000000000LL;
        const QJsonObject owned{{"block_height", 0}, {"tx_hash", id}, {"amount", amount}, {"spent", true}};
        QJsonArray incoming;
        for (int h = 1; h <= 61; ++h)
            incoming.append(QJsonObject{{"height", h}, {"txid", QString::number(h)}, {"timestamp", h}, {"amount", 42}});
        const QJsonObject pending{{"height", 0}, {"txid", "unconfirmed"}, {"timestamp", 80}};
        const QJsonObject emptyHeight{{"txid", "pending-out"}, {"timestamp", 79}};
        QJsonObject transfers{{"in", incoming}, {"pool", QJsonArray{pending}}, {"pending", QJsonArray{emptyHeight}}};
        const auto history = NativeWallet::transferHistory(transfers, {owned});
        QCOMPARE(history.size(), 64);
        QCOMPARE(history.at(0).toMap()["height"].toLongLong(), -1LL);
        QCOMPARE(history.at(1).toMap()["height"].toLongLong(), -1LL);
        QCOMPARE(history.at(2).toMap()["height"].toLongLong(), 61LL);
        const auto first = history.last().toMap();
        QCOMPARE(first["kind"].toString(), QStringLiteral("Genesis"));
        QCOMPARE(first["height"].toLongLong(), 0LL);
        QCOMPARE(first["id"].toString(), id);
        QVERIFY(!first["amount"].toString().isEmpty());
        const QJsonObject other{{"block_height", 0}, {"tx_hash", "other"}, {"amount", amount}};
        QVERIFY(NativeWallet::transferHistory({}, {other}).isEmpty());
        QVERIFY(NativeWallet::transferHistory({}, {}).isEmpty());
        incoming.append(QJsonObject{{"height", 0}, {"txid", id}, {"amount", amount}});
        transfers["in"] = incoming;
        QCOMPARE(NativeWallet::transferHistory(transfers, {owned}), history);
        QCOMPARE(NativeWallet::transferHistory(transfers, {}), history);
        const auto verified=NativeWallet::transferHistory(transfers,{owned},65);
        QCOMPARE(verified.at(0).toMap()["confirmations"].toLongLong(),0LL);
        QCOMPARE(verified.at(1).toMap()["confirmations"].toLongLong(),0LL);
        QCOMPARE(verified.at(2).toMap()["confirmations"].toLongLong(),4LL);
        QCOMPARE(verified.at(2).toMap()["maturityRemaining"].toLongLong(),6LL);
        QCOMPARE(verified.last().toMap()["confirmations"].toLongLong(),65LL);
        const QString sender=QStringLiteral("C")+QString(94,u'A'), receiver=QStringLiteral("C")+QString(94,u'B');
        const QString txid(64,u'c');
        QJsonObject sent{{"height",63},{"txid",txid},{"type","out"},{"timestamp",10},{"address",sender},{"amount",700000000},{"fee",12000},
                         {"destinations",QJsonArray{QJsonObject{{"address",receiver},{"amount",300000000}},
                                                     QJsonObject{{"address",sender},{"amount",400000000}}}}};
        QJsonObject received{{"height",63},{"txid",QString(64,u'd')},{"type","in"},{"timestamp",9},{"address",receiver},{"amount",300000000}};
        auto routes=NativeWallet::transferHistory({{"out",QJsonArray{sent}},{"in",QJsonArray{received}}},{},65);
        QCOMPARE(routes.at(0).toMap()["sourceAddress"].toString(),sender);
        const auto recipients=routes.at(0).toMap()["destinations"].toList();
        QCOMPARE(recipients.size(),2);
        QCOMPARE(recipients.at(0).toMap()["address"].toString(),receiver);
        QVERIFY(!routes.at(0).toMap()["fee"].toString().isEmpty());
        QVERIFY(routes.at(1).toMap()["sourceAddress"].toString().isEmpty());
        QCOMPARE(routes.at(1).toMap()["destinations"].toList().first().toMap()["address"].toString(),receiver);
        auto missing=sent;missing.remove("destinations");
        const QJsonObject saved{{txid,QJsonObject{{"owner",sender},{"destinations",sent.value("destinations")}}}};
        routes=NativeWallet::transferHistory({{"out",QJsonArray{missing}}},{},65,saved);
        QCOMPARE(routes.first().toMap()["destinations"].toList().size(),2);
        QCOMPARE(routes.first().toMap()["destinationSource"].toString(),QStringLiteral("local"));
        routes=NativeWallet::transferHistory({{"out",QJsonArray{missing}}},{},65);
        QVERIFY(routes.first().toMap()["destinations"].toList().isEmpty());
        const QJsonObject mining{{"height",64},{"txid","mine"},{"type","block"},{"locked",true}};
        const QJsonObject outgoing{{"height",63},{"txid","sent"},{"type","out"}};
        const QJsonObject failed{{"txid","failed"},{"type","failed"}};
        const auto cases=NativeWallet::transferHistory({{"in",QJsonArray{mining}},{"out",QJsonArray{outgoing}},{"failed",QJsonArray{failed}}},{},65);
        QCOMPARE(cases.size(),3);
        QCOMPARE(cases.at(0).toMap()["maturityRemaining"].toLongLong(),59LL);
        QCOMPARE(cases.at(1).toMap()["confirmations"].toLongLong(),2LL);
        QCOMPARE(cases.at(2).toMap()["confirmations"].toLongLong(),0LL);
        QVERIFY(cases.at(2).toMap()["failed"].toBool());
    }
    void recovery() {
        QTemporaryDir scratch; QVERIFY(scratch.isValid());
        auto pw=secret();
        NativeWallet first(scratch.filePath("first"));
        first.access(pw);
        QTRY_VERIFY_WITH_TIMEOUT(!first.busy(),80000);
        QVERIFY2(first.isOpen(),qPrintable(first.property("status").toString()));
        first.reveal("incorrect");QVERIFY(first.words().isEmpty());
        first.reveal(pw); first.hideWords();
        QTest::qWait(400);QVERIFY(first.words().isEmpty());
        first.reveal(pw);QTRY_VERIFY_WITH_TIMEOUT(!first.words().isEmpty(),8000);
        auto phrase=first.words();
        const auto count=phrase.split(' ',Qt::SkipEmptyParts).size();
        QVERIFY(count==25);
        auto addr=first.property("address").toString();
        QTRY_VERIFY_WITH_TIMEOUT(first.words().isEmpty(),33000);
        first.lock();QVERIFY(!first.isOpen());
        NativeWallet second(scratch.filePath("restored"));
        second.access(secret(),phrase);phrase.fill(QChar(0));phrase.clear();pw.fill(QChar(0));pw.clear();
        QTRY_VERIFY_WITH_TIMEOUT(!second.busy(),80000);
        QVERIFY2(second.isOpen(),qPrintable(second.property("status").toString()));
        QVERIFY(second.property("address").toString()==addr);
        qInfo("Native recovery verified: 25 words, password check, dismissal, timeout, restored address.");
    }
    void genesisAddressProof() {
        QTemporaryDir scratch;
        QVERIFY(scratch.isValid());
        NativeWallet book(scratch.filePath("qa-wallet"));
        const auto pw = secret();
        book.access(pw);
        QTRY_VERIFY_WITH_TIMEOUT(!book.busy(),80000);
        QVERIFY2(book.isOpen(),qPrintable(book.property("status").toString()));
        const auto address = book.property("address").toString();
        const auto message = QStringLiteral("CATH-GENESIS-ADDRESS-CONTROL/1|699935a24cc576ea28fce38dfe5bd2ad3dc3ca6454d75be6d0dacb7d55326ddb|") + address;
        QCOMPARE(book.genesisMessage(),message);
        book.signGenesisAddress("incorrect");
        QVERIFY(book.property("genesisProof").toString().isEmpty());
        QVERIFY(!book.property("genesisError").toString().isEmpty());
        const auto output = QUrl::fromLocalFile(scratch.filePath("public.json"));
        QVERIFY(!book.saveGenesisProof(output));
        book.signGenesisAddress(pw);
        QTRY_VERIFY_WITH_TIMEOUT(!book.busy(),40000);
        const auto proof = book.property("genesisProof").toString().toUtf8();
        QVERIFY(book.property("genesisError").toString().isEmpty());
        QVERIFY(!book.genesisFounder());
        QVERIFY(book.saveGenesisProof(output));
        QCOMPARE(read(output.toLocalFile()), proof);
        QVERIFY(!book.saveGenesisProof(QUrl::fromLocalFile(scratch.filePath("cath.keys"))));
        const auto object = QJsonDocument::fromJson(proof).object();
        QCOMPARE(object["address"].toString(),address);
        QCOMPARE(object["message"].toString(),message);
        QVERIFY2(object["signature"].toString().startsWith("SigV2"),qPrintable(book.property("status").toString()));
        const auto evidence = qEnvironmentVariable("CATH_QA_PUBLIC_GENESIS_PROOF");
        if (!evidence.isEmpty()) QVERIFY(save(evidence,proof));
        book.lock();
        QVERIFY(book.property("genesisProof").toString().isEmpty());
        QVERIFY(book.genesisMessage().isEmpty());
        QVERIFY(!book.saveGenesisProof(output));
    }
    void parishStatus() {
        QTemporaryDir temp; QVERIFY(temp.isValid());
        NativeWallet book(temp.filePath("book"));
        book.access(secret());
        QTRY_VERIFY_WITH_TIMEOUT(!book.busy(),80000);
        QVERIFY2(book.isOpen(),qPrintable(book.property("status").toString()));
        const auto address=book.property("address").toString();
        const QString seed="3f42c133414abedd77c2dbe1851b9e8415b64464b05ee0294d72e858f33622a4";
        book.signManaLogin("CATH-MANA-POOL-LOGIN/1|"+seed+"|"+address+"|"+QString(64,'1'));
        QTRY_VERIFY_WITH_TIMEOUT(!book.busy(),10000);
        QVERIFY(!book.property("manaSignature").toString().isEmpty());
        QJsonObject r{{"format","CATH-PARISH-1"},{"address",address},{"genesis",seed},
            {"observed",QDateTime::currentSecsSinceEpoch()},{"karma","warning"},{"aura",6},
            {"guardians",1},{"pending_count",2},{"budget",QJsonObject{{"available_atoms",2777777777777LL}}}};
        const auto file=temp.filePath("mana.json");
        QVERIFY(save(file,QJsonDocument(r).toJson()));
        book.importParish(QUrl::fromLocalFile(file));
        QCOMPARE(book.property("parishStatus").toMap()["aura"].toInt(),6);
        QCOMPARE(book.property("parishStatus").toMap()["waiting"].toInt(),2);
        r["address"]="another recipient";r["aura"]=7;
        QVERIFY(save(file,QJsonDocument(r).toJson()));
        book.importParish(QUrl::fromLocalFile(file));
        QCOMPARE(book.property("parishStatus").toMap()["aura"].toInt(),6);
        book.lock();
        QVERIFY(book.property("parishStatus").toMap().isEmpty());
    }
    void publicPayment() {
        const QString path=qEnvironmentVariable("CATH_BOOK_QA");
        const QString operation=qEnvironmentVariable("CATH_BOOK_PROOF");
        if(path.isEmpty() || operation.isEmpty()) QSKIP("Requires an explicitly provisioned CATH development wallet");
        QDir dir(path);QVERIFY(QDir().mkpath(path));
        QFile::setPermissions(path,QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner);
        for (const auto &name: {"sender","receiver"}) {
            if(operation=="pay" && QString(name)=="receiver") continue;
            const auto auth=dir.filePath(QString(name)+".qa-pass");
            if (!QFile::exists(auth)) QVERIFY(save(auth,secret().toUtf8()));
            NativeWallet book(dir.filePath(name));
            book.access(QString::fromUtf8(read(auth)));
            QTRY_VERIFY_WITH_TIMEOUT(!book.busy(),90000);
            QVERIFY2(book.isOpen(),qPrintable(book.property("status").toString()));
            const auto address=book.property("address").toString();
            QVERIFY(save(dir.filePath(QString(name)+".address"),address.toLatin1()));
            if(operation=="pay") {
                const auto target=QString::fromLatin1(read(dir.filePath("receiver.address")));
                QVERIFY(!target.isEmpty() && target!=address);
                book.prepare(target,"1,25");
                QTRY_VERIFY_WITH_TIMEOUT(!book.busy(),90000);
                QVERIFY2(!book.review().isEmpty(),qPrintable(book.property("status").toString()));
                QVERIFY(book.review().value("recipient").toString()==target);
                const auto id=book.review().value("id").toString();
                book.send();
                QTRY_VERIFY_WITH_TIMEOUT(!book.busy(),90000);
                QVERIFY2(book.property("transferId").toString()==id,qPrintable(book.property("status").toString()));
                QVERIFY(save(dir.filePath("payment.txid"),id.toLatin1()));
            }
            if(operation=="verify"){
                const auto id=QString::fromLatin1(read(dir.filePath("payment.txid")));
                bool observed=false;
                for(const auto &e:book.property("history").toList()) {
                    auto row=e.toMap();
                    if(!id.isEmpty() && row["id"].toString()==id && row["height"].toLongLong()>0) {
                        observed=true;
                        auto out=QJsonObject::fromVariantMap(row);out["wallet"]=name;
                        QVERIFY(save(dir.filePath(QString(name)+"-verified.json"),QJsonDocument(out).toJson()));
                    }
                }
                QVERIFY2(observed,qPrintable(book.property("status").toString()));
            }
            book.lock();
        }
    }
};
QTEST_GUILESS_MAIN(NativeProof)
#include "test_native.moc"
