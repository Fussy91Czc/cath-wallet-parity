// Disposable offscreen QA. Secrets arrive only through inherited pipes.
#include <QCoreApplication>
#include <QGuiApplication>
#include <QQuickWindow>
#include <QQuickItem>
#include <QQmlEngine>
#include <QQmlContext>
#include <QFile>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QCryptographicHash>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QtTest/QTest>
#include <cstdlib>
namespace {
QString root(){return QString::fromUtf8(qgetenv("CATH_QA_STAKE_DIR"));}
QString walletDir(){return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).filePath("native-mainnet");}
QString queue(){return QDir(walletDir()).filePath("pq-stake-pending.json");}
void step(bool ok,const char *label){qInfo("STAKE-QA %s %s",label,ok?"PASS":"FAIL");if(!ok)std::_Exit(9);}
bool wait(std::function<bool()> f,int ms=10000){return QTest::qWaitFor(f,ms);}
QString secret(const char *variable){
    bool ok=false;const auto fd=qgetenv(variable).toInt(&ok);QFile f;
    step(ok&&f.open(fd,QIODevice::ReadOnly,QFileDevice::AutoCloseHandle),"private pipe opened");
    return QString::fromLatin1(f.readAll());
}
bool writeJson(QString name,QJsonObject o){
    QSaveFile f(QDir(root()).filePath(name));auto data=QJsonDocument(o).toJson();
    return f.open(QIODevice::WriteOnly)&&f.write(data)==data.size()&&f.commit();
}
QQuickItem *visual(QQuickItem *p,QString name){
    if(p->objectName()==name)return p;
    for(auto *c:p->childItems())if(auto *f=visual(c,name))return f;return nullptr;
}
class Crash final:public QObject {
    Q_OBJECT
public:QObject *stake=nullptr;
public slots:
    void changed(){
        auto v=stake->property("view").toMap();
        if(v["state"].toString()!="saved")return;
        QFile f(queue());step(f.open(QIODevice::ReadOnly),"durable queue exists before relay");
        auto o=QJsonDocument::fromJson(f.readAll()).object();auto wire=QByteArray::fromHex(o["wire"].toString().toLatin1());
        step(o["txid"].toString()==v["txid"].toString()&&wire.size()>5261&&wire.at(0)==7,"exact v7 signed bytes persisted");
        step(writeJson("before-crash.json",{{"txid",o["txid"]},{"wire_sha256",QString::fromLatin1(QCryptographicHash::hash(wire,QCryptographicHash::Sha256).toHex())},{"review",o["review"]}}),"public crash receipt");
        std::_Exit(42);
    }
};
void run(){
    QQuickWindow *win=nullptr;
    step(wait([&]{for(auto *w:QGuiApplication::allWindows())if((win=qobject_cast<QQuickWindow*>(w))&&win->findChild<QObject*>("openBook"))return true;return false;},20000),"real wallet window");
    auto obj=[&](const char *name)->QObject*{
        auto matches=win->findChildren<QObject*>(QString::fromLatin1(name));
        for(auto *o:matches)if(o->property("visible").toBool())return o;
        if(auto *v=visual(win->contentItem(),QString::fromLatin1(name)))return v;return matches.value(0);
    };
    auto visible=[&](const char *n){auto *o=obj(n);return o&&o->property("visible").toBool();};
    auto enabled=[&](const char *n){auto *o=obj(n);return o&&visible(n)&&o->property("enabled").toBool();};
    auto click=[&](const char *n){auto *o=obj(n);return o&&enabled(n)&&QMetaObject::invokeMethod(o,"clicked");};
    auto set=[&](const char *n,QString s){auto *o=obj(n);return o&&o->setProperty("text",s);};
    auto *ctx=QQmlEngine::contextForObject(win);
    auto *wallet=ctx->contextProperty("nativeWallet").value<QObject*>();
    auto *setup=ctx->contextProperty("pqSetup").value<QObject*>();
    auto *stake=ctx->contextProperty("pqStake").value<QObject*>();
    auto *migration=ctx->contextProperty("pqMigration").value<QObject*>();
    step(wallet&&setup&&stake&&migration&&wallet->property("exists").toBool(),"isolated native wallet and stake controller");
    auto view=[&]{return stake->property("view").toMap();};
    auto scanView=[&]{return migration->property("view").toMap();};
    auto nav=[&](int page){return QMetaObject::invokeMethod(win,"turnTo",Q_ARG(QVariant,page));};
    auto ready=[&]{return wallet->property("syncReady").toBool()&&!wallet->property("busy").toBool();};
    auto backup=QUrl::fromLocalFile(QDir(root()).filePath("disposable.cathpq"));
    auto picker=[&](const char *n){auto *o=obj(n);if(!o||!wait([&]{return visible(n);})||!o->setProperty("selectedFile",backup))return false;
        const auto ok=QMetaObject::invokeMethod(o,"accepted");QMetaObject::invokeMethod(o,"close");return ok;};
    step(click("openBook")&&wait([&]{return visible("unlockPassword");}),"open actual wallet cover");
    auto password=secret("CATH_QA_STAKE_PASSWORD_FD");
    step(!password.isEmpty()&&set("unlockPassword",password),"unlock field");
    password.fill(QChar(0));password.clear();
    bool opened=false;
    for(auto *o:win->findChildren<QObject*>())if(o->property("text").toString()==QString::fromUtf8("Odemknout peněženku")&&o->metaObject()->indexOfSignal("clicked()")>=0){
        opened=QMetaObject::invokeMethod(o,"clicked");break;}
    step(opened&&wait([&]{return wallet->property("open").toBool()&&setup->property("unlocked").toBool();},50000),"unlock genuine native wallet");
    if(wait([&]{return visible("postQuantumProtection");},1000))step(click("closeProtection"),"dismiss optional protection reminder");
    const auto phase=QString::fromUtf8(qgetenv("CATH_QA_STAKE_PHASE"));
    step(nav(7)&&wait([&]{return visible("pqMigrationStatus");}),"settings available");
    if(phase=="setup"){
        step(!view()["allowed"].toBool(),"no default public protection");
        step(click("openPostQuantumProtection")&&wait([&]{return visible("openPqBackupWizard");})&&click("openPqBackupWizard")&&
             wait([&]{return visible("pqCreate");})&&click("pqCreate"),"generate actual encrypted PQ backup");
        auto code=setup->property("recoveryCode").toString();
        bool fdOk=false;const auto fd=qgetenv("CATH_QA_STAKE_RECOVERY_OUT_FD").toInt(&fdOk);QFile f;auto raw=code.toLatin1();
        step(code.size()==78&&fdOk&&f.open(fd,QIODevice::WriteOnly,QFileDevice::AutoCloseHandle)&&f.write(raw)==raw.size()&&f.flush(),"separate recovery code pipe");f.close();raw.fill(0);
        step(obj("pqCodeRecorded")->setProperty("checked",true)&&click("pqChooseSave")&&picker("pqSaveDialog")&&
             wait([&]{return visible("pqChooseRestore");})&&click("pqChooseRestore")&&picker("pqOpenDialog")&&
             set("pqVerifyCode",code)&&click("pqVerify")&&wait([&]{return visible("pqVerifiedState");})&&click("pqWizardClose"),"restore and verify encrypted backup");
        code.fill(QChar(0));code.clear();
        step(click("pqVisibilityPublic")&&wait([&]{return view()["allowed"].toBool();}),"explicit public choice");
        step(writeJson("owner.json",{{"owner",setup->property("owner").toString()}}),"write only public owner commitment");
        QCoreApplication::exit(0);return;
    }
    const auto expected=QString::fromLatin1(qgetenv("CATH_QA_STAKE_EXPECTED_BALANCE"));
    auto load=[&]{
        if(!nav(8)||!wait([&]{return visible("stakingLoad")&&enabled("stakingLoad")&&ready();},60000)||!click("stakingLoad"))return false;
        return wait([&]{return visible("pqStakeReview-0")&&!wallet->property("busy").toBool();},45000);
    };
    auto review=[&](const QString &fee){
        if(!wait([&]{return enabled("pqStakeReview-0");},60000)||!set("pqStakeFee",fee)||!click("pqStakeReview-0"))return false;
        auto good=wait([&]{return !view()["busy"].toBool();},90000);
        if(!good)qWarning()<<"stake preview timeout"<<view()["state"];
        return good;
    };
    auto chooseBackup=[&]{return click("pqStakeSelectBackup")&&picker("pqStakeBackupPicker");};
    auto scan=[&]{
        if(!nav(7)||!wait([&]{return ready()&&visible("pqMigrationScan")&&enabled("pqMigrationScan");},60000)||!click("pqMigrationScan"))return false;
        auto ok=wait([&]{return !scanView()["busy"].toBool();},90000);
        if(!ok||scanView()["state"].toString()!="scanned"||scanView()["pqTotal"].toString()!=expected){
            qWarning()<<"scan result"<<scanView()["state"]<<scanView()["pqTotal"]<<"expected"<<expected;return false;}
        return true;
    };
    if(phase=="bind"){
        step(click("pqVisibilityPrivate")&&load()&&!view()["allowed"].toBool()&&!enabled("pqStakeReview-0"),"private choice blocks public staking");
        step(nav(7)&&click("pqVisibilityPublic")&&load()&&wait([&]{return view()["canPrepare"].toBool();},45000),"public choice and existing stake loaded");
        step(review("0.00010000")&&view()["state"].toString()=="fee"&&!view()["reviewing"].toBool()&&!QFile::exists(queue()),"low fee blocked before signature");
        step(review("0.10000000")&&view()["reviewing"].toBool()&&view()["binding"].toBool()&&!view()["mature"].toBool()&&
             view()["principal"].toString()=="1000.00000000"&&view()["reward"].toString()=="10.00000000"&&
             view()["fee"].toString()=="0.10000000"&&view()["output"].toString()==expected,"binding review preserves stake and exact fee change");
        step(click("pqStakeCancel")&&!QFile::exists(queue())&&!view()["reviewing"].toBool(),"cancel leaves no signed queue");
        step(review("0.10000000")&&view()["reviewing"].toBool()&&!enabled("pqStakeConfirm")&&chooseBackup(),"backup needed for exact review");
        step(set("pqStakeRecovery","wrong")&&click("pqStakeConfirm")&&view()["state"].toString()=="backup"&&!QFile::exists(queue()),"wrong recovery does not sign");
        auto code=secret("CATH_QA_STAKE_RECOVERY_IN_FD");
        Crash crash;crash.stake=stake;
        step(QObject::connect(stake,SIGNAL(changed()),&crash,SLOT(changed()),Qt::DirectConnection),"arm crash before network queue");
        step(code.size()==78&&set("pqStakeRecovery",code)&&click("pqStakeConfirm"),"approve real binding");
        code.fill(QChar(0));code.clear();
        wait([]{return false;},90000);qWarning()<<"binding stopped at"<<view()["state"];step(false,"crash point not reached");
    }
    if(phase=="resume"){
        step(wait([&]{return view()["pending"].toBool()&&view()["state"].toString()=="saved";},30000),"saved transaction recovered after crash");
        step(click("pqVisibilityPrivate")&&nav(8)&&wait([&]{return visible("pqStakeReconcile");})&&!enabled("pqStakeReconcile"),"revoked public choice prevents retry");
        step(nav(7)&&click("pqVisibilityPublic")&&nav(8)&&wait([&]{return enabled("pqStakeReconcile");},45000),"public choice permits explicit same-wire retry");
        step(writeJson("resume-ready.json",{{"pending",true}}),"no automatic restart broadcast");
        step(wait([&]{return QFile::exists(QDir(root()).filePath("resume-go"));},60000)&&click("pqStakeReconcile"),"user explicitly retries existing signed bytes");
        step(wait([&]{auto s=view()["state"].toString();return s=="submitted"||s=="pool";},60000),"original binding accepted by node");
        step(wait([&]{return QFile::exists(QDir(root()).filePath("binding-confirmed"));},90000)&&click("pqStakeReconcile")&&
             wait([&]{return view()["state"].toString()=="protected";},60000)&&!view()["pending"].toBool()&&!QFile::exists(queue()),"confirmed binding archived");
        step(scan(),"wallet scan counts v7 fee change exactly once");
        step(load()&&review("0.10000000")&&view()["reviewing"].toBool()&&!view()["binding"].toBool()&&!view()["mature"].toBool()&&
             view()["output"].toString()=="999.90000000","early withdrawal review excludes promised reward");
        step(click("pqStakeCancel")&&!QFile::exists(queue()),"early withdrawal canceled without signing");
        QCoreApplication::exit(0);return;
    }
    if(phase=="withdraw"){
        step(load()&&review("0.10000000")&&view()["reviewing"].toBool()&&!view()["binding"].toBool()&&view()["mature"].toBool()&&
             view()["output"].toString()=="1009.90000000","mature PQ withdrawal review includes full reward");
        step(chooseBackup(),"select encrypted backup for withdrawal");
        auto code=secret("CATH_QA_STAKE_RECOVERY_IN_FD");
        step(code.size()==78&&set("pqStakeRecovery",code)&&click("pqStakeConfirm"),"approve PQ withdrawal with backup");
        code.fill(QChar(0));code.clear();
        step(wait([&]{auto s=view()["state"].toString();return s=="submitted"||s=="pool";},60000),"signed v8 sent");
        step(wait([&]{return QFile::exists(QDir(root()).filePath("withdraw-confirmed"));},90000)&&click("pqStakeReconcile")&&
             wait([&]{return view()["state"].toString()=="withdrawn";},60000)&&!view()["pending"].toBool(),"confirmed withdrawal archived");
        step(scan(),"wallet scanner counts v8 withdrawal and remaining PQ funds");
        QCoreApplication::exit(0);return;
    }
    step(false,"unknown phase");
}
void init(){if(!qEnvironmentVariableIsEmpty("CATH_QA_STAKE_PHASE")&&QCoreApplication::applicationName()=="cath-wallet")QTimer::singleShot(250,qApp,run);}
}
Q_COREAPP_STARTUP_FUNCTION(init)
#include "driver.moc"
