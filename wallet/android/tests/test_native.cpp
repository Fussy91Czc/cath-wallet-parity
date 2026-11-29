#include "../nativewallet.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>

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
        wallet.rpcPort = server.serverPort();
        QList<QString> methods;
        QJsonObject requested;
        bool wrongAmounts = false;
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
                if (method == "validate_address") response.insert("valid", true);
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
        QCOMPARE(history.size(), 51);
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
