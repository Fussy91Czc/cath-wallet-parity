#include "cathnode.h"
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

class CathNodeTest final : public QObject {
    Q_OBJECT
private slots:
    void signedProductionManifest() {
        QFile file(QStringLiteral(CATH_NODE_FIXTURE)); QVERIFY(file.open(QIODevice::ReadOnly));
        const auto bytes=file.readAll(); cath_node::Manifest decoded;QString reason;
        QVERIFY2(cath_node::decode(bytes,"windows-x64",1796160000,2,true,decoded,reason),qPrintable(reason));
        QCOMPARE(decoded.version,QString("1.1.0"));QCOMPARE(decoded.serial,2);
        QCOMPARE(decoded.binaryHash,QString("18288df26f4f9dd3c5883ba22592f80b725ca2b3941f8c2c229a75098abc4dd8"));
        QVERIFY(cath_node::decode(bytes,"linux-x86_64",1796160000,2,true,decoded,reason));
        QVERIFY(!cath_node::decode(bytes,"android-arm64",1796160000,2,true,decoded,reason));
        QVERIFY(!cath_node::decode(bytes,"windows-x64",1796160000,3,true,decoded,reason));
        QVERIFY(!cath_node::decode(bytes,"windows-x64",1798574794,2,true,decoded,reason));
        QVERIFY(cath_node::decode(bytes,"windows-x64",1798574794,2,false,decoded,reason));
        auto envelope=QJsonDocument::fromJson(bytes).object();
        auto manifest=QByteArray::fromBase64(envelope.value("manifest").toString().toLatin1());
        manifest[manifest.size()/2]^=1;envelope.insert("manifest",QString::fromLatin1(manifest.toBase64()));
        QVERIFY(!cath_node::decode(QJsonDocument(envelope).toJson(),"windows-x64",1796160000,2,true,decoded,reason));
    }
    void refusesArchiveTraversalAndLinks() {
        QString top;
        QVERIFY(cath_node::safeArchiveListing("node/\nnode/bin/cathd\n","drwxr-xr-x a b\n-rwxr-xr-x a b\n",top));
        QCOMPARE(top,QString("node"));
        for(const auto &path:{"../outside\n","node/../outside\n","/tmp/outside\n","C:/outside\n","node\\outside\n"})
            QVERIFY(!cath_node::safeArchiveListing(path,"-rwxr-xr-x a b\n",top));
        QVERIFY(!cath_node::safeArchiveListing("node/lib\n","lrwxr-xr-x a b\n",top));
        QVERIFY(!cath_node::safeArchiveListing("node/a\nother/b\n","-rwxr-xr-x a b\n-rwxr-xr-x a b\n",top));
        QVERIFY(!cath_node::safeArchiveListing("node/a\n","-rwxr-xr-x a b\n-rwxr-xr-x a b\n",top));
    }
    void settingsAndReadinessAreIndependentOfWalletKeys() {
        QTemporaryDir dir;QVERIFY(dir.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,dir.path());
        QCoreApplication::setOrganizationName("CATH-Node-QA");
        QCoreApplication::setApplicationName("node-tests");
        QStandardPaths::setTestModeEnabled(true);
        CathNodeHost host;
        QSignalSpy endpoint(&host,&CathNodeHost::localEndpointChanged);
        QVERIFY(!host.configurePeers("file:///tmp/node",39480,true));
        QVERIFY(!host.configurePeers("https://user:password@example.invalid/peer",39480,false));
        QVERIFY(!host.configurePeers("https://example.invalid/peer#fragment",39480,false));
        QVERIFY(!host.configurePeers("https://example.invalid/peer",80,false));
        QVERIFY(host.configurePeers("https://example.invalid/peer\nhttps://example.invalid/peer\nhttp://192.0.2.1:39480",39481,true));
        QCOMPARE(host.peers().size(),2);QCOMPARE(host.listenPort(),39481);QVERIFY(host.shareEnabled());
        host.setListenState(39481,"Listening on port 39481");
        QCOMPARE(host.activeListenPort(),39481);QVERIFY(host.sharingStatus().contains("39481"));
        host.setListenState(0,"Port is already in use");
        QCOMPARE(host.activeListenPort(),0);QVERIFY(host.sharingStatus().contains("already in use"));
        host.setPeerState(true,100,100,2,"fixture ready");
        QVERIFY(!host.ready());QVERIFY(host.localEndpoint().isEmpty());QCOMPARE(endpoint.size(),0);
        host.setAutoStart(true);QVERIFY(host.autoStart());
        host.stop();QVERIFY(!host.autoStart());
        CathNodeHost reopened;QCOMPARE(reopened.peers(),host.peers());QCOMPARE(reopened.listenPort(),39481);QVERIFY(reopened.shareEnabled());
    }
    void signedPackageLifecycle() {
        const auto package=qEnvironmentVariable("CATH_NODE_PACKAGE");
        if(package.isEmpty())QSKIP("Set CATH_NODE_PACKAGE to a published signed node archive for native lifecycle QA.");
        const auto prefix=qEnvironmentVariable("CATH_NODE_TEST_ROOT");
        QTemporaryDir directory(prefix.isEmpty()?QDir::tempPath()+"/cath-node-qa-XXXXXX":prefix+"/cath-node-qa-XXXXXX");
        QVERIFY(directory.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,directory.path());
        QCoreApplication::setOrganizationName("CATH-Node-QA");
        QCoreApplication::setApplicationName("native-lifecycle");
        QFile fixture(QStringLiteral(CATH_NODE_FIXTURE));QVERIFY(fixture.open(QIODevice::ReadOnly));const auto envelope=fixture.readAll();
        cath_node::Manifest manifest;QString error;
        QVERIFY2(cath_node::decode(envelope,CathNodeHost::platform(),1796160000,2,false,manifest,error),qPrintable(error));
        const auto root=QDir(directory.path()).filePath("verified-node");
        const auto stored=QDir(root).filePath("packages/"+manifest.archiveHash);
        QVERIFY(QDir().mkpath(stored));
        QVERIFY(QFile::copy(package,QDir(stored).filePath(manifest.filename)));
        QFile record(QDir(stored).filePath("manifest.json"));QVERIFY(record.open(QIODevice::WriteOnly));record.write(envelope);record.close();
        QFile active(QDir(root).filePath("active"));QVERIFY(active.open(QIODevice::WriteOnly));active.write(manifest.archiveHash.toLatin1());active.close();
        CathNodeHost host(nullptr,directory.path());QVERIFY(host.installed());
        QSignalSpy rpc(&host,&CathNodeHost::rpcEndpointChanged);
        host.start();
        QTRY_VERIFY_WITH_TIMEOUT(rpc.count()>0 || !host.error().isEmpty(),45000);
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
        if(rpc.isEmpty() && host.error().contains("glibc 2.38")) {
            QVERIFY(!host.running());QVERIFY(!host.ready());
            qInfo("Signed package refused by runtime compatibility preflight; wallet startup remains unaffected.");return;
        }
#endif
        QVERIFY2(!rpc.isEmpty(),qPrintable(host.error()));
        QVERIFY(host.running());QVERIFY(!host.ready());
        QVERIFY(rpc.first().first().toString().startsWith("http://127.0.0.1:"));
        host.setPeerState(true,1,1,1,"isolated peer-state fixture");QVERIFY(host.ready());
        // Kill only the process owned by this disposable test controller. The
        // real daemon must restart by itself and lose readiness until new sync.
        host.m_process.kill();
        QTRY_VERIFY_WITH_TIMEOUT(!host.ready(),10000);
        const auto successfulStarts=[&rpc] {
            int count=0;
            for(const auto &row:rpc)if(!row.first().toString().isEmpty())++count;
            return count;
        };
        QTRY_VERIFY_WITH_TIMEOUT(successfulStarts()>=2 || !host.error().isEmpty(),30000);
        QVERIFY2(successfulStarts()>=2,qPrintable(host.error()));
        QVERIFY(host.running());QVERIFY(!host.ready());
        host.stop();QVERIFY(!host.ready());QVERIFY(host.localEndpoint().isEmpty());QVERIFY(!host.autoStart());
        QTRY_VERIFY_WITH_TIMEOUT(!host.running(),25000);
    }
    void freshGitHubInstall() {
        if(qEnvironmentVariableIntValue("CATH_NODE_ONLINE_QA")!=1)
            QSKIP("Set CATH_NODE_ONLINE_QA=1 for a fresh signed GitHub download and native startup.");
        const auto prefix=qEnvironmentVariable("CATH_NODE_TEST_ROOT");
        QTemporaryDir directory(prefix.isEmpty()?QDir::tempPath()+"/cath-node-online-qa-XXXXXX":prefix+"/cath-node-online-qa-XXXXXX");
        QVERIFY(directory.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,directory.path());
        QCoreApplication::setOrganizationName("CATH-Node-QA");
        QCoreApplication::setApplicationName("fresh-github-install");
        CathNodeHost host(nullptr,directory.path());
        QVERIFY(!host.installed());
        QVERIFY(!QFileInfo::exists(QDir(directory.path()).filePath("verified-node/active")));
        QSignalSpy rpc(&host,&CathNodeHost::rpcEndpointChanged);
        host.installAndStart();
        QTRY_VERIFY_WITH_TIMEOUT(!rpc.isEmpty() || !host.error().isEmpty(),180000);
        QVERIFY2(!rpc.isEmpty(),qPrintable(host.error()));
        QVERIFY(host.installed());QVERIFY(host.running());QVERIFY(!host.ready());
        QVERIFY(host.autoStart());QVERIFY(!host.version().isEmpty());
        QFile active(QDir(directory.path()).filePath("verified-node/active"));
        QVERIFY(active.open(QIODevice::ReadOnly));const auto id=active.readAll();
        QCOMPARE(id.size(),64);
        qInfo().noquote()<<"Fresh GitHub signed node install: version"<<host.version()<<"archive SHA256"<<id;
        host.stop();QVERIFY(!host.autoStart());
        QTRY_VERIFY_WITH_TIMEOUT(!host.running(),25000);
    }
};
QTEST_GUILESS_MAIN(CathNodeTest)
#include "test_cathnode.moc"
