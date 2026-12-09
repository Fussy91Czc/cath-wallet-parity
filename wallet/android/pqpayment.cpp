#include "pqpayment.h"
#include "nativewallet.h"
#include "pqsetup.h"
#include "preferences.h"
#include "cathnetwork.h"
#include "pqpolicy.h"
#include <QCryptographicHash>
#include <QClipboard>
#include <QGuiApplication>
#include <QFile>
#include <QDir>
#include <QSaveFile>
#include <QFileInfo>
#include <QUuid>
#ifdef Q_OS_ANDROID
#include "pqbackupandroidio.h"
#endif
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QRegularExpression>
#include <algorithm>
#include <limits>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#endif

namespace {
const QByteArray genesis=QByteArray::fromHex(cath_mainnet::genesis);
using Review=cath_pq_payment::Review;
using Signed=cath_pq_payment::Signed;
constexpr quint64 unit=100000000;
QString digest(const QByteArray &b) {return QString::fromLatin1(b.toHex());}
QByteArray strictHex(const QString &s,int n)
{
    const auto bytes=QByteArray::fromHex(s.toLatin1());
    return s.size()==2*n && bytes.size()==n && digest(bytes)==s ? bytes : QByteArray{};
}
QString receiving(const QByteArray &owner)
{
    if(owner.size()!=32)return {};
    const auto check=QCryptographicHash::hash("CATH-PQ/ADDRESS/v1"+genesis+owner,QCryptographicHash::Sha256).left(4);
    return QString::fromLatin1(cath_mainnet::pq_address_prefix)+digest(owner)+u':'+digest(check);
}
std::optional<quint64> number(const QString &s)
{
    bool ok=false;auto value=s.toULongLong(&ok);return ok&&QString::number(value)==s?std::optional<quint64>(value):std::nullopt;
}
std::optional<quint64> amount(const QString &input)
{
    static const QRegularExpression rx("^(0|[1-9][0-9]{0,11})(?:[.,]([0-9]{1,8}))?$");
    const auto m=rx.match(input.trimmed());if(!m.hasMatch())return {};
    const auto n=m.captured(1).toULongLong(),f=m.captured(2).leftJustified(8,u'0').toULongLong();
    if(n>(std::numeric_limits<quint64>::max()-f)/unit)return {};
    return n*unit+f;
}
QString display(quint64 v){return QString::number(v/unit)+u'.'+QString::number(v%unit).rightJustified(8,u'0');}
bool ok(const QJsonObject &v){return v["status"].toString()=="OK"&&!v["untrusted"].toBool();}
// LAB3 uses the native per-byte fee policy and the same quantization as check_fee.
std::optional<quint64> estimatedFee(const QJsonObject &r,const Review &review){
    if(!ok(r))return {};
    const auto perByte=r["fee"].toInteger(-1), mask=r.contains("quantization_mask")?r["quantization_mask"].toInteger(-1):1;
    const auto weight=cath_pq_payment::serializedWeight(review);
    if(perByte<30 || mask<1 || !weight)return {};
    const auto m=quint64(mask),p=quint64(perByte),limit=std::numeric_limits<quint64>::max();
    if(weight>(limit-(m-1))/p)return {};
    return (weight*p+m-1)/m*m;
}
#ifndef Q_OS_WIN
bool syncFd(int fd){int result;do{result=::fsync(fd);}while(result<0&&errno==EINTR);return result==0;}
bool syncDir(const QString &dir){
    int fd=::open(QFile::encodeName(dir).constData(),O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    if(fd<0)return false;const bool flushed=syncFd(fd);::close(fd);return flushed;
}
#endif
bool durableWrite(const QString &directory,const QString &path,const QByteArray &bytes) {
#ifdef Q_OS_WIN
    const auto temp=QDir::toNativeSeparators(QDir(directory).filePath(".pq-v6-"+QUuid::createUuid().toString(QUuid::WithoutBraces)));
    const auto dest=QDir::toNativeSeparators(path);
    auto t=reinterpret_cast<LPCWSTR>(temp.utf16()),d=reinterpret_cast<LPCWSTR>(dest.utf16());
    HANDLE fd=CreateFileW(t,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_WRITE_THROUGH,nullptr);
    if(fd==INVALID_HANDLE_VALUE)return false;
    DWORD written=0;
    const bool saved=WriteFile(fd,bytes.constData(),DWORD(bytes.size()),&written,nullptr)&&
        written==DWORD(bytes.size())&&FlushFileBuffers(fd);
    const bool closed=CloseHandle(fd);
    if(!saved||!closed||!MoveFileExW(t,d,MOVEFILE_WRITE_THROUGH)){DeleteFileW(t);return false;}
    return true;
#else
    QSaveFile f(path);f.setDirectWriteFallback(false);
    return f.open(QIODevice::WriteOnly)&&f.setPermissions(QFileDevice::ReadOwner|QFileDevice::WriteOwner)&&
           f.write(bytes)==bytes.size()&&f.flush()&&syncFd(f.handle())&&f.commit()&&syncDir(directory);
#endif
}
bool durableArchive(const QString &directory,const QString &from,const QString &to) {
#ifdef Q_OS_WIN
    const auto source=QDir::toNativeSeparators(from),dest=QDir::toNativeSeparators(to);
    return MoveFileExW(reinterpret_cast<LPCWSTR>(source.utf16()),reinterpret_cast<LPCWSTR>(dest.utf16()),
                       MOVEFILE_WRITE_THROUGH)!=0;
#else
    return QFile::rename(from,to)&&syncDir(directory);
#endif
}
QByteArray readBackup(const QUrl &file) {
#ifdef Q_OS_ANDROID
    if(file.scheme()=="content")return cath_pq_backup::readAndroidDocument(file,17*1024).value_or(QByteArray());
#endif
    if(!file.isLocalFile())return {};
    QFile f(file.toLocalFile());
    if(!f.open(QIODevice::ReadOnly)||f.size()<=0||f.size()>17*1024)return {};
    auto bytes=f.read(17*1024+1);
    return f.error()==QFileDevice::NoError&&bytes.size()<=17*1024&&f.atEnd()?bytes:QByteArray{};
}
QJsonObject encode(const Review &r,const Signed &tx){
    return {{"schema",1},{"genesis",digest(r.genesis)},{"previous",digest(r.prevTx)},{"index",qint64(r.prevIndex)},
        {"owner",digest(r.owner)},{"recipient",digest(r.recipient)},{"source",QString::number(r.inputAmount)},
        {"amount",QString::number(r.recipientAmount)},{"change",QString::number(r.changeAmount)},{"fee",QString::number(r.fee)},
        {"txid",digest(tx.txid)},{"wire",digest(tx.wire)}};
}
bool matches(const cath_pq_scan::Output &o,const Review &r){return o.txid==digest(r.prevTx)&&o.index==r.prevIndex&&o.amount==r.inputAmount;}
}

PqPayment::PqPayment(NativeWallet &w,PqSetup &s,Preferences &p):wallet(w),setup(s),preferences(p)
{
    connect(&setup,&PqSetup::changed,this,&PqPayment::session);
    connect(&wallet,&NativeWallet::changed,this,&PqPayment::session);
    connect(&preferences,&Preferences::amountVisibilityChanged,this,&PqPayment::session);
    connect(&wallet.bridge,&NodeBridge::routeChanged,this,&PqPayment::session);
    policyTimer.setInterval(15000);
    connect(&policyTimer,&QTimer::timeout,this,&PqPayment::refreshReceivingPolicy);
    policyTimer.start();
    session();
}
void PqPayment::refreshReceivingPolicy() {
    if(cath_mainnet::pq_lab||address.isEmpty()||owner.isEmpty()||endpoint.isEmpty()||busy)return;
    const auto current=epoch;
    wallet.bridge.pqLocalPost("json_rpc",{{"jsonrpc","2.0"},{"id","pq-receiving-policy"},{"method","get_cath_pq_policy"},{"params",QJsonObject{}}},
        [this,current](QJsonObject response){
            if(current!=epoch)return;
            const bool ready=!response.contains("error")&&cath_pq_policy::active(response.value("result").toObject());
            if(networkReady!=ready){networkReady=ready;emit changed();}
        });
}
bool PqPayment::allowed() const {
    return cath_mainnet::pq_change_height>0 && setup.unlocked()&&wallet.isOpen()&&owner.size()==64&&setup.owner()==owner&&
        wallet.m_address==address&&preferences.readAmountVisibility(address)=="public"&&
        !endpoint.isEmpty()&&wallet.bridge.verifiedLocalEndpoint().toString()==endpoint;
}
QString PqPayment::directory() const {return wallet.dir.absolutePath();}
void PqPayment::session() {
    const auto a=setup.unlocked()&&wallet.isOpen()?wallet.m_address:QString();
    const auto o=a.isEmpty()?QString():setup.owner();
    const auto e=wallet.bridge.verifiedLocalEndpoint().toString(),v=a.isEmpty()?QString():preferences.readAmountVisibility(a);
    if(a==address&&o==owner&&v==choice&&e==endpoint)return;
    ++epoch;busy=false;draft.reset();previousBlock.clear();lastTxid.clear();minimumFee.clear();
    address=a;owner=o;choice=v;endpoint=e;
    pending=!a.isEmpty()&&!o.isEmpty()&&QFile::exists(QDir(directory()).filePath("pq-v6-pending.json"));
    networkReady=false;
    status(pending?"pending":allowed()?"ready":"blocked");
    refreshReceivingPolicy();
}
void PqPayment::status(const QString &s){state=s;emit changed();}
QVariantMap PqPayment::view() const {
    QVariantMap v{{"networkLab",cath_mainnet::pq_lab},{"activationHeight",qint64(cath_mainnet::pq_change_height)},{"state",state},{"allowed",allowed()},{"busy",busy},{"pending",pending},{"reviewing",draft.has_value()},
        {"address",(allowed() && (cath_mainnet::pq_lab||networkReady))?receiving(strictHex(owner,32)):QString()},{"txid",lastTxid},{"minimumFee",minimumFee}};
    if(draft){const auto &r=*draft;v["to"]=receiving(r.recipient);v["amount"]=display(r.recipientAmount);v["fee"]=display(r.fee);
        v["change"]=display(r.changeAmount);v["source"]=display(r.inputAmount);v["previous"]=digest(r.prevTx)+u'/'+QString::number(r.prevIndex);}
    return v;
}
void PqPayment::copyAddress() const {
    if(allowed()&&(cath_mainnet::pq_lab||networkReady))QGuiApplication::clipboard()->setText(receiving(strictHex(owner,32)));
}
void PqPayment::post(quint64 i,const QString &route,const QJsonObject &payload,cath_pq_scan::Answer next){
    if(i!=epoch||!allowed())return;
    wallet.bridge.pqLocalPost(route,payload,[this,i,next=std::move(next)](QJsonObject r){if(i==epoch&&allowed())next(std::move(r));});
}
void PqPayment::rpc(quint64 i,const QString &m,const QJsonObject &p,cath_pq_scan::Answer next){
    post(i,"json_rpc",{{"jsonrpc","2.0"},{"id","pq-send"},{"method",m},{"params",p}},
        [next=std::move(next)](QJsonObject r){next(r.contains("error")?QJsonObject{}:r["result"].toObject());});
}
void PqPayment::gate(quint64 i,std::function<void()> next){
    rpc(i,"get_cath_pq_policy",{},[this,next=std::move(next)](QJsonObject p){
        if(!cath_pq_policy::active(p)){networkReady=false;busy=false;status("inactive");return;}
        networkReady=true;
        next();
    });
}
void PqPayment::outputs(quint64 i,std::function<void(QList<Output>)> next){
    auto send=[this,i](const QString &route,const QJsonObject &p,cath_pq_scan::Answer answer){post(i,route,p,std::move(answer));};
    cath_pq_scan::runDetailed(owner,digest(genesis),send,[this,i,next=std::move(next)](bool good,quint64,quint64,QString,QList<Output> v){
        if(i!=epoch)return;
        if(!good){busy=false;status("unavailable");return;}
        next(std::move(v));
    },cath_mainnet::pq_lab?0:cath_mainnet::pq_migration_height);
}
void PqPayment::preview(QString destination,QString amountText,QString feeText){
    if(!allowed()||busy||pending||wallet.pqStakeExclusive())return;
    const auto parts=destination.trimmed().split(u':');
    const auto to=parts.size()==3?strictHex(parts[1],32):QByteArray();
    const auto a=amount(amountText),f=amount(feeText);
    draft.reset();minimumFee.clear();
    if(to.size()!=32||to==QByteArray(32,'\0')||destination!=receiving(to)||to==strictHex(owner,32)||
       !a||!f||!*a||!*f||*a>=std::numeric_limits<quint64>::max()-*f){status("invalid");return;}
    busy=true;status("scanning");const auto i=++epoch;
    gate(i,[this,i,to,a,f]{rpc(i,"get_fee_estimate",{{"grace_blocks",0}},[this,i,to,a,f](QJsonObject estimate){outputs(i,[this,to,a,f,estimate](QList<Output> list){
        std::sort(list.begin(),list.end(),[](const Output &x,const Output &y){
            if(x.amount!=y.amount)return x.amount<y.amount;
            return x.txid==y.txid?x.index<y.index:x.txid<y.txid;
        });
        auto it=std::find_if(list.cbegin(),list.cend(),[&](const Output &c){return c.amount>*a+*f;});
        busy=false;if(it==list.cend()){status("funds");return;}
        Review r;r.genesis=genesis;r.prevTx=strictHex(it->txid,32);r.prevIndex=it->index;r.owner=strictHex(owner,32);r.recipient=to;
        r.inputAmount=it->amount;r.recipientAmount=*a;r.fee=*f;r.changeAmount=it->amount-*a-*f;
        const auto min=estimatedFee(estimate,r);
        if(!min){status("unavailable");return;}
        if(r.fee<*min){minimumFee=display(*min);status("fee");return;}
        draft=r;previousBlock=it->block;status("review");
    });});});
}
void PqPayment::cancel(){if(pending)return;++epoch;busy=false;draft.reset();previousBlock.clear();status(allowed()?"ready":"blocked");}
std::optional<PqPayment::Record> PqPayment::load() const{
    const auto path=QDir(directory()).filePath("pq-v6-pending.json");
    if(QFileInfo(path).isSymLink())return {};
    QFile f(path);
    if(!f.open(QIODevice::ReadOnly)||f.size()<=0||f.size()>65536)return {};
    const auto bytes=f.read(65537);
    if(bytes.size()>65536||!f.atEnd()||f.error()!=QFileDevice::NoError)return {};
#ifndef Q_OS_WIN
    if(!syncDir(directory()))return {};
#endif
    const auto d=QJsonDocument::fromJson(bytes).object();
    if(d["schema"].toInt()!=1||d["genesis"].toString()!=digest(genesis)||d["owner"].toString()!=owner)return {};
    const auto a=number(d["amount"].toString()),input=number(d["source"].toString()),c=number(d["change"].toString()),fee=number(d["fee"].toString());
    auto index=d["index"].toInteger(-1);const auto wire=d["wire"].toString();
    if(!a||!input||!c||!fee||index<0||index>std::numeric_limits<quint32>::max()||wire.size()%2)return {};
    Review r;r.genesis=genesis;r.prevTx=strictHex(d["previous"].toString(),32);r.prevIndex=quint32(index);r.owner=strictHex(owner,32);
    r.recipient=strictHex(d["recipient"].toString(),32);r.inputAmount=*input;r.recipientAmount=*a;r.fee=*fee;r.changeAmount=*c;
    Signed tx{strictHex(d["txid"].toString(),32),strictHex(wire,wire.size()/2)};
    if(!cath_pq_payment::verify(r,tx))return {};return Record{r,tx};
}
bool PqPayment::persist(const Record &r) const{
    const QDir dir(directory());QLockFile l(dir.filePath("pq-v6-queue.lock"));
    if(!l.tryLock(0))return false;
    const auto path=dir.filePath("pq-v6-pending.json");
    if(QFile::exists(path)){const auto old=load();return old && old->signedTx.wire==r.signedTx.wire;}
    const auto bytes=QJsonDocument(encode(r.review,r.signedTx)).toJson(QJsonDocument::Compact);
    return durableWrite(directory(),path,bytes);
}
bool PqPayment::archive(const Record &r) const {
    const QDir dir(directory());QLockFile l(dir.filePath("pq-v6-queue.lock"));
    if(!l.tryLock(0))return false;
    const auto stored=load();
    return stored && stored->signedTx.wire==r.signedTx.wire &&
        durableArchive(directory(),dir.filePath("pq-v6-pending.json"),dir.filePath("pq-v6-"+digest(r.signedTx.txid)+".json"));
}
void PqPayment::confirm(const QUrl &file,const QString &code){
    if(!allowed()||busy||pending||!draft||wallet.pqStakeExclusive()||(state!="review" && state!="backup"))return;
    const auto data=readBackup(file);
    if(data.isEmpty()){status("backup");return;}
    const auto r=*draft;const auto signedTx=cath_pq_payment::signEnvelope(data,code,r);
    if(!signedTx||!cath_pq_payment::verify(r,*signedTx)){status("backup");return;}
    const auto i=++epoch;busy=true;status("scanning");const auto block=previousBlock;
    gate(i,[this,i,r,signedTx,block]{outputs(i,[this,i,r,signedTx,block](QList<Output> current){
        auto it=std::find_if(current.cbegin(),current.cend(),[&](const Output &o){return matches(o,r)&&o.block==block;});
        if(it==current.cend()){busy=false;draft.reset();status("changed");return;}
        rpc(i,"get_fee_estimate",{{"grace_blocks",0}},[this,r,signedTx](QJsonObject estimate){
            const auto min=estimatedFee(estimate,r);
            if(!min){busy=false;draft.reset();status("unavailable");return;}
            if(r.fee<*min){busy=false;draft.reset();minimumFee=display(*min);status("fee");return;}
            if(!persist({r,*signedTx})){busy=false;status("storage");return;}
            pending=true;busy=false;draft.reset();lastTxid=digest(signedTx->txid);status("pending");reconcile();
        });
    });});
}
void PqPayment::reconcile(){
    if(!allowed()||busy||!pending||wallet.pqStakeExclusive())return;
    const auto record=load();if(!record){status("storage");return;}
    const auto i=++epoch;busy=true;lastTxid=digest(record->signedTx.txid);status("checking");
    gate(i,[this,i,record]{post(i,"get_transactions",{{"txs_hashes",QJsonArray{lastTxid}},{"prune",false}},
        [this,i,record](QJsonObject r){
            const auto rows=r["txs"].toArray();
            if(!ok(r)){busy=false;status("unavailable");return;}
            if(rows.size()==1){
                const auto row=rows.first().toObject();auto wire=row["as_hex"].toString();
                if(wire.isEmpty())wire=row["pruned_as_hex"].toString()+row["prunable_as_hex"].toString();
                if(row["tx_hash"].toString()!=lastTxid||wire!=digest(record->signedTx.wire)||!row["in_pool"].isBool()){
                    busy=false;status("uncertain");return;
                }
                if(row["in_pool"].toBool()){busy=false;status("pool");return;}
                const auto height=row["block_height"].toInteger(-1);
                rpc(i,"get_block",{{"height",height}},[this,record,height](QJsonObject b){
                    busy=false;auto h=b["block_header"].toObject();
                    if(!ok(b)||height<1||h["height"].toInteger(-1)!=height||h["orphan_status"].toBool(true)||
                       !b["tx_hashes"].toArray().contains(lastTxid)){status("unavailable");return;}
                    if(!archive(*record)){status("storage");return;}
                    pending=false;status("confirmed");
                });
            }else if(rows.isEmpty()&&r["missed_tx"].toArray()==QJsonArray{lastTxid}){
                outputs(i,[this,i,record](QList<Output> current){
                    if(std::none_of(current.cbegin(),current.cend(),[&](const Output &o){return matches(o,record->review);})){
                        busy=false;status("changed");return;
                    }
                    gate(i,[this,i,record]{post(i,"send_raw_transaction",{{"tx_as_hex",digest(record->signedTx.wire)},{"do_not_relay",false}},
                        [this](QJsonObject result){busy=false;status(ok(result)?"submitted":"uncertain");});});
                });
            }else{busy=false;status("uncertain");}
        });
    });
}
