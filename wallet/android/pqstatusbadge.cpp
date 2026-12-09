#include "pqstatusbadge.h"
#include "nativewallet.h"
#include "pqsetup.h"
#include "pqpolicy.h"
#include "pqmigrationscan.h"
#include "cathnetwork.h"
#include <QDateTime>
namespace {
bool hash(const QString &s){
    return s.size()==64 && QByteArray::fromHex(s.toLatin1()).toHex()==s.toLatin1() && s!=QString(64,u'0');
}
bool good(const QJsonObject &o){return o["status"].toString()=="OK"&&!o["untrusted"].toBool();}
}
PqStatusBadge::PqStatusBadge(NativeWallet &w,PqSetup &s):wallet(w),setup(s){
    connect(&wallet,&NativeWallet::changed,this,&PqStatusBadge::session);
    connect(&wallet,&NativeWallet::syncChanged,this,&PqStatusBadge::session);
    connect(&setup,&PqSetup::changed,this,&PqStatusBadge::session);
    connect(&wallet.bridge,&NodeBridge::routeChanged,this,&PqStatusBadge::session);
    timer.setInterval(5000);
    connect(&timer,&QTimer::timeout,this,[this]{
        // Fail grey after expiry, even if a scan or node request stalls.
        emit changed();refresh();
    });
    timer.start();session();
}
bool PqStatusBadge::eligible()const{
    return wallet.isOpen() && wallet.syncReady() && setup.unlocked() && hash(owner) &&
      walletAddress==wallet.m_address && owner==setup.owner() && count==wallet.m_networkBlocks &&
      count>0 && !endpoint.isEmpty() && endpoint==wallet.bridge.verifiedLocalEndpoint().toString();
}
bool PqStatusBadge::confirmed()const{
    const auto now=QDateTime::currentMSecsSinceEpoch();
    return eligible()&&verified&&atoms>0&&hash(tip)&&checkedAt>0&&now>=checkedAt&&now-checkedAt<=15000;
}
QString PqStatusBadge::amount()const{
    if(!confirmed())return {};
    return QString::number(atoms/100000000)+u'.'+QString::number(atoms%100000000).rightJustified(8,u'0');
}
void PqStatusBadge::invalidate(){verified=false;atoms=0;tip.clear();checkedAt=0;emit changed();}
void PqStatusBadge::session(){
    const auto a=wallet.isOpen()&&setup.unlocked()?wallet.m_address:QString();
    const auto o=a.isEmpty()?QString():setup.owner();
    const auto e=wallet.bridge.verifiedLocalEndpoint().toString();
    const auto h=wallet.syncReady()?wallet.m_networkBlocks:-1;
    if(a==walletAddress&&o==owner&&e==endpoint&&h==count){emit changed();return;}
    ++generation;running=false;walletAddress=a;owner=o;endpoint=e;count=h;invalidate();
    if(eligible())QTimer::singleShot(0,this,&PqStatusBadge::refresh);
}
void PqStatusBadge::finish(quint64 id,bool good,QString verifiedTip,quint64 total){
    if(id!=generation)return;
    running=false;
    if(!good||!eligible()){invalidate();return;}
    verified=true;tip=std::move(verifiedTip);atoms=total;checkedAt=QDateTime::currentMSecsSinceEpoch();emit changed();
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
    if(running)return;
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
