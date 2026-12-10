#include <QGuiApplication>
#include <QQmlEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QDir>
#include <QImage>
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
       {"newBatch",false},{"canStartNewBatch",false},{"entrySession","wallet-a"},{"planActive",false},{"planReview",false},{"planRunning",false},{"planning",false}};
    int refreshClicks=0, approveClicks=0, startClicks=0, previewClicks=0, discardClicks=0, stopClicks=0;
    QString requestedSource, requestedFee;
    bool requestedDisclosure=false;
    bool rejectPreview=false;
    Q_INVOKABLE void refreshStatus(){++refreshClicks;}
    Q_INVOKABLE void approve(){++approveClicks;}
    Q_INVOKABLE void startNewBatch(){
        ++startClicks;
        v["newBatch"]=true;v["canStartNewBatch"]=false;v["canPreview"]=true;v["state"]="new_batch";
        emit changed();
    }
    Q_INVOKABLE void previewPlan(const QString &source,const QString &fee,bool acknowledged){
        ++previewClicks;requestedSource=source;requestedFee=fee;requestedDisclosure=acknowledged;
        if(rejectPreview){v["state"]="waiting";emit changed();return;}
        v["hasDraft"]=true;v["canPreview"]=false;v["canApprove"]=true;v["state"]="review";
        v["principal"]="0.80000000";v["fee"]="0.10000000";v["source"]="1.00000000";v["change"]="0.10000000";
        v["maxSource"]=source;v["maxFee"]=fee;v["txid"]=QString(64,'b');
        v["debit"]="0.90000000";v["partialBatch"]=true;v["unusedAmount"]="9.10000000";
        v["planActive"]=true;v["planReview"]=true;v["planCount"]=2;v["planRequested"]=source;
        v["planPrincipal"]="1.80000000";v["planFee"]="0.20000000";v["planDebit"]="2.00000000";v["planUnused"]="8.00000000";
        v["planParts"]=QVariantList{};
        emit changed();
    }
    Q_INVOKABLE void cancelPlan(){discardPreview();}
    Q_INVOKABLE void discardPreview(){
        ++discardClicks;v["planActive"]=false;v["planReview"]=false;v["hasDraft"]=false;v["newBatch"]=false;v["canPreview"]=false;
        v["canApprove"]=false;v["canStartNewBatch"]=true;v["state"]="confirmed";emit changed();
    }
    Q_INVOKABLE void stop(){
        ++stopClicks;v["planActive"]=false;v["planReview"]=false;v["hasDraft"]=false;v["newBatch"]=false;v["canPreview"]=false;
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
    const auto fail=[](int line){qCritical()<<"PQ migration UI check failed at source line"<<line;return 1;};
    auto captureDirectory=qEnvironmentVariable("CATH_PQ_UI_CAPTURE_DIR");
    if(captureDirectory.isEmpty())captureDirectory=qEnvironmentVariable("CATH_QA_SCREENSHOT_DIR");
    if(!captureDirectory.isEmpty()&&!QDir().mkpath(captureDirectory))return fail(__LINE__);
    for(const auto &language:{QStringLiteral("cs"),QStringLiteral("en"),QStringLiteral("de")}){
        QTranslator translator;
        if(language!="cs"&&!translator.load(":/i18n/cath_"+language+".qm"))return fail(__LINE__);
        app.installTranslator(&translator);
        for(const int viewportWidth:{360,390}) {
            qInfo()<<"Checking PQ migration UI"<<language<<viewportWidth;
            QQmlEngine engine;Model model;
            engine.rootContext()->setContextProperty("modelUnderTest",&model);
            engine.rootContext()->setContextProperty("qaCapturesEnabled",!captureDirectory.isEmpty());
            QQmlComponent c(&engine);
            c.setData(R"(
                import QtQuick
                import QtQuick.Controls.Basic
                ApplicationWindow {
                    width: 390; height: 900; visible: true
                    ScrollView {
                        id: scroll
                        objectName: "pqMigrationQaScroll"
                        anchors.fill: parent
                        clip: true
                        Column {
                            width: scroll.availableWidth
                            PostQuantumMigration {width:parent.width;controller: modelUnderTest}
                            PostQuantumPayment {width:parent.width;controller: modelUnderTest; receiving: false}
                        }
                    }
                    Rectangle {
                        visible: qaCapturesEnabled
                        anchors.top: parent.top
                        width: parent.width; height: 28; z: 1000
                        color: "#20333b"
                        Text {anchors.centerIn: parent; text: "QA · SYNTHETIC WALLET"; color: "white"; font.pixelSize: 12}
                    }
                }
            )",QUrl::fromLocalFile(QStringLiteral(CATH_QML_DIR "/dormant-ui-harness.qml")));
            std::unique_ptr<QObject> window(c.create());
            if(!window){qCritical()<<c.errors();return fail(__LINE__);}
            window->setProperty("width",viewportWidth);
            auto find=[&](const char *name){return window->findChild<QObject*>(QString::fromLatin1(name));};
            auto *migration=find("pqMigrationPreview"),*payment=find("pqSendOpen");
            auto *disclosure=find("pqMigrationDisclosure"),*refresh=find("pqMigrationRefresh"),*last=find("pqMigrationLastTxid");
            if(!disclosure||!refresh||!last)return fail(__LINE__);
            auto *migrationStatus=find("pqMigrationNetworkStatus"),*paymentStatus=find("pqPaymentNetworkStatus");
            if(!migration||!payment||!migrationStatus||!paymentStatus)return fail(__LINE__);
            const auto enabled=[](QObject *o){return o->property("enabled").toBool();};
            const auto content=[](QObject *o){return o->property("text").toString();};
            auto capture=[&](const QString &name,QObject *target)->bool {
                if(captureDirectory.isEmpty()||viewportWidth!=360)return true;
                auto *quickWindow=qobject_cast<QQuickWindow*>(window.get());
                auto *scroll=find("pqMigrationQaScroll");
                auto *flick=scroll?scroll->property("contentItem").value<QQuickItem*>():nullptr;
                auto *scrollContent=flick?flick->property("contentItem").value<QQuickItem*>():nullptr;
                auto *targetItem=qobject_cast<QQuickItem*>(target);
                if(!quickWindow||!flick||!scrollContent||!targetItem)return false;
                const auto y=targetItem->mapToItem(scrollContent,QPointF(0,0)).y();
                flick->setProperty("contentY",qMax(qreal(0),y-44));
                quickWindow->requestUpdate();QTest::qWait(100);
                const auto frame=quickWindow->grabWindow();
                const auto path=QDir(captureDirectory).filePath("pq-migration-"+language+"-"+name+"-360.png");
                if(frame.isNull()||!frame.save(path,"PNG"))return false;
                qInfo()<<"Captured production QML with synthetic model"<<path<<frame.size();
                return true;
            };
            const auto inactive=content(migrationStatus);
            if(inactive.isEmpty()||inactive.contains("0")||content(paymentStatus).isEmpty())return fail(__LINE__);
            if(language=="en"&&!inactive.contains("not activated"))return fail(__LINE__);
            if(language=="de"&&!inactive.contains("nicht aktiviert"))return fail(__LINE__);
            if(language=="cs"&&!inactive.contains(QString::fromUtf8("není aktivována")))return fail(__LINE__);
            if(enabled(migration)||enabled(payment)||!paymentStatus->property("visible").toBool())return fail(__LINE__);
            model.height(205);
            if(!QTest::qWaitFor([&]{return !enabled(migration)&&enabled(payment);}))return fail(__LINE__);
            const auto usedBalance=find("pqMigrationUseBalance"), source=find("pqMigrationSource"),fee=find("pqMigrationFee");
            auto *sourceLabel=find("pqMigrationSourceLabel"),*sourceHelp=find("pqMigrationSourceHelp");
            auto *feeLabel=find("pqMigrationFeeLabel"),*feeHelp=find("pqMigrationFeeHelp");
            auto *feeOptions=find("pqMigrationFeeOptions"),*feeSummary=find("pqMigrationFeeSummary");
            auto *batchHelp=find("pqMigrationBatchHelp");
            if(!usedBalance||!source||!fee||!sourceLabel||!sourceHelp||!feeLabel||!feeHelp||!feeOptions||!feeSummary||!batchHelp)return fail(__LINE__);
            if(content(fee)!="5.00"||fee->property("visible").toBool()||!content(feeSummary).contains("5.00"))return fail(__LINE__);
            if(language=="cs"&&content(sourceLabel)!=QString::fromUtf8("Kolik CATH chceš zabezpečit"))return fail(__LINE__);
            if(language=="en"&&content(sourceLabel)!="How much CATH do you want to protect?")return fail(__LINE__);
            if(language=="de"&&content(sourceLabel)!=QString::fromUtf8("Wie viel CATH möchtest du schützen?"))return fail(__LINE__);
            if(!sourceLabel->property("visible").toBool()||content(sourceHelp).isEmpty()||!content(batchHelp).contains("16"))return fail(__LINE__);
            if(!QMetaObject::invokeMethod(feeOptions,"clicked"))return fail(__LINE__);
            if(!QTest::qWaitFor([&]{return fee->property("visible").toBool()&&feeLabel->property("visible").toBool();}))return fail(__LINE__);
            fee->setProperty("text","0.20");
            if(!QMetaObject::invokeMethod(usedBalance,"clicked")||source->property("text").toString()!="10.00000000"||fee->property("text").toString()!="0.20")return fail(__LINE__);
            // Filled fields must retain distinct, visible names; the original
            // placeholder-only UI lost both labels as soon as the user typed.
            if(!sourceLabel->property("visible").toBool()||!feeLabel->property("visible").toBool()
                ||content(sourceLabel)==content(feeLabel)||!content(feeSummary).contains("0.20"))return fail(__LINE__);
            auto *disclosureText=disclosure->property("contentItem").value<QQuickItem*>();
            if(!disclosureText)return fail(__LINE__);
            if(!QTest::qWaitFor([&]{
                const auto available=disclosureText->width()-disclosureText->property("leftPadding").toReal()-disclosureText->property("rightPadding").toReal();
                return disclosureText->property("wrapMode").toInt()!=0 && disclosureText->property("lineCount").toInt()>=1
                    && disclosureText->height()+0.5>=disclosureText->property("contentHeight").toReal()
                    && disclosureText->property("contentWidth").toReal()<=available+0.5
                    && sourceLabel->property("width").toReal()<=viewportWidth;
            })) {
                qCritical()<<"Disclosure geometry"<<language<<viewportWidth<<"item"<<disclosureText->width()<<disclosureText->height()
                    <<"content"<<disclosureText->property("contentWidth")<<disclosureText->property("contentHeight")
                    <<"padding"<<disclosureText->property("leftPadding")<<disclosureText->property("rightPadding")
                    <<"lines"<<disclosureText->property("lineCount")<<"wrap"<<disclosureText->property("wrapMode");
                return fail(__LINE__);
            }
            if(!capture("entry",sourceLabel))return fail(__LINE__);
            disclosure->setProperty("checked",true);
            if(!QTest::qWaitFor([&]{return enabled(migration)&&enabled(payment)&&content(migrationStatus).contains("205")&&!paymentStatus->property("visible").toBool();}))return fail(__LINE__);
            auto *readiness=find("pqMigrationReadiness"),*verify=find("pqMigrationVerifyBackup");
            if(!readiness||!verify)return fail(__LINE__);
            for(const QString reason:{"locked","inactive","backup_error","backup","visibility","node","sync","verify","history","other_payment","busy","no_funds"}) {
                model.v["readiness"]=reason;
                model.v["canPreview"]=false;
                emit model.changed();
                if(!QTest::qWaitFor([&]{return !enabled(migration)&&!content(readiness).isEmpty()
                    && verify->property("visible").toBool()==(reason=="backup"||reason=="verify");}))return fail(__LINE__);
                if(reason=="history") {
                    if(language=="en"&&!content(readiness).startsWith("First I will verify"))return fail(__LINE__);
                    if(language=="de"&&!content(readiness).startsWith(QString::fromUtf8("Zuerst prüfe ich")))return fail(__LINE__);
                }
            }
            model.v["state"]="owner_proof";model.v["readiness"]="verify";
            emit model.changed();
            auto *ownerProofStatus=find("pqMigrationStatus");
            if(!ownerProofStatus||!verify->property("visible").toBool())return fail(__LINE__);
            if(language=="en"&&!content(ownerProofStatus).startsWith("The original signature"))return fail(__LINE__);
            if(language=="de"&&!content(ownerProofStatus).startsWith(QString::fromUtf8("Die ursprüngliche Signatur")))return fail(__LINE__);
            if(model.approveClicks!=0||model.previewClicks!=0)return fail(__LINE__);
            model.v["state"]="ready";
            model.v["readiness"]="";
            model.v["canPreview"]=true;
            emit model.changed();
            if(!QTest::qWaitFor([&]{return enabled(migration)&&!verify->property("visible").toBool();}))return fail(__LINE__);
            model.height(0);
            if(!QTest::qWaitFor([&]{return !enabled(migration)&&!enabled(payment)&&content(migrationStatus)==inactive&&paymentStatus->property("visible").toBool();}))return fail(__LINE__);
            model.height(205);
            // Preparation failure leaves the user's amount and fee available
            // for correction, but requires fresh disclosure before retrying.
            model.rejectPreview=true;
            if(!QMetaObject::invokeMethod(migration,"clicked"))return fail(__LINE__);
            if(model.previewClicks!=1||model.approveClicks!=0||content(source)!="10.00000000"||content(fee)!="0.20"
                ||disclosure->property("checked").toBool()||model.v["hasDraft"].toBool())return fail(__LINE__);
            model.rejectPreview=false;
            model.v["approved"]=true;model.v["lastTxid"]=QString(64,'a');model.v["stopped"]=true;
            emit model.changed();
            if(!QTest::qWaitFor([&]{return refresh->property("visible").toBool()&&enabled(refresh)&&content(last).contains(QString(64,'a'));}))return fail(__LINE__);
            if(!QMetaObject::invokeMethod(refresh,"clicked")||model.refreshClicks!=1||model.approveClicks!=0)return fail(__LINE__);

            auto *start=find("pqMigrationStartNewBatch"),*continuation=find("pqMigrationContinuationInfo");
            auto *approve=find("pqMigrationApprove"),*cancel=find("pqMigrationCancel"),*stop=find("pqMigrationStop");
            if(!start||!continuation||!approve||!cancel||!stop)return fail(__LINE__);
            const auto visible=[](QObject *o){return o->property("visible").toBool();};
            if(language=="en"&&content(start)!="Prepare another protection plan")return fail(__LINE__);
            if(language=="de"&&content(start)!=QString::fromUtf8("Weiteren Schutzplan vorbereiten"))return fail(__LINE__);
            if(language=="cs"&&content(start)!=QString::fromUtf8("Připravit další plán zabezpečení"))return fail(__LINE__);

            // Confirmed history must offer an explicit fresh preparation, even
            // when the previous consent was stopped, paused or exhausted.
            bool reviewCaptured=false;
            for(const QString previous:{"stopped","paused","done","confirmed"}) {
                model.v["stopped"]=previous=="stopped";model.v["paused"]=previous=="paused";
                model.v["state"]=previous;model.v["newBatch"]=false;model.v["canPreview"]=false;
                model.v["hasDraft"]=false;model.v["canApprove"]=false;model.v["canStartNewBatch"]=false;
                model.v["readiness"]="verify";
                emit model.changed();
                if(!QTest::qWaitFor([&]{return visible(start)&&!enabled(start)&&!visible(source)&&!visible(fee)
                    &&visible(verify)&&visible(continuation)&&!content(continuation).isEmpty();}))return fail(__LINE__);

                model.v["readiness"]="";model.v["canStartNewBatch"]=true;
                emit model.changed();
                model.height(0);
                if(!QTest::qWaitFor([&]{return visible(start)&&!enabled(start);}))return fail(__LINE__);
                model.height(205);
                if(!QTest::qWaitFor([&]{return enabled(start)&&!visible(migration)&&!visible(approve);}))return fail(__LINE__);

                // A stale amount or disclosure from an abandoned attempt cannot
                // become consent for the next batch. Starting does not prepare
                // a transaction or approve a transfer.
                source->setProperty("text","99");fee->setProperty("text","9");disclosure->setProperty("checked",true);
                const int starts=model.startClicks,previews=model.previewClicks,approvals=model.approveClicks;
                if(!QMetaObject::invokeMethod(start,"clicked"))return fail(__LINE__);
                if(!QTest::qWaitFor([&]{return !visible(start)&&visible(source)&&!visible(fee)&&visible(migration)
                    &&!enabled(migration)&&!visible(approve)&&visible(stop)&&content(source).isEmpty()&&content(fee)=="5.00"
                    &&!disclosure->property("checked").toBool();}))return fail(__LINE__);
                if(model.startClicks!=starts+1||model.previewClicks!=previews||model.approveClicks!=approvals)return fail(__LINE__);
                if(!content(last).contains(QString(64,'a'))||!visible(last))return fail(__LINE__);

                if(!QMetaObject::invokeMethod(usedBalance,"clicked"))return fail(__LINE__);
                if(!QMetaObject::invokeMethod(feeOptions,"clicked")||!fee->property("visible").toBool())return fail(__LINE__);
                fee->setProperty("text","0.20");disclosure->setProperty("checked",true);
                if(!QTest::qWaitFor([&]{return enabled(migration);}))return fail(__LINE__);
                if(!QMetaObject::invokeMethod(migration,"clicked"))return fail(__LINE__);
                if(!QTest::qWaitFor([&]{return visible(approve)&&enabled(approve)&&visible(cancel)&&!visible(source);}))return fail(__LINE__);
                if(model.previewClicks!=previews+1||model.approveClicks!=approvals||model.requestedSource!="10.00000000"
                    ||model.requestedFee!="0.20"||!model.requestedDisclosure||disclosure->property("checked").toBool())return fail(__LINE__);
                for(const auto &[name,amount]:{std::pair{"pqMigrationReviewRequested","10.00000000"},
                    std::pair{"pqMigrationReviewPrincipal","1.80000000"},std::pair{"pqMigrationReviewFee","0.20000000"},
                    std::pair{"pqMigrationReviewDebit","2.00000000"},std::pair{"pqMigrationReviewPartial","8.00000000"},
                    std::pair{"pqMigrationPlanCount","2"}}) {
                    auto *row=find(name);
                    if(!row||!visible(row)||!content(row).contains(QString::fromLatin1(amount)))return fail(__LINE__);
                    if(!QTest::qWaitFor([&]{return row->property("width").toReal()<=viewportWidth
                        && row->property("height").toReal()>=row->property("contentHeight").toReal();}))return fail(__LINE__);
                }
                if(!reviewCaptured){
                    if(!capture("review",find("pqMigrationReviewRequested")))return fail(__LINE__);
                    reviewCaptured=true;
                }

                const int discarded=model.discardClicks;
                if(!QMetaObject::invokeMethod(cancel,"clicked"))return fail(__LINE__);
                if(!QTest::qWaitFor([&]{return visible(start)&&enabled(start)&&!visible(approve)&&!visible(source);}))return fail(__LINE__);
                if(model.discardClicks!=discarded+1||model.approveClicks!=approvals
                    ||model.v["stopped"].toBool()!=(previous=="stopped")||model.v["paused"].toBool()!=(previous=="paused"))return fail(__LINE__);

                if(!QMetaObject::invokeMethod(start,"clicked"))return fail(__LINE__);
                if(!QTest::qWaitFor([&]{return visible(stop)&&visible(source);}))return fail(__LINE__);
                if(content(source)!="10.00000000"||content(fee)!="0.20"||disclosure->property("checked").toBool()
                    ||enabled(migration)||model.approveClicks!=approvals)return fail(__LINE__);
                const int stops=model.stopClicks;
                if(!QMetaObject::invokeMethod(stop,"clicked"))return fail(__LINE__);
                if(!QTest::qWaitFor([&]{return visible(start)&&!visible(source)&&!visible(approve);}))return fail(__LINE__);
                if(model.stopClicks!=stops+1||model.approveClicks!=approvals||!content(last).contains(QString(64,'a')))return fail(__LINE__);
            }
            source->setProperty("text","275479.28614923");fee->setProperty("text","275479");disclosure->setProperty("checked",true);
            model.v["entrySession"]="wallet-b";emit model.changed();
            if(!QTest::qWaitFor([&]{return content(source).isEmpty()&&content(fee)=="5.00"
                &&!disclosure->property("checked").toBool();}))return fail(__LINE__);
            qInfo()<<"Dormant/review, amount/fee labels, wrapped disclosure and fresh new-batch consent passed"<<language<<viewportWidth;
        }
        app.removeTranslator(&translator);
    }
    return 0;
}
#include "test_pq_dormant_ui.moc"
