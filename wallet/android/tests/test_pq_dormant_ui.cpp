#include <QGuiApplication>
#include <QQmlEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQuickItem>
#include <QVariantMap>
#include <QTranslator>
#include <QtTest/QTest>
#include <memory>
class Model : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap view READ view NOTIFY changed)
public:
    QVariantMap v{{"networkLab",false},{"activationHeight",0},{"eligible",true},{"verifiedNow",true},
       {"approved",false},{"publicChoice",true},{"readiness",""},{"canPreview",true},{"canApprove",true},{"busy",false},{"paused",false},{"stopped",false},
       {"owner",QString(64,'a')},{"legacy","10.00000000"},{"pqTotal",""},{"pqAvailable",""},
       {"completed",""},{"state","ready"},{"allowed",true},{"pending",false},{"reviewing",false},
       {"address",""},{"txid",""},{"minimumFee",""},{"lastTxid",""},{"hasDraft",false},{"stopFailed",false},{"canReadStatus",true}};
    int refreshClicks=0, approveClicks=0;
    Q_INVOKABLE void refreshStatus(){++refreshClicks;}
    Q_INVOKABLE void approve(){++approveClicks;}
    QVariantMap view()const{return v;}
    void height(int h){v["activationHeight"]=h;emit changed();}
signals:
    void changed();
};
int main(int argc,char **argv){
    QGuiApplication app(argc,argv);
    for(const auto &language:{QStringLiteral("cs"),QStringLiteral("en"),QStringLiteral("de")}){
        QTranslator translator;
        if(language!="cs"&&!translator.load(":/i18n/cath_"+language+".qm"))return 1;
        app.installTranslator(&translator);
        {
            QQmlEngine engine;Model model;
            engine.rootContext()->setContextProperty("modelUnderTest",&model);
            QQmlComponent c(&engine);
            c.setData(R"(
                import QtQuick
                import QtQuick.Controls.Basic
                ApplicationWindow {
                    width: 390; height: 900; visible: true
                    Column {
                        PostQuantumMigration {controller: modelUnderTest}
                        PostQuantumPayment {controller: modelUnderTest; receiving: false}
                    }
                }
            )",QUrl::fromLocalFile(QStringLiteral(CATH_QML_DIR "/dormant-ui-harness.qml")));
            std::unique_ptr<QObject> window(c.create());
            if(!window){qCritical()<<c.errors();return 1;}
            auto find=[&](const char *name){return window->findChild<QObject*>(QString::fromLatin1(name));};
            auto *migration=find("pqMigrationPreview"),*payment=find("pqSendOpen");
            auto *disclosure=find("pqMigrationDisclosure"),*refresh=find("pqMigrationRefresh"),*last=find("pqMigrationLastTxid");
            if(!disclosure||!refresh||!last)return 1;
            auto *migrationStatus=find("pqMigrationNetworkStatus"),*paymentStatus=find("pqPaymentNetworkStatus");
            if(!migration||!payment||!migrationStatus||!paymentStatus)return 1;
            const auto enabled=[](QObject *o){return o->property("enabled").toBool();};
            const auto content=[](QObject *o){return o->property("text").toString();};
            const auto inactive=content(migrationStatus);
            if(inactive.isEmpty()||inactive.contains("0")||content(paymentStatus).isEmpty())return 1;
            if(language=="en"&&!inactive.contains("not activated"))return 1;
            if(language=="de"&&!inactive.contains("nicht aktiviert"))return 1;
            if(language=="cs"&&!inactive.contains(QString::fromUtf8("není aktivována")))return 1;
            if(enabled(migration)||enabled(payment)||!paymentStatus->property("visible").toBool())return 1;
            model.height(205);
            if(!QTest::qWaitFor([&]{return !enabled(migration)&&enabled(payment);}))return 1;
            const auto usedBalance=find("pqMigrationUseBalance"), source=find("pqMigrationSource"),fee=find("pqMigrationFee");
            if(!usedBalance||!source||!fee)return 1;
            fee->setProperty("text","0.20");
            if(!QMetaObject::invokeMethod(usedBalance,"clicked")||source->property("text").toString()!="10.00000000"||fee->property("text").toString()!="0.20")return 1;
            disclosure->setProperty("checked",true);
            if(!QTest::qWaitFor([&]{return enabled(migration)&&enabled(payment)&&content(migrationStatus).contains("205")&&!paymentStatus->property("visible").toBool();}))return 1;
            auto *readiness=find("pqMigrationReadiness"),*verify=find("pqMigrationVerifyBackup");
            if(!readiness||!verify)return 1;
            for(const QString reason:{"backup","visibility","node","sync","verify","other_payment","busy","no_funds"}) {
                model.v["readiness"]=reason;
                model.v["canPreview"]=false;
                emit model.changed();
                if(!QTest::qWaitFor([&]{return !enabled(migration)&&!content(readiness).isEmpty()
                    && verify->property("visible").toBool()==(reason=="backup"||reason=="verify");}))return 1;
            }
            model.v["readiness"]="";
            model.v["canPreview"]=true;
            emit model.changed();
            if(!QTest::qWaitFor([&]{return enabled(migration)&&!verify->property("visible").toBool();}))return 1;
            model.height(0);
            if(!QTest::qWaitFor([&]{return !enabled(migration)&&!enabled(payment)&&content(migrationStatus)==inactive&&paymentStatus->property("visible").toBool();}))return 1;
            model.height(205);
            model.v["approved"]=true;model.v["lastTxid"]=QString(64,'a');model.v["stopped"]=true;
            emit model.changed();
            if(!QTest::qWaitFor([&]{return refresh->property("visible").toBool()&&enabled(refresh)&&content(last).contains(QString(64,'a'));}))return 1;
            if(!QMetaObject::invokeMethod(refresh,"clicked")||model.refreshClicks!=1||model.approveClicks!=0)return 1;
            qInfo()<<"Dormant/review and read-only refresh QML gates passed"<<language;
        }
        app.removeTranslator(&translator);
    }
    return 0;
}
#include "test_pq_dormant_ui.moc"
