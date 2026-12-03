#include "mobiletools.h"
#include "nativewallet.h"
#include "walletbooks.h"
#include <QGuiApplication>
#include <QSet>
#include <QTimer>
#include <QDateTime>
#include <QCryptographicHash>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QJniEnvironment>
namespace {
constexpr char extras[]="eu/lajkto/cathwallet/WalletExtras",security[]="eu/lajkto/cathwallet/WalletSecurity";
MobileTools *activeTools=nullptr;
void JNICALL androidEvent(JNIEnv *,jclass,jstring type,jstring book,jstring value) {
    QString k=QJniObject(type).toString(),b=QJniObject(book).toString(),v=QJniObject(value).toString();
    QMetaObject::invokeMethod(qApp,[k,b,v=std::move(v)]() mutable {if(activeTools) activeTools->receive(k,b,std::move(v));},Qt::QueuedConnection);
}
bool option(const char *cls,const char *name){return QJniObject::callStaticMethod<jboolean>(cls,name,"()Z");}
void runCard(const QString &book,const QString &pass,const QString &words,bool write) {
    auto b=QJniObject::fromString(book), p=QJniObject::fromString(pass), w=QJniObject::fromString(words);
    QJniObject::callStaticMethod<void>(security,"card","(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Z)V",
        b.object(),p.object(),w.object(),jboolean(write));
}
void bio(const QString &book,const QString &pass,bool enroll){
    auto b=QJniObject::fromString(book),p=QJniObject::fromString(pass);
    QJniObject::callStaticMethod<void>(security,"biometric","(Ljava/lang/String;Ljava/lang/String;Z)V",b.object(),p.object(),jboolean(enroll));
}
}
#endif
MobileTools::MobileTools(NativeWallet &w,WalletBooks &b):wallet(w),books(b) {
#ifdef Q_OS_ANDROID
    activeTools=this;
    JNINativeMethod methods[]={{const_cast<char*>("event"),const_cast<char*>("(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V"),reinterpret_cast<void*>(androidEvent)}};
    QJniEnvironment env;env.registerNativeMethods(extras,methods,1);
    connect(qGuiApp,&QGuiApplication::applicationStateChanged,this,[this](Qt::ApplicationState state){
        if((state==Qt::ApplicationHidden||state==Qt::ApplicationSuspended)&&wallet.isOpen()&&enrolled()){curtain=true;wallet.hideWords();emit changed();}
    });
    connect(&books,&WalletBooks::switching,this,[this]{++operation;clearRestore();curtain=false;QJniObject::callStaticMethod<void>(security,"cancel","()V");report({});});
    connect(&wallet,&NativeWallet::closed,this,[this]{++operation;clearRestore();curtain=false;emit changed();});
    connect(&wallet,&NativeWallet::historyLoaded,this,&MobileTools::history);
    connect(&books,&WalletBooks::changed,this,&MobileTools::changed);
#endif
}
MobileTools::~MobileTools(){
#ifdef Q_OS_ANDROID
    activeTools=nullptr;
#endif
    clearRestore();
}
void MobileTools::report(const QString &s){message=s;emit changed();}
void MobileTools::clearRestore(){restorePassword.fill(QChar(0));restorePassword.clear();}
bool MobileTools::android() const {
#ifdef Q_OS_ANDROID
    return true;
#else
    return false;
#endif
}
#ifdef Q_OS_ANDROID
bool MobileTools::alerts() const{return option(extras,"alerts");}
bool MobileTools::sound() const{return option(extras,"sound");}
bool MobileTools::customSound() const{return option(extras,"custom");}
bool MobileTools::biometrics() const{return option(security,"available");}
bool MobileTools::nfc() const{return option(security,"hasNfc");}
bool MobileTools::enrolled() const{return QJniObject::callStaticMethod<jboolean>(security,"enrolled","(Ljava/lang/String;)Z",QJniObject::fromString(books.activeId()).object());}
void MobileTools::setAlerts(bool value){QJniObject::callStaticMethod<void>(extras,"setAlerts","(Z)V",jboolean(value));emit changed();}
void MobileTools::setSound(bool value){QJniObject::callStaticMethod<void>(extras,"setSound","(Z)V",jboolean(value));emit changed();}
void MobileTools::chooseSound(){QJniObject::callStaticMethod<void>(extras,"chooseSound","()V");}
void MobileTools::defaultSound(){QJniObject::callStaticMethod<void>(extras,"defaultSound","()V");}
void MobileTools::showQr(const QString &address){QJniObject::callStaticMethod<void>(extras,"showQr","(Ljava/lang/String;)V",QJniObject::fromString(address).object());}
void MobileTools::scan(){QJniObject::callStaticMethod<void>(extras,"scan","()V");}
void MobileTools::enableBio(const QString &p){if(!wallet.matchesPassword(p))return report(tr("Heslo peněženky nesouhlasí."));bio(books.activeId(),p,true);}
void MobileTools::disableBio(const QString &p){if(!wallet.matchesPassword(p))return report(tr("Heslo peněženky nesouhlasí."));QJniObject::callStaticMethod<void>(security,"forget","(Ljava/lang/String;)V",QJniObject::fromString(books.activeId()).object());}
void MobileTools::unlock(){if(enrolled())bio(books.activeId(),{},false);}
void MobileTools::writeCard(const QString &p,const QString &phrase){
    if(!wallet.matchesPassword(p))return report(tr("Heslo peněženky nesouhlasí."));
    if(phrase.size()<12)return report(tr("Zvol heslo ke kartě alespoň o 12 znacích."));
    const auto id=++operation;const auto book=books.activeId();
    wallet.call("query_key",{{"key_type","mnemonic"}},[this,id,book,phrase](QJsonObject r){
        QString words=r.value("key").toString().simplified();
        if(id==operation && !curtain && wallet.isOpen() && book==books.activeId() && words.split(' ').size()==25)runCard(book,phrase,words,true);
        else report(tr("Obnovovací fráze není dostupná."));
        words.fill(QChar(0));
    },[this]{report(tr("Obnovovací fráze není dostupná."));});
}
void MobileTools::readCard(const QString &p,const QString &phrase){
    if((wallet.exists()&&!wallet.matchesPassword(p))||(!wallet.exists()&&p.size()<8))return report(tr("Zkontroluj heslo peněženky."));
    if(phrase.size()<12)return report(tr("Zadej heslo k NFC záloze."));
    ++operation;clearRestore();restorePassword=p;runCard(books.activeId(),phrase,{},false);
    auto attempt=operation;QTimer::singleShot(95000,this,[this,attempt]{if(operation==attempt)clearRestore();});
}
void MobileTools::history(){
    if(!wallet.isOpen()||wallet.m_address.isEmpty())return;
    const QString key="android/receipts/"+QString::fromLatin1(QCryptographicHash::hash(wallet.m_address.toUtf8(),QCryptographicHash::Sha256).toHex())+"/";
    const qint64 since=store.value(key+"from",-1).toLongLong();
    QStringList list=store.value(key+"ids").toStringList();
    QSet<QString> known(list.begin(),list.end());
    for(const QVariant &v:wallet.m_history){const auto row=v.toMap();const QString id=row.value("id").toString();
        if(!row.value("incoming").toBool()||id.size()!=64||known.contains(id))continue;
        if(since>=0&&row.value("timestamp").toLongLong()>=since&&alerts())
            QJniObject::callStaticMethod<void>(extras,"payment","(Ljava/lang/String;)V",QJniObject::fromString(id).object());
        known.insert(id);list.append(id);
    }
    while(list.size()>160)list.removeFirst();store.setValue(key+"ids",list);
    if(since<0)store.setValue(key+"from",QDateTime::currentSecsSinceEpoch());
}
#else
bool MobileTools::alerts()const{return false;} bool MobileTools::sound()const{return false;}
bool MobileTools::customSound()const{return false;} bool MobileTools::biometrics()const{return false;}
bool MobileTools::nfc()const{return false;} bool MobileTools::enrolled()const{return false;}
void MobileTools::setAlerts(bool){} void MobileTools::setSound(bool){} void MobileTools::chooseSound(){}
void MobileTools::defaultSound(){} void MobileTools::showQr(const QString&){} void MobileTools::scan(){}
void MobileTools::enableBio(const QString&){} void MobileTools::disableBio(const QString&){} void MobileTools::unlock(){}
void MobileTools::writeCard(const QString&,const QString&){} void MobileTools::readCard(const QString&,const QString&){}
void MobileTools::history(){}
#endif
void MobileTools::passwordUnlock(const QString &p){
    if(curtain&&wallet.matchesPassword(p)){curtain=false;report({});}else report(tr("Heslo peněženky nesouhlasí."));
}
void MobileTools::receive(const QString &kind,const QString &book,QString value){
    if(!book.isEmpty()&&book!=books.activeId()){value.fill(QChar(0));return;}
    if(kind=="settings"){report({});}
    else if(kind=="scan")emit scanned(value);
    else if(kind=="unlock"){
        if(wallet.isOpen())passwordUnlock(value);else if(wallet.exists()&&!wallet.busy())wallet.access(value);
        value.fill(QChar(0));
    }else if(kind=="restore"){
        if(!restorePassword.isEmpty()&&!curtain)books.add("seed",restorePassword,value,{});
        clearRestore();value.fill(QChar(0));report(books.status());
    }else if(kind=="end")clearRestore();
    else if(kind=="written")report(tr("Zálohu jsem z karty znovu načetla a ověřila."));
    else if(kind=="updateReady"||kind=="updateFailed")emit downloadFinished(kind=="updateReady",value);
    else if(kind=="status")report(value);
}
