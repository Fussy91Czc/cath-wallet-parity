// Entry point for the separate Android instrumentation build on a disposable AVD.
#include "nativewallet.h"
#include <QGuiApplication>
#include <QFile>
#include <QDir>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTimer>

int main(int argc,char **argv) {
    qputenv("ANDROID_OPENSSL_SUFFIX","_3");
    QGuiApplication app(argc,argv);
    QDir dir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)+"/cath-device-proof");
    QDir().mkpath(dir.path());
    NativeWallet sender(dir.filePath("sender")),receiver(dir.filePath("receiver")),restored(dir.filePath("restored"));
    QString password;
    for(int i=0;i<6;i++) password+=QString::number(QRandomGenerator::system()->generate(),16);
    int stage=0, ticks=0;
    QString id;
    auto progress=[&](const char *label) { qInfo("CATHDEVICE %s",label);ticks=0; };
    auto check=[&](bool ok,const char *label){ if(!ok){qWarning("CATHDEVICE FAIL %s",label);app.exit(2);} return ok; };
    QTimer clock;
    clock.setInterval(1000);
    QObject::connect(&clock,&QTimer::timeout,&app,[&] {
        if(++ticks>420){qWarning("CATHDEVICE TIMEOUT stage %d status %s",stage,qPrintable(sender.property("status").toString()));app.exit(3);return;}
        if(sender.busy() || receiver.busy() || restored.busy()) return;
        switch(stage) {
        case 0:
            if(!check(!sender.exists() && !receiver.exists() && !restored.exists(),"fresh test storage required")) return;
            sender.access(password);stage++;break;
        case 1:
            if(!check(sender.isOpen(),"sender creation")){qInfo("CATHDEVICE sender status %s",qPrintable(sender.property("status").toString()));return;}
            receiver.access(password);stage++;break;
        case 2:
            if(!check(receiver.isOpen(),"receiver creation"))return;
            qInfo("CATHDEVICE sender %s",qPrintable(sender.property("address").toString()));
            qInfo("CATHDEVICE receiver %s",qPrintable(receiver.property("address").toString()));
            sender.reveal("wrong");if(!check(sender.words().isEmpty(),"password rejection"))return;
            sender.reveal(password);stage++;break;
        case 3: {
            if(sender.words().isEmpty())return;
            if(!check(sender.words().split(' ').size()==25,"native mnemonic length"))return;
            restored.access(password,sender.words());sender.hideWords();stage++;break;
        }
        case 4:
            if(!check(restored.isOpen() && restored.property("address")==sender.property("address") && sender.words().isEmpty(),"restored address"))return;
            restored.lock();progress("restore-25-pass");stage++;break;
        case 5:
            if(sender.property("unlocked").toString()!="5") { if(ticks%7==0)sender.refresh();return; }
            sender.prepare(receiver.property("address").toString(),"1,25");stage++;break;
        case 6:
            if(!check(!sender.review().isEmpty(),"prepare payment"))return;
            id=sender.review().value("id").toString();
            sender.send();stage++;break;
        case 7:
            if(!check(sender.property("transferId").toString()==id,"relay payment"))return;
            qInfo("CATHDEVICE txid %s",qPrintable(id));progress("relay-pass");stage++;break;
        case 8: {
            auto height=[&](NativeWallet &w){for(const auto &e:w.property("history").toList()){
                const auto r=e.toMap();if(r.value("id").toString()==id)return r.value("height").toLongLong();}return qint64(0);};
            const auto a=height(sender),b=height(receiver);
            if(a>0 && a==b){qInfo("CATHDEVICE confirmed %lld",static_cast<long long>(a));sender.lock();receiver.lock();app.exit(0);return;}
            if(ticks%7==0){sender.refresh();receiver.refresh();}break;
        }
        }
    });
    progress("begin");clock.start();return app.exec();
}
