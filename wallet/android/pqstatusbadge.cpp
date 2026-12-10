#include "pqstatusbadge.h"
#include "nativewallet.h"
#include "pqsetup.h"
#include "pqpolicy.h"
#include "pqmigrationscan.h"
#include "cathnetwork.h"
#include "vendor/amount_format.h"
#include <QDateTime>
#include <limits>
namespace {
bool hash(const QString &s){
    return s.size()==64 && QByteArray::fromHex(s.toLatin1()).toHex()==s.toLatin1() && s!=QString(64,u'0');
}
bool good(const QJsonObject &o){return o["status"].toString()=="OK"&&!o["untrusted"].toBool();}
QString display(quint64 value){
    return QString::number(value/100000000)+u'.'+QString::number(value%100000000).rightJustified(8,u'0');
}
QString checkedTotal(quint64 nativeAtoms,quint64 protectedAtoms){
    if(protectedAtoms>std::numeric_limits<quint64>::max()-nativeAtoms)return {};
    return LkctAmount::formatCanonical(display(nativeAtoms+protectedAtoms),true);
}
}
PqStatusBadge::PqStatusBadge(NativeWallet &w,PqSetup &s,std::function<bool()> guard)
    :wallet(w),setup(s),operationBusy(std::move(guard)){
    connect(&wallet,&NativeWallet::changed,this,&PqStatusBadge::session);
    connect(&wallet,&NativeWallet::syncChanged,this,&PqStatusBadge::session);
    connect(&setup,&PqSetup::changed,this,&PqStatusBadge::session);
    connect(&wallet.bridge,&NodeBridge::routeChanged,this,&PqStatusBadge::session);
    timer.setInterval(5000);
    connect(&timer,&QTimer::timeout,this,[this]{
        // Fail grey after expiry, even if a scan or node request stalls.
        emit changed();
        if(awaitingNative)requestNativeRefresh();else refresh();
    });
    timer.start();session();
}
bool PqStatusBadge::eligible()const{
    return wallet.isOpen() && wallet.syncReady() && setup.unlocked() && hash(owner) &&
      walletAddress==wallet.m_address && owner==setup.owner() && count==wallet.m_networkBlocks &&
      count>0 && !endpoint.isEmpty() && endpoint==wallet.bridge.verifiedLocalEndpoint().toString();
}
bool PqStatusBadge::spendingActive()const{
    return wallet.busy()||!wallet.pending.isEmpty()||wallet.pqStakeExclusive()||
        (operationBusy&&operationBusy());
}
bool PqStatusBadge::confirmed()const{
    return balanceVerified()&&atoms>0;
}
bool PqStatusBadge::balanceVerified()const{
    const auto now=QDateTime::currentMSecsSinceEpoch();
    return eligible()&&verified&&!awaitingNative&&hash(tip)&&checkedAt>0&&now>=checkedAt&&now-checkedAt<=15000;
}
QString PqStatusBadge::amount()const{
    return balanceVerified()?display(atoms):QString();
}
bool PqStatusBadge::historyIdentity()const{
    return wallet.isOpen()&&setup.unlocked()&&!walletAddress.isEmpty()&&hash(owner)&&
        !endpoint.isEmpty()&&walletAddress==wallet.m_address&&owner==setup.owner()&&
        endpoint==wallet.bridge.verifiedLocalEndpoint().toString();
}
QString PqStatusBadge::lastKnownAmount()const{
    return remembered&&historyIdentity()?display(lastAtoms):QString();
}
// Presentation only: all three historical values were captured together after
// a successful strict native balance and canonical tip check. No transaction
// controller consumes these properties.
QString PqStatusBadge::lastCombinedAmount()const{return historyIdentity()?lastCombined:QString();}
QString PqStatusBadge::lastConfirmedNativeAmount()const{return historyIdentity()?lastConfirmedNative:QString();}
QString PqStatusBadge::lastPairedPqAmount()const{return historyIdentity()?lastPairedPq:QString();}
QString PqStatusBadge::combinedAmount()const{
    // Both amounts must belong to the same pinned tip. The native wallet has
    // no hash in get_height, so a fresh native scan is bracketed by tip reads.
    return balanceVerified()&&paired&&!awaitingNative&&nativeAmount==wallet.m_balance?combined:QString();
}
QString PqStatusBadge::confirmedNativeAmount()const{
    // Expose the native component of this exact confirmed pair, never the
    // ordinary display balance that already deducts pending spends.
    return combinedAmount().isEmpty()?QString():confirmedNative;
}
void PqStatusBadge::invalidate(bool clearHistory){
    verified=false;atoms=0;tip.clear();checkedAt=0;
    paired=awaitingNative=nativeRefreshStarted=pairChecking=false;
    nativeAmount.clear();confirmedNative.clear();combined.clear();
    if(clearHistory){
        remembered=false;lastAtoms=0;
        lastCombined.clear();lastConfirmedNative.clear();lastPairedPq.clear();
    }
    emit changed();
}
void PqStatusBadge::session(){
    const auto a=wallet.isOpen()&&setup.unlocked()?wallet.m_address:QString();
    const auto o=a.isEmpty()?QString():setup.owner();
    const auto e=wallet.bridge.verifiedLocalEndpoint().toString();
    const auto h=wallet.syncReady()?wallet.m_networkBlocks:-1;
    const bool identity=a==walletAddress&&o==owner&&e==endpoint;
    if(identity&&awaitingNative&&wallet.m_networkBlocks==count){
        // Our own read-only refresh temporarily clears syncReady. Preserve the
        // pinned PQ candidate, but expose neither a current total nor a green
        // shield until native synchronization and the final tip check finish.
        emit changed();
        if(h==count)QTimer::singleShot(0,this,&PqStatusBadge::requestNativeRefresh);
        return;
    }
    if(identity&&h==count){emit changed();return;}
    ++generation;running=false;walletAddress=a;owner=o;endpoint=e;count=h;invalidate(!identity);
    if(eligible())QTimer::singleShot(0,this,&PqStatusBadge::refresh);
}
void PqStatusBadge::finish(quint64 id,bool good,QString verifiedTip,quint64 total){
    if(id!=generation)return;
    running=false;
    if(!good||!eligible()){invalidate();return;}
    const bool samePair=verified&&tip==verifiedTip&&atoms==total&&paired&&nativeAmount==wallet.m_balance;
    verified=true;tip=std::move(verifiedTip);atoms=lastAtoms=total;remembered=true;
    checkedAt=QDateTime::currentMSecsSinceEpoch();
    if(!samePair){
        paired=false;combined.clear();nativeAmount.clear();confirmedNative.clear();
        awaitingNative=true;nativeRefreshStarted=pairChecking=false;
    }
    emit changed();
    if(awaitingNative)requestNativeRefresh();
}
void PqStatusBadge::requestNativeRefresh(){
    // Migration/payment controllers have their own operation flags; native
    // wallet busy alone does not cover their review, sign and journal phases.
    if(!awaitingNative||!eligible()||spendingActive())return;
    if(nativeRefreshStarted){confirmPair();return;}
    nativeRefreshStarted=true;
    // This uses the ordinary read-only native synchronization path. In
    // particular it checks same-height reorganizations instead of trusting a
    // balance cached solely under a matching numerical height.
    wallet.refresh();
}
void PqStatusBadge::confirmPair(){
    if(!awaitingNative||!nativeRefreshStarted||pairChecking||!eligible()||spendingActive())return;
    pairChecking=true;
    const auto id=generation;
    const auto expectedTip=tip;
    // Strict native accounting excludes unconfirmed incoming/change and keeps
    // confirmed inputs whose spend is only pending. It therefore agrees with
    // the confirmed PQ UTXO scan, including a pending PQ-to-native transfer.
    // Adding the ordinary (strict=false) display balance could count that
    // transfer once as a PQ input and again as a pending native receipt.
    wallet.call("get_balance",{{"account_index",0},{"strict",true}},
      [this,id,expectedTip](QJsonObject balance){
        if(id!=generation)return;
        if(!eligible()||!awaitingNative){finish(id,false);return;}
        if(spendingActive()){pairChecking=false;return;}
        const auto nativeAtoms=balance["balance"].toInteger(-1);
        if(nativeAtoms<0){finish(id,false);return;}
        rpc(id,"get_cath_pq_policy",{},[this,id,expectedTip,nativeAtoms](QJsonObject p){
            if(!cath_pq_policy::active(p)||p["next_block_height"].toInteger(-1)!=count){finish(id,false);return;}
            rpc(id,"get_last_block_header",{},[this,id,expectedTip,nativeAtoms](QJsonObject r){
                if(spendingActive()){pairChecking=false;return;}
                const auto h=r["block_header"].toObject();
                if(!good(r)||h["height"].toInteger(-1)!=count-1||h["hash"].toString()!=expectedTip||
                   !h["orphan_status"].isBool()||h["orphan_status"].toBool()){
                    finish(id,false);return;
                }
                nativeAmount=wallet.m_balance;
                confirmedNative=LkctAmount::formatCanonical(display(quint64(nativeAtoms)),true);
                combined=checkedTotal(quint64(nativeAtoms),atoms);
                if(!combined.isEmpty()){
                    lastCombined=combined;
                    lastConfirmedNative=confirmedNative;
                    lastPairedPq=display(atoms);
                }
                paired=true;awaitingNative=nativeRefreshStarted=pairChecking=false;
                checkedAt=QDateTime::currentMSecsSinceEpoch();
                emit changed();
            });
        });
      },[this,id]{finish(id,false);});
}
void PqStatusBadge::post(quint64 id,const QString &route,const QJsonObject &p,Answer next){
    if(id!=generation||!eligible()){if(id==generation)finish(id,false);return;}
    wallet.bridge.pqLocalPost(route,p,[this,id,next=std::move(next)](QJsonObject r){
        if(id!=generation)return;
        if(!eligible()){finish(id,false);return;}
        next(std::move(r));
    });
}
void PqStatusBadge::rpc(quint64 id,const QString &method,const QJsonObject &p,Answer next){
    post(id,"json_rpc",{{"jsonrpc","2.0"},{"id","pq-badge"},{"method",method},{"params",p}},
         [next=std::move(next)](QJsonObject r){next(r.contains("error")?QJsonObject{}:r["result"].toObject());});
}
void PqStatusBadge::refresh(){
    if(running||awaitingNative)return;
    if(!eligible()){invalidate();return;}
    running=true;const auto id=++generation;
    rpc(id,"get_cath_pq_policy",{},[this,id](QJsonObject p){
        if(!cath_pq_policy::active(p)||p["next_block_height"].toInteger(-1)!=count){finish(id,false);return;}
        rpc(id,"get_last_block_header",{},[this,id](QJsonObject r){
            const auto h=r["block_header"].toObject();const auto top=h["hash"].toString();
            if(!good(r)||h["height"].toInteger(-1)!=count-1||!h["orphan_status"].isBool()||h["orphan_status"].toBool()||!hash(top)){
                finish(id,false);return;
            }
            if(verified&&tip==top){finish(id,true,top,atoms);return;}
            invalidate();
            auto send=[this,id](const QString &route,const QJsonObject &v,cath_pq_scan::Answer a){post(id,route,v,std::move(a));};
            cath_pq_scan::runDetailed(owner,QString::fromLatin1(cath_mainnet::genesis),send,
              [this,id,top](bool valid,quint64 total,quint64,QString scanned,QList<cath_pq_scan::Output>){
                if(id!=generation)return;
                if(!valid||scanned!=top){finish(id,false);return;}
                rpc(id,"get_cath_pq_policy",{},[this,id,top,total](QJsonObject p2){
                    if(!cath_pq_policy::active(p2)||p2["next_block_height"].toInteger(-1)!=count){finish(id,false);return;}
                    rpc(id,"get_last_block_header",{},[this,id,top,total](QJsonObject r2){
                        auto h=r2["block_header"].toObject();
                        finish(id,good(r2)&&h["height"].toInteger(-1)==count-1&&h["hash"].toString()==top&&
                          h["orphan_status"].isBool()&&!h["orphan_status"].toBool(),top,total);
                    });
                });
              },cath_mainnet::pq_lab?0:cath_mainnet::pq_migration_height);
        });
    });
}
