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
       {"address",""},{"txid",""},{"minimumFee",""},{"lastTxid",""},{"hasDraft",false},{"stopFailed",false},{"canReadStatus",true},
       {"newBatch",false},{"canStartNewBatch",false}};
    int refreshClicks=0, approveClicks=0, startClicks=0, previewClicks=0, discardClicks=0, stopClicks=0;
    QString requestedSource, requestedFee;
    bool requestedDisclosure=false;
    Q_INVOKABLE void refreshStatus(){++refreshClicks;}
    Q_INVOKABLE void approve(){++approveClicks;}
    Q_INVOKABLE void startNewBatch(){
        ++startClicks;
        v["newBatch"]=true;v["canStartNewBatch"]=false;v["canPreview"]=true;v["state"]="new_batch";
        emit changed();
    }
    Q_INVOKABLE void preview(const QString &source,const QString &fee,bool acknowledged){
        ++previewClicks;requestedSource=source;requestedFee=fee;requestedDisclosure=acknowledged;
        v["hasDraft"]=true;v["canPreview"]=false;v["canApprove"]=true;v["state"]="review";
        v["principal"]="0.80000000";v["fee"]="0.10000000";v["source"]="1.00000000";v["change"]="0.10000000";
        v["maxSource"]=source;v["maxFee"]=fee;v["txid"]=QString(64,'b');
        emit changed();
    }
    Q_INVOKABLE void discardPreview(){
        ++discardClicks;v["hasDraft"]=false;v["newBatch"]=false;v["canPreview"]=false;
        v["canApprove"]=false;v["canStartNewBatch"]=true;v["state"]="confirmed";emit changed();
    }
    Q_INVOKABLE void stop(){
        ++stopClicks;v["hasDraft"]=false;v["newBatch"]=false;v["canPreview"]=false;
        v["canApprove"]=false;v["canStartNewBatch"]=true;v["stopped"]=true;v["paused"]=false;v["state"]="stopped";
        emit changed();
    }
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
            for(const QString reason:{"locked","inactive","backup_error","backup","visibility","node","sync","verify","history","other_payment","busy","no_funds"}) {
                model.v["readiness"]=reason;
                model.v["canPreview"]=false;
                emit model.changed();
                if(!QTest::qWaitFor([&]{return !enabled(migration)&&!content(readiness).isEmpty()
                    && verify->property("visible").toBool()==(reason=="backup"||reason=="verify");}))return 1;
                if(reason=="history") {
                    if(language=="en"&&!content(readiness).startsWith("First I will verify"))return 1;
                    if(language=="de"&&!content(readiness).startsWith(QString::fromUtf8("Zuerst prüfe ich")))return 1;
                }
            }
            model.v["state"]="owner_proof";model.v["readiness"]="verify";
            emit model.changed();
            auto *ownerProofStatus=find("pqMigrationStatus");
            if(!ownerProofStatus||!verify->property("visible").toBool())return 1;
            if(language=="en"&&!content(ownerProofStatus).startsWith("The original signature"))return 1;
            if(language=="de"&&!content(ownerProofStatus).startsWith(QString::fromUtf8("Die ursprüngliche Signatur")))return 1;
            if(model.approveClicks!=0||model.previewClicks!=0)return 1;
            model.v["state"]="ready";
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

            auto *start=find("pqMigrationStartNewBatch"),*continuation=find("pqMigrationContinuationInfo");
            auto *approve=find("pqMigrationApprove"),*cancel=find("pqMigrationCancel"),*stop=find("pqMigrationStop");
            if(!start||!continuation||!approve||!cancel||!stop)return 1;
            const auto visible=[](QObject *o){return o->property("visible").toBool();};
            if(language=="en"&&content(start)!="Continue with another batch")return 1;
            if(language=="de"&&content(start)!=QString::fromUtf8("Mit einer weiteren Übertragung fortfahren"))return 1;
            if(language=="cs"&&content(start)!=QString::fromUtf8("Pokračovat další dávkou"))return 1;

            // Confirmed history must offer an explicit fresh preparation, even
            // when the previous consent was stopped, paused or exhausted.
            for(const QString previous:{"stopped","paused","done","confirmed"}) {
                model.v["stopped"]=previous=="stopped";model.v["paused"]=previous=="paused";
                model.v["state"]=previous;model.v["newBatch"]=false;model.v["canPreview"]=false;
                model.v["hasDraft"]=false;model.v["canApprove"]=false;model.v["canStartNewBatch"]=false;
                model.v["readiness"]="verify";
                emit model.changed();
                if(!QTest::qWaitFor([&]{return visible(start)&&!enabled(start)&&!visible(source)&&!visible(fee)
                    &&visible(verify)&&visible(continuation)&&!content(continuation).isEmpty();}))return 1;

                model.v["readiness"]="";model.v["canStartNewBatch"]=true;
                emit model.changed();
                model.height(0);
                if(!QTest::qWaitFor([&]{return visible(start)&&!enabled(start);}))return 1;
                model.height(205);
                if(!QTest::qWaitFor([&]{return enabled(start)&&!visible(migration)&&!visible(approve);}))return 1;

                // A stale amount or disclosure from an abandoned attempt cannot
                // become consent for the next batch. Starting does not prepare
                // a transaction or approve a transfer.
                source->setProperty("text","99");fee->setProperty("text","9");disclosure->setProperty("checked",true);
                const int starts=model.startClicks,previews=model.previewClicks,approvals=model.approveClicks;
                if(!QMetaObject::invokeMethod(start,"clicked"))return 1;
                if(!QTest::qWaitFor([&]{return !visible(start)&&visible(source)&&visible(fee)&&visible(migration)
                    &&!enabled(migration)&&!visible(approve)&&visible(stop)&&content(source).isEmpty()&&content(fee).isEmpty()
                    &&!disclosure->property("checked").toBool();}))return 1;
                if(model.startClicks!=starts+1||model.previewClicks!=previews||model.approveClicks!=approvals)return 1;
                if(!content(last).contains(QString(64,'a'))||!visible(last))return 1;

                if(!QMetaObject::invokeMethod(usedBalance,"clicked"))return 1;
                fee->setProperty("text","0.20");disclosure->setProperty("checked",true);
                if(!QTest::qWaitFor([&]{return enabled(migration);}))return 1;
                if(!QMetaObject::invokeMethod(migration,"clicked"))return 1;
                if(!QTest::qWaitFor([&]{return visible(approve)&&enabled(approve)&&visible(cancel)&&!visible(source);}))return 1;
                if(model.previewClicks!=previews+1||model.approveClicks!=approvals||model.requestedSource!="10.00000000"
                    ||model.requestedFee!="0.20"||!model.requestedDisclosure||disclosure->property("checked").toBool())return 1;

                const int discarded=model.discardClicks;
                if(!QMetaObject::invokeMethod(cancel,"clicked"))return 1;
                if(!QTest::qWaitFor([&]{return visible(start)&&enabled(start)&&!visible(approve)&&!visible(source);}))return 1;
                if(model.discardClicks!=discarded+1||model.approveClicks!=approvals
                    ||model.v["stopped"].toBool()!=(previous=="stopped")||model.v["paused"].toBool()!=(previous=="paused"))return 1;

                if(!QMetaObject::invokeMethod(start,"clicked"))return 1;
                if(!QTest::qWaitFor([&]{return visible(stop)&&visible(source);}))return 1;
                const int stops=model.stopClicks;
                if(!QMetaObject::invokeMethod(stop,"clicked"))return 1;
                if(!QTest::qWaitFor([&]{return visible(start)&&!visible(source)&&!visible(approve);}))return 1;
                if(model.stopClicks!=stops+1||model.approveClicks!=approvals||!content(last).contains(QString(64,'a')))return 1;
            }
            qInfo()<<"Dormant/review, read-only refresh and explicit new-batch QML gates passed"<<language;
        }
        app.removeTranslator(&translator);
    }
    return 0;
}
#include "test_pq_dormant_ui.moc"
