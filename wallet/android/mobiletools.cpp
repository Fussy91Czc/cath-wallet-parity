#include "mobiletools.h"
#include "nativewallet.h"
#include "walletbooks.h"
#include <QGuiApplication>
#include <QSet>
#include <QTimer>
#include <QDateTime>
#include <QCryptographicHash>
#ifndef Q_OS_ANDROID
#include "addressqr.h"
#include <QBuffer>
#include <QFileInfo>
#include <QMediaPlayer>
#include <QAudioOutput>
#endif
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
    const auto elapsed = []{
        return QJniObject::callStaticMethod<jlong>("android/os/SystemClock","elapsedRealtime","()J");
    };
    privacyTimer.setSingleShot(true);
    privacyTimer.setTimerType(Qt::PreciseTimer);
    connect(&privacyTimer,&QTimer::timeout,this,[this,elapsed]{
        const auto now=elapsed();
        if (backgroundPrivacy.expired(now)) {
            if (wallet.isOpen() && !curtain) { curtain=true; emit changed(); }
        } else if (const auto remaining=backgroundPrivacy.remaining(now); remaining>0) {
            privacyTimer.start(remaining);
        }
    });
    connect(qGuiApp,&QGuiApplication::applicationStateChanged,this,[this,elapsed](Qt::ApplicationState state){
        if (state == Qt::ApplicationActive) {
            privacyTimer.stop();
            if (backgroundPrivacy.returnToApp(elapsed()) && wallet.isOpen()) curtain=true;
            // Publish lock and removal of the temporary privacy screen together.
            redacted=false;
            emit changed();
            return;
        }
        // Cover the UI immediately even while the authentication grace period
        // is active. Neither the cover nor the lock stops node / wallet sync.
        if (!redacted) { redacted=true; emit changed(); }
        if (state == Qt::ApplicationHidden || state == Qt::ApplicationSuspended) {
            cancelBioSetup();
            if (wallet.isOpen()) wallet.hideWords();
            const auto now=elapsed();
            backgroundPrivacy.leave(now);
            if (backgroundPrivacy.expired(now)) {
                if (wallet.isOpen() && !curtain) { curtain=true; emit changed(); }
            } else {
                privacyTimer.start(backgroundPrivacy.remaining(now));
            }
        }
    });
    connect(&books,&WalletBooks::switching,this,[this]{++operation;clearRestore();cancelBioSetup();curtain=false;QJniObject::callStaticMethod<void>(security,"cancel","()V");report({});});
    connect(&wallet,&NativeWallet::closed,this,[this]{++operation;clearRestore();cancelBioSetup();curtain=false;emit changed();});
    connect(&wallet, &NativeWallet::changed, this, &MobileTools::completeBioSetup);
    connect(&books,&WalletBooks::changed,this,&MobileTools::changed);
#else
    desktopPlayer=new QMediaPlayer(this);
    desktopAudio=new QAudioOutput(this);
    desktopPlayer->setAudioOutput(desktopAudio);
    desktopAudio->setVolume(0.65f);
    connect(desktopPlayer,&QMediaPlayer::errorOccurred,this,[this](QMediaPlayer::Error,const QString &){
        report(tr("Vybraný zvuk oznámení se nepodařilo přehrát."));
    });
    connect(&wallet,&NativeWallet::closed,this,[this]{desktopPlayer->stop();report({});});
#endif
    connect(&wallet,&NativeWallet::historyLoaded,this,&MobileTools::history);
}
MobileTools::~MobileTools(){
#ifdef Q_OS_ANDROID
    activeTools=nullptr;
#endif
    clearRestore();
    cancelBioSetup();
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
namespace { constexpr char syncService[]="eu/lajkto/cathwallet/CathSyncService"; }
bool MobileTools::backgroundSyncEnabled() const {return option(syncService,"enabled");}
bool MobileTools::backgroundSyncRunning() const {return option(syncService,"running");}
bool MobileTools::backgroundSyncUnavailable() const {return option(syncService,"unavailable");}
void MobileTools::setBackgroundSyncEnabled(bool value) {
    if (value==backgroundSyncEnabled() && !backgroundSyncUnavailable()) return;
    QJniObject::callStaticMethod<void>(syncService,"setEnabled","(Z)V",jboolean(value));
    emit backgroundSyncChanged();
}
bool MobileTools::alerts() const{return option(extras,"alerts");}
bool MobileTools::sound() const{return option(extras,"sound");}
bool MobileTools::customSound() const{return option(extras,"custom");}
bool MobileTools::bundledSound() const { return option(extras, "bundledSound"); }
bool MobileTools::notificationsAllowed() const { return option(extras, "notificationsAllowed"); }
int MobileTools::biometricState() const { return QJniObject::callStaticMethod<jint>(security, "state", "()I"); }
void MobileTools::openBioSettings() { QJniObject::callStaticMethod<void>(security, "openEnrollment", "()V"); }
void MobileTools::notificationSettings() { QJniObject::callStaticMethod<void>(extras, "notificationSettings", "()V"); }
void MobileTools::testNotification() { QJniObject::callStaticMethod<void>(extras, "testNotification", "()V"); }
bool MobileTools::nfc() const{return option(security,"hasNfc");}
bool MobileTools::enrolled() const{return QJniObject::callStaticMethod<jboolean>(security,"enrolled","(Ljava/lang/String;)Z",QJniObject::fromString(books.activeId()).object());}
void MobileTools::setAlerts(bool value){QJniObject::callStaticMethod<void>(extras,"setAlerts","(Z)V",jboolean(value));emit changed();}
void MobileTools::setSound(bool value){QJniObject::callStaticMethod<void>(extras,"setSound","(Z)V",jboolean(value));emit changed();}
void MobileTools::chooseSound(){QJniObject::callStaticMethod<void>(extras,"chooseSound","()V");}
void MobileTools::useBuiltInSound(bool cath) {
    QJniObject::callStaticMethod<void>(extras, "builtInSound", "(Z)V", jboolean(cath));
}
QString MobileTools::qrImage(const QString &address) const {
    return QJniObject::callStaticObjectMethod(extras, "qrImage", "(Ljava/lang/String;)Ljava/lang/String;",
        QJniObject::fromString(address).object()).toString();
}
void MobileTools::showQr(const QString &address){QJniObject::callStaticMethod<void>(extras,"showQr","(Ljava/lang/String;)V",QJniObject::fromString(address).object());}
void MobileTools::scan(){QJniObject::callStaticMethod<void>(extras,"scan","()V");}
void MobileTools::changeBio(const QString &password, bool enable) {
    if (curtain || books.busy() || password.isEmpty() || !wallet.exists()) return;
    if (!wallet.isOpen()) {
        if (wallet.busy()) return;
        pendingBioBook = books.activeId();
        pendingBioPassword = password;
        pendingBioEnable = enable;
        wallet.access(password);
        return;
    }
    if (!wallet.matchesPassword(password)) return report(tr("Heslo peněženky nesouhlasí."));
    if (enable) bio(books.activeId(), password, true);
    else QJniObject::callStaticMethod<void>(security, "forget", "(Ljava/lang/String;)V", QJniObject::fromString(books.activeId()).object());
}
void MobileTools::completeBioSetup() {
    if (pendingBioPassword.isEmpty() || (!wallet.isOpen() && wallet.busy())) return;
    QString password;
    password.swap(pendingBioPassword);
    const bool same = pendingBioBook == books.activeId();
    const bool enable = pendingBioEnable;
    cancelBioSetup();
    if (same && wallet.isOpen() && qGuiApp->applicationState() == Qt::ApplicationActive) changeBio(password, enable);
    else if (same && !wallet.isOpen()) report(wallet.property("status").toString());
    password.fill(QChar(0));
}
void MobileTools::enableBio(const QString &p) { changeBio(p, true); }
void MobileTools::disableBio(const QString &p) { changeBio(p, false); }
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
#else
bool MobileTools::backgroundSyncEnabled() const {return false;}
bool MobileTools::backgroundSyncRunning() const {return false;}
bool MobileTools::backgroundSyncUnavailable() const {return false;}
void MobileTools::setBackgroundSyncEnabled(bool) {}
bool MobileTools::alerts()const{return store.value("desktop/alerts",true).toBool();}
bool MobileTools::sound()const{return store.value("desktop/sound",true).toBool();}
bool MobileTools::customSound()const{return !store.value("desktop/soundFile").toUrl().isEmpty();}
bool MobileTools::bundledSound()const{return !customSound();}
bool MobileTools::notificationsAllowed()const{return true;}
int MobileTools::biometricState()const{return 12;}
void MobileTools::openBioSettings(){} void MobileTools::notificationSettings(){}
void MobileTools::testNotification(){desktopNotice(tr("CATH: zkušební oznámení platby"));}
QString MobileTools::qrImage(const QString &address)const {
    const auto image=cath_qr::encode(address);
    if (image.isNull()) return {};
    QByteArray data;QBuffer buffer(&data);
    if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer,"PNG")) return {};
    return QStringLiteral("data:image/png;base64,")+QString::fromLatin1(data.toBase64());
}
bool MobileTools::nfc()const{return false;} bool MobileTools::enrolled()const{return false;}
void MobileTools::setAlerts(bool value){store.setValue("desktop/alerts",value);emit changed();}
void MobileTools::setSound(bool value){store.setValue("desktop/sound",value);if(!value)desktopPlayer->stop();emit changed();}
void MobileTools::chooseSound(){}
void MobileTools::useBuiltInSound(bool){store.remove("desktop/soundFile");report({});}
void MobileTools::showQr(const QString&){} void MobileTools::scan(){}
void MobileTools::enableBio(const QString&){} void MobileTools::disableBio(const QString&){} void MobileTools::unlock(){}
void MobileTools::writeCard(const QString&,const QString&){} void MobileTools::readCard(const QString&,const QString&){}
void MobileTools::desktopNotice(const QString &message) {
    if (!alerts()) return;
    emit paymentNotice(message);
    if (!sound()) return;
    auto file=store.value("desktop/soundFile").toUrl();
    if (!file.isLocalFile() || !QFileInfo(file.toLocalFile()).isFile())
        file=QUrl(QStringLiteral("qrc:/cath-sounds/cath_payment.wav"));
    desktopPlayer->stop();
    desktopPlayer->setSource(file);
    desktopPlayer->play();
}
#endif
void MobileTools::scanFile(const QUrl &file) {
#ifndef Q_OS_ANDROID
    if (!wallet.isOpen()) return;
    const auto address=cath_qr::decodeFile(file);
    if (address.isEmpty()) {report(tr("Obrázek neobsahuje jediný čitelný QR kód adresy CATH."));return;}
    report({});
    emit scanned(address);
#else
    Q_UNUSED(file);
#endif
}
void MobileTools::setDesktopSound(const QUrl &file) {
#ifndef Q_OS_ANDROID
    const QFileInfo info(file.isLocalFile()?file.toLocalFile():QString());
    if (!info.isFile() || info.size()<=0 || info.size()>20*1024*1024 ||
        !QStringList{"wav","mp3","ogg","flac","m4a"}.contains(info.suffix().toLower())) {
        report(tr("Zvol podporovaný místní zvukový soubor do 20 MB."));return;
    }
    store.setValue("desktop/soundFile",file);report({});
#else
    Q_UNUSED(file);
#endif
}
void MobileTools::history() {
    if (!wallet.isOpen() || wallet.m_address.isEmpty()) return;
    const QString prefix=android()?QStringLiteral("android/receipts/"):QStringLiteral("desktop/receipts/");
    const QString key=prefix+QString::fromLatin1(QCryptographicHash::hash(wallet.m_address.toUtf8(),QCryptographicHash::Sha256).toHex())+"/";
    const auto now=QDateTime::currentSecsSinceEpoch();
    const auto since=store.value(key+"from",-1).toLongLong();
    const auto watermark=store.value(key+"watermark",since).toLongLong();
    const bool baseline=since<0 || !store.contains(key+"watermark");
    QStringList knownList=store.value(key+"ids").toStringList();
    QSet<QString> known(knownList.begin(),knownList.end());
    qint64 latest=watermark;
    int notices=0;
    for (const auto &value:wallet.m_history) {
        const auto row=value.toMap();
        const auto id=row.value("id").toString();
        const auto stamp=row.value("timestamp").toLongLong();
        if (!row.value("incoming").toBool() || row.value("failed").toBool() || id.size()!=64 || stamp<=0) continue;
        latest=qMax(latest,stamp);
        // Full-history pagination must not replay old alerts when IDs roll over.
        if (!baseline && since>=0 && stamp>=since && stamp>=watermark && !known.contains(id) && alerts()) {
#ifdef Q_OS_ANDROID
            QJniObject::callStaticMethod<void>(extras,"payment","(Ljava/lang/String;)V",QJniObject::fromString(id).object());
#else
            ++notices;
#endif
        }
        if (!known.contains(id) && stamp>=qMax(since,watermark)) {
            known.insert(id);knownList.append(id);
        }
    }
    while (knownList.size()>512) knownList.removeFirst();
    store.setValue(key+"ids",knownList);
    if (since<0) store.setValue(key+"from",now);
    store.setValue(key+"watermark",qMax(latest,baseline?now:since));
#ifndef Q_OS_ANDROID
    if (notices>0) desktopNotice(tr("CATH: nová příchozí platba"));
#else
    Q_UNUSED(notices);
#endif
}
void MobileTools::cancelBioSetup() {
    pendingBioPassword.fill(QChar(0)); pendingBioPassword.clear(); pendingBioBook.clear();
}
void MobileTools::passwordUnlock(const QString &p){
    if(curtain&&wallet.matchesPassword(p)){curtain=false;report({});}else report(tr("Heslo peněženky nesouhlasí."));
}
void MobileTools::receive(const QString &kind,const QString &book,QString value){
    if(!book.isEmpty()&&book!=books.activeId()){value.fill(QChar(0));return;}
    if(kind=="settings"){report({});}
    else if(kind=="backgroundSyncChanged") emit backgroundSyncChanged();
    else if(kind=="backgroundSyncStopped") { emit backgroundSyncStopped(); emit backgroundSyncChanged(); }
    else if(kind=="bioEnabled")report(tr("Biometrické odemykání je zapnuté."));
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
