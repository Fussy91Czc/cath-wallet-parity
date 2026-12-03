#include "mining.h"
#include "cathnetwork.h"
#include "embedded_miner.h"
#include <QRegularExpression>
#include <QDateTime>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#endif

Mining::Mining(QObject *parent) : QObject(parent), context(new QObject)
{
    selectedAlgorithm=qBound(0,settings.value("mining/algorithm",2).toInt(),2);
    threadCount = qBound(1,settings.value("mining/threads",1).toInt(),maxThreads());
    loadLimit = qBound(10,settings.value("mining/cpu",50).toInt(),100);
    soloMode = settings.value("mining/solo", false).toBool();
    startAutomatically = settings.value("mining/autoStart", false).toBool();
    savedAddress = settings.value("mining/publicAddress").toString();
    const int savedProfile = settings.value("mining/mobileProfile", 0).toInt();
    selectedProfile = savedProfile >= 0 && savedProfile <= 4 ? savedProfile : 0;
    context->moveToThread(&thread);
    connect(&thread,&QThread::finished,context,&QObject::deleteLater);
    thread.start();
#ifdef Q_OS_ANDROID
    serviceTimer.setInterval(500);
    connect(&serviceTimer,&QTimer::timeout,this,[this]{
        if (QJniObject::callStaticMethod<jboolean>("eu/lajkto/cathwallet/CathMiningService",
                                                   "consumeStopRequest","()Z")) stop();
    });
#endif
}

Mining::~Mining()
{
    stop();
    QMetaObject::invokeMethod(context, []{}, Qt::BlockingQueuedConnection);
    thread.quit();
    thread.wait();
}

int Mining::maxThreads() const { return qMax(1,QThread::idealThreadCount()); }
void Mining::setAlgorithm(int index)
{
    if (index<0 || index>2 || index==selectedAlgorithm) return;
    const QString address=running ? activeAddress : QString();
    if (running) stopWorker(false);
    selectedAlgorithm=index;
    settings.setValue("mining/algorithm",index);
    if (!address.isEmpty()) startWorker(address,false);
    emit changed();
}
QString Mining::endpoint() const {
    return QStringLiteral("%1:%2").arg(QString::fromLatin1(cath_mainnet::pool_host)).arg(cath_mainnet::sha256d_port+selectedAlgorithm);
}
void Mining::setMobileProfile(int value)
{
    if (value < 0 || value > 4) return;
    if (!mobileProfiles() || running || selectedProfile == value) return;
    selectedProfile = value;
    settings.setValue("mining/mobileProfile", value);
    emit changed();
}
void Mining::setThreads(int n)
{
    n=qBound(1,n,maxThreads());
    if (running || n==threadCount) return;
    threadCount=n; settings.setValue("mining/threads",n); emit changed();
}
void Mining::setLimit(int n)
{
    n=qBound(10,n,100);
    if (running || n==loadLimit) return;
    loadLimit=n; settings.setValue("mining/cpu",n); emit changed();
}
void Mining::setSolo(bool enabled)
{
    if (running || enabled == soloMode) return;
    soloMode = enabled;
    settings.setValue("mining/solo", enabled);
    emit changed();
}
void Mining::record(const QString &message, const QString &detail)
{
    if (message.isEmpty()) return;
    if (!events.isEmpty() && detail.isEmpty() && events.first().toMap().value("message") == message) return;
    if (events.size() >= 50) events.removeLast();
    events.prepend(QVariantMap{{"time",QDateTime::currentDateTime().toString("HH:mm:ss")},
                               {"message",message},{"detail",detail}});
    emit eventsChanged();
}
void Mining::setMineOnStartup(bool enabled)
{
    if (enabled == startAutomatically) return;
    startAutomatically = enabled;
    settings.setValue("mining/autoStart", enabled);
    emit changed();
}
void Mining::rememberAddress(const QString &address)
{
    static const QRegularExpression pattern(QStringLiteral("^C[1-9A-HJ-NP-Za-km-z]{94}$"));
    if (address == savedAddress || !pattern.match(address).hasMatch()) return;
    savedAddress = address;
    settings.setValue("mining/publicAddress", address);
    emit changed();
}
void Mining::switchWallet()
{
    stop();
    savedAddress.clear();
    settings.remove("mining/publicAddress");
    settings.sync();
    emit changed();
}
void Mining::startIfEnabled()
{
    if (startAutomatically) start(savedAddress);
}
void Mining::start(const QString &address) { startWorker(address,true); }
void Mining::startWorker(const QString &address,bool startService)
{
    static const QRegularExpression addressPattern(QStringLiteral("^C[1-9A-HJ-NP-Za-km-z]{94}$"));
    if (running || !addressPattern.match(address).hasMatch()) return;
#ifdef Q_OS_ANDROID
    if (startService && !QJniObject::callStaticMethod<jboolean>("eu/lajkto/cathwallet/CathActivity","startMiningService","()Z")) {
        statusText=QStringLiteral("Službu těžby se nepodařilo spustit."); record(statusText); emit changed(); return;
    }
    serviceTimer.start();
#endif
    events.clear();
    activeAddress = address;
    preparing=false; preparationPercent=0; memoryMode.clear(); safetyDetail.clear();
    effectiveDuty=effectiveThreads=0; jitActive=false; thermalStatus=-1;
    running=true;
    const auto id=++session;
    const auto algo=static_cast<cath_classic::Algorithm>(selectedAlgorithm);
    const quint16 port=cath_mainnet::sha256d_port+selectedAlgorithm;
    const int count=threadCount, percent=loadLimit, profile=selectedProfile;
    const QString poolMode = soloMode ? QStringLiteral("solo") : QStringLiteral("x");
    const QString workerName = address +
#ifdef Q_OS_ANDROID
                               QStringLiteral(".mobile");
#else
                               QStringLiteral(".desktop");
#endif
    acceptedShares=rejectedShares=0; hashRate=0;
    statusText=QStringLiteral("Připojuji se k poolu…");
    record(statusText);
    emit changed();
    QMetaObject::invokeMethod(context,[this,id,count,percent,profile,workerName,poolMode,algo,port] {
        worker=new EmbeddedMiner(context);
        auto status=[this,id](const QString &s){
            if (id==session && running) {if (statusText != s) record(s); statusText=s; emit changed();}
        };
        connect(worker,&EmbeddedMiner::status,this,status,Qt::QueuedConnection);
        connect(worker,&EmbeddedMiner::error,this,status,Qt::QueuedConnection);
        connect(worker,&EmbeddedMiner::notice,this,[this,id](const QString &message,const QString &detail) {
            if (id==session && running) record(message,detail);
        },Qt::QueuedConnection);
        connect(worker,&EmbeddedMiner::preparationChanged,this,[this,id](bool busy,int percent) {
            if (id!=session || !running) return;
            preparing=busy; preparationPercent=percent; emit changed();
        },Qt::QueuedConnection);
        connect(worker,&EmbeddedMiner::runtimeChanged,this,[this,id](const QString &mode,bool jit,int duty,int threads,const QString &detail) {
            if (id!=session || !running) return;
            memoryMode=mode; jitActive=jit; effectiveDuty=duty; effectiveThreads=threads; safetyDetail=detail; emit changed();
        },Qt::QueuedConnection);
        connect(worker,&EmbeddedMiner::deviceStateChanged,this,[this,id](int thermal) {
            if (id!=session || !running) return;
            thermalStatus=thermal; emit changed();
        },Qt::QueuedConnection);
        connect(worker,&EmbeddedMiner::safetyStopped,this,[this,id](const QString &reason) {
            if (id!=session || !running) return;
            stop(); safetyDetail=reason; statusText=reason; record(reason); emit changed();
        },Qt::QueuedConnection);
        connect(worker,&EmbeddedMiner::stats,this,[this,id](double rate,int a,int r){
            if (id!=session || !running) return;
            hashRate=rate; acceptedShares=a; rejectedShares=r; emit changed();
        },Qt::QueuedConnection);
        worker->start(QString::fromLatin1(cath_mainnet::pool_host),port,
                      workerName,poolMode,count,percent,profile,algo);
    },Qt::QueuedConnection);
}

void Mining::stop() { stopWorker(true); }
void Mining::stopWorker(bool stopService)
{
    if (!running) return;
    running=false; ++session; hashRate=0;
    preparing=false; preparationPercent=0; memoryMode.clear(); jitActive=false;
    effectiveDuty=effectiveThreads=0;
    activeAddress.clear();
    statusText=QStringLiteral("Těžba zastavena.");
    record(statusText);
    if(stopService)serviceTimer.stop();
#ifdef Q_OS_ANDROID
    if(stopService)QJniObject::callStaticMethod<void>("eu/lajkto/cathwallet/CathActivity","stopMiningService","()V");
#endif
    QMetaObject::invokeMethod(context,[this]{
        if (worker) { worker->stop(); delete worker; worker=nullptr; }
    },Qt::QueuedConnection);
    emit changed();
}
