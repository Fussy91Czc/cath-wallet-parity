#include <QGuiApplication>
#include <QQmlEngine>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTranslator>
#include <QSignalSpy>
#include <QtTest/QTest>
#include <QDir>
#include <memory>

class OverviewProof: public QObject {
    Q_OBJECT
private slots:
    void compactLayoutAndCoherentAmounts_data(){
        QTest::addColumn<QString>("language");
        QTest::addColumn<int>("width");
        for (auto lang: {"cs","en","de"})
            for (auto width: {260,300,330,900})
                QTest::newRow(qPrintable(QString("%1-%2").arg(lang).arg(width)))<<QString(lang)<<width;
    }
    void compactLayoutAndCoherentAmounts(){
        QFETCH(QString,language);QFETCH(int,width);
        QTranslator translator;
        if(language!="cs"){
            QVERIFY(translator.load(QStringLiteral(CATH_QML_DIR "/translations/cath_")+language+".qm"));
            qApp->installTranslator(&translator);
        }
        QQmlEngine engine;
        QQmlComponent component(&engine,QUrl::fromLocalFile(QStringLiteral(CATH_QML_DIR "/WalletBalanceOverview.qml")));
        std::unique_ptr<QObject> object(component.create());
        QVERIFY2(object,qPrintable(component.errorString()));
        auto* panel=qobject_cast<QQuickItem*>(object.get());QVERIFY(panel);
        QQuickWindow window;window.setColor("#f8efd9");window.resize(width+20,780);
        panel->setParentItem(window.contentItem());panel->setX(10);panel->setY(12);panel->setWidth(width);
        panel->setProperty("language",language);
        panel->setProperty("syncText","Synchronisation 100%");
        window.show();
        auto find=[&](const char* name){return panel->findChild<QQuickItem*>(name);};
        auto total=find("combinedBalanceLine"),ordinary=find("classicBalanceLine"),protectedAmount=find("protectedBalanceLine");
        auto fresh=find("balanceFreshness"),protectedFresh=find("protectedFreshness"),sendable=find("classicSendableLine");
        auto pending=find("pendingMigrationBalanceHint"),details=find("balanceDetails"),shield=find("pqProtectionShield");
        QVERIFY(total&&ordinary&&protectedAmount&&fresh&&protectedFresh&&sendable&&pending&&details&&shield);
        auto val=[](QQuickItem* item){return item->property("text").toString();};
        auto set=[&](const char* name,QString value){QVERIFY(panel->setProperty(name,value));};
        auto withUnit=[&](QString v){if(language=="en")v.replace(",",".");return v+" CATH";};
        auto checkGeometry=[&]{
            QTRY_VERIFY(panel->implicitHeight()>0);
            // The real parent ColumnLayout sizes this item to implicitHeight.
            // Reproduce that layout contract and allow the scene to polish.
            for(int i=0;i<3;++i){panel->setHeight(panel->implicitHeight());QTest::qWait(20);}
            QVERIFY2(panel->implicitHeight()<420,qPrintable(QString::number(panel->implicitHeight())));
            for(auto item:{total,ordinary,protectedAmount,fresh,protectedFresh,sendable,pending,details}){
                if(!item->isVisible())continue;
                QVERIFY(item->width()<=width+0.5);
                if(item!=details){
                    QVERIFY2(item->property("contentWidth").toReal()<=item->width()+1,qPrintable(val(item)));
                    QVERIFY2(item->property("contentHeight").toReal()<=item->height()+1,qPrintable(val(item)));
                }
            }
        };
        QCOMPARE(val(total),QString("—"));QVERIFY(fresh->isVisible());
        QCOMPARE(val(protectedAmount),QString("—"));
        set("ordinaryFallback","123 456,123 456 78");
        set("historicalProtected","234567.23456788");
        QCOMPARE(val(ordinary),withUnit("123 456,12345678"));
        QCOMPARE(val(protectedAmount),withUnit("234 567,23456788"));
        QCOMPARE(val(total),QString("—"));QVERIFY(protectedFresh->isVisible());
        set("currentTotal","358 023,358 024 67");
        set("currentOrdinary","123 456,123 456 78");
        set("currentProtected","234567.23456789");
        set("sendable","122 345,012 345 67");
        panel->setProperty("protectionConfirmed",true);
        QCOMPARE(val(total),withUnit("358 023,35802467"));
        QVERIFY(!fresh->isVisible());QVERIFY(sendable->isVisible());
        QVERIFY(shield->property("source").toUrl().toString().contains("confirmed"));
        checkGeometry();
        // Clear current pair, preserve prior pair, never mix in new fallback.
        set("previousTotal","358 023,358 024 67");
        set("previousOrdinary","123 456,123 456 78");
        set("previousProtected","234567.23456789");
        set("currentTotal","");
        set("ordinaryFallback","1");
        set("protectedFallback","2");
        QCOMPARE(val(total),withUnit("358 023,35802467"));
        QCOMPARE(val(ordinary),withUnit("123 456,12345678"));
        QCOMPARE(val(protectedAmount),withUnit("234 567,23456789"));
        QVERIFY(fresh->isVisible());QVERIFY(!sendable->isVisible());
        QVERIFY(shield->property("source").toUrl().toString().contains("inactive"));
        panel->setProperty("migrationPending",true);
        QVERIFY(pending->isVisible());
        QCOMPARE(val(fresh),language=="cs"?QString("Naposledy ověřeno · aktualizuji…"):language=="en"?QString("Last verified · updating…"):QString("Zuletzt geprüft · aktualisiere…"));
        QCOMPARE(val(details),language=="cs"?QString("Podrobnosti a nastavení"):language=="en"?QString("Details and settings"):QString("Details und Einstellungen"));
        checkGeometry();
        QSignalSpy spy(panel,SIGNAL(detailsRequested()));
        QVERIFY(QMetaObject::invokeMethod(details,"clicked"));QCOMPARE(spy.count(),1);
        // No Number conversion or rounding beyond dropping trailing zeros.
        set("currentTotal","90071992.54740994");set("currentOrdinary","90071992.54740993");set("currentProtected","0.00000001");
        QCOMPARE(val(total),withUnit("90 071 992,54740994"));
        QCOMPARE(val(protectedAmount),withUnit("0,00000001"));
        checkGeometry();
        set("currentTotal","0");set("currentOrdinary","0");set("currentProtected","0.00000000");
        QCOMPARE(val(total),QString("0 CATH"));QVERIFY(!fresh->isVisible());
        if(language!="cs")qApp->removeTranslator(&translator);
    }
};
QTEST_MAIN(OverviewProof)
#include "main.moc"
