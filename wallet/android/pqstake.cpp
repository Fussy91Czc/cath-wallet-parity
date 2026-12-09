#include "pqstake.h"
#include "nativewallet.h"
#include "pqsetup.h"
#include "preferences.h"
#include "pqmigration.h"
#include "pqpayment.h"
#include "pqpolicy.h"
#include "cathnetwork.h"
#ifdef Q_OS_ANDROID
#include "pqbackupandroidio.h"
#endif
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QTimer>
#include <algorithm>
#include <limits>
namespace st=cath_pq_stake_wallet;
namespace {
const QString genesis=QString::fromLatin1(cath_mainnet::genesis);
bool good(const QJsonObject &o){return o["status"].toString()=="OK"&&!o["untrusted"].toBool();}
bool hash(const QString &s){return st::strictHex(s,32).size()==32;}
std::optional<quint64> natural(const QJsonValue &v){
    const auto n=v.toInteger(-1);return n<0?std::nullopt:std::optional<quint64>(quint64(n));
}
QByteArray readBackup(const QUrl &file){
#ifdef Q_OS_ANDROID
    if(file.scheme()=="content")return cath_pq_backup::readAndroidDocument(file,17*1024).value_or(QByteArray());
#endif
    if(!file.isLocalFile())return {};
    QFile f(file.toLocalFile());
    if(!f.open(QIODevice::ReadOnly)||f.size()<=0||f.size()>17*1024)return {};
    const auto bytes=f.read(17*1024+1);
    return f.error()==QFileDevice::NoError&&f.atEnd()&&bytes.size()<=17*1024?bytes:QByteArray{};
}
bool sameTerms(const st::Review &a,const st::Review &b){
    return a.genesis==b.genesis&&a.stake==b.stake&&a.stakeIndex==b.stakeIndex&&
       a.classicalOwner==b.classicalOwner&&a.owner==b.owner&&a.principal==b.principal&&
       a.reward==b.reward&&a.days==b.days&&a.opened==b.opened&&a.unlock==b.unlock&&
       a.binding==b.binding&&(a.binding||a.mature==b.mature);
}
}
PqStake::PqStake(NativeWallet &w,PqSetup &s,Preferences &p,PqMigration &m,PqPayment &pay)
    :wallet(w),setup(s),preferences(p),migration(m),payment(pay){
    connect(&wallet,&NativeWallet::changed,this,&PqStake::session);
    connect(&wallet,&NativeWallet::syncChanged,this,[this]{emit changed();});
    connect(&setup,&PqSetup::changed,this,&PqStake::session);
    connect(&preferences,&Preferences::amountVisibilityChanged,this,&PqStake::session);
    connect(&wallet.bridge,&NodeBridge::routeChanged,this,&PqStake::session);
    connect(&migration,&PqMigration::changed,this,[this]{emit changed();});
    connect(&payment,&PqPayment::changed,this,[this]{emit changed();});
    session();
}
bool PqStake::allowed()const{
    return cath_mainnet::pq_stake_height>0 && !address.isEmpty()&&hash(owner)&&visibility=="public"&&!endpoint.isEmpty()&&
      wallet.isOpen()&&setup.unlocked()&&wallet.m_address==address&&setup.owner()==owner&&
      preferences.readAmountVisibility(address)=="public"&&wallet.bridge.verifiedLocalEndpoint().toString()==endpoint;
}
bool PqStake::otherBusy()const{
    const auto m=migration.view(),p=payment.view();
    return m.value("busy").toBool()||m.value("state").toString()=="review"||
        p.value("busy").toBool()||p.value("reviewing").toBool()||p.value("pending").toBool()||
        !wallet.pending.isEmpty();
}
bool PqStake::fresh(quint64 i)const{return i==generation&&allowed();}
st::Journal PqStake::journal()const{return {wallet.dir.absolutePath(),address,owner};}
void PqStake::session(){
    const auto a=setup.unlocked()&&wallet.isOpen()?wallet.m_address:QString();
    const auto o=a.isEmpty()?QString():setup.owner(),v=a.isEmpty()?QString():preferences.readAmountVisibility(a);
    const auto e=wallet.bridge.verifiedLocalEndpoint().toString();
    if(a==address&&o==owner&&v==visibility&&e==endpoint){emit changed();return;}
    ++generation;busy=false;draft.reset();lastId.clear();minFee.clear();
    address=a;owner=o;visibility=v;endpoint=e;
    pending=!a.isEmpty()&&journal().exists();
    if(pending){auto r=journal().load();if(r)lastId=st::hex(r->tx.txid);state=r?"saved":"storage";}
    else state=allowed()?"ready":"blocked";
    update();
}
void PqStake::update(){
    wallet.m_pqStakeOperation=busy||draft.has_value()||pending;
    emit changed();
}
void PqStake::finish(QString s,bool discard){
    busy=false;if(discard)draft.reset();state=std::move(s);
    pending=!address.isEmpty()&&journal().exists();update();
}
QVariantMap PqStake::view()const{
    QVariantMap v{{"lab",cath_mainnet::pq_lab},{"scheduleAvailable",cath_mainnet::pq_stake_height>0},{"allowed",allowed()},{"canPrepare",allowed()&&!otherBusy()&&wallet.syncReady()&&!wallet.busy()&&!busy&&!pending&&!draft},
       {"busy",busy},{"pending",pending},{"reviewing",draft.has_value()},{"state",state},{"txid",lastId},{"minimumFee",minFee}};
    if(draft){const auto &r=*draft;
       v["binding"]=r.binding;v["mature"]=r.mature;v["principal"]=st::display(r.principal);v["reward"]=st::display(r.reward);
       v["fee"]=st::display(r.fee);v["output"]=st::display(r.output);v["feeInput"]=st::display(r.feeInput);
       v["deposit"]=st::hex(r.stake)+"/"+QString::number(r.stakeIndex);
       v["unlock"]=QDateTime::fromSecsSinceEpoch(qint64(r.unlock),Qt::UTC).toString(Qt::ISODate);
       v["owner"]=st::hex(r.owner);v["days"]=r.days;
    }
    return v;
}
void PqStake::post(quint64 i,const QString &route,const QJsonObject &params,Answer next){
    if(!fresh(i))return;
    wallet.bridge.pqLocalPost(route,params,[this,i,next=std::move(next)](QJsonObject r){if(fresh(i))next(std::move(r));});
}
void PqStake::rpc(quint64 i,const QString &method,const QJsonObject &params,Answer next){
    post(i,"json_rpc",{{"jsonrpc","2.0"},{"id","pq-stake-lab"},{"method",method},{"params",params}},
      [next=std::move(next)](QJsonObject r){next(r.contains("error")?QJsonObject{}:r["result"].toObject());});
}
void PqStake::call(quint64 i,const QString &method,const QJsonObject &params,Answer next){
    if(!fresh(i))return;
    wallet.call(method,params,[this,i,next](QJsonObject r){if(fresh(i))next(std::move(r));},[this,i,next]{if(fresh(i))next({});});
}
void PqStake::gate(quint64 i,std::function<void(qint64)> next){
    rpc(i,"get_cath_pq_policy",{},[this,next=std::move(next)](QJsonObject p){
        auto h=p["next_block_height"].toInteger(-1);
        if(!cath_pq_policy::stakeActive(p)){finish("inactive",true);return;}
        next(h);
    });
}
void PqStake::readStake(quint64 i,const QString &deposit,quint32 index,std::function<void(Review,QString,qint64,QString)> next){
    rpc(i,"get_lkct_stake",{{"txid",deposit},{"output_index",qint64(index)}},
      [this,deposit,index,next=std::move(next)](QJsonObject p){
        const auto h=p["height"].toInteger(-1);
        const auto tip=p["tip_hash"].toString(),classical=p["classical_owner"].toString();
        const auto protectedOwner=p["pq_owner"].toString();
        const auto amount=st::decimal(p["principal_atomic"]),reward=st::decimal(p["agreed_reward_atomic"]);
        const auto opened=natural(p["opened_at"]),unlock=natural(p["unlock_at"]),clock=natural(p["chain_time"]);
        const auto days=p["term_days"].toInteger(-1),opening=p["opened_height"].toInteger(-1);
        if(!good(p)||!p["found"].isBool()||!p["found"].toBool()||!p["settled"].isBool()||
           !p["reward_claimable"].isBool()||!p["pq_owner"].isString()||!hash(classical)||!hash(tip)||
           !amount||!reward||!opened||!unlock||!clock||*clock<*opened||days<1||days>365||opening<cath_mainnet::staking_height||cath_mainnet::pq_stake_height==0||h<cath_mainnet::pq_stake_height||opening>=h||
           *unlock>quint64(std::numeric_limits<qint64>::max())||
           p["reward_claimable"].toBool()!=(!p["settled"].toBool()&&*clock>=*unlock)){
            finish("unavailable",true);return;
        }
        if(p["settled"].toBool()){finish("settled",true);return;}
        if(!protectedOwner.isEmpty()&&protectedOwner!=owner){finish("owner",true);return;}
        Review r;
        r.genesis=st::strictHex(genesis,32);r.stake=st::strictHex(deposit,32);r.stakeIndex=index;
        r.classicalOwner=st::strictHex(classical,32);r.owner=st::strictHex(owner,32);
        r.principal=*amount;r.reward=*reward;r.opened=*opened;r.unlock=*unlock;r.days=quint32(days);
        r.binding=protectedOwner.isEmpty();r.mature=p["reward_claimable"].toBool();
        next(r,tip,h,protectedOwner);
    });
}
void PqStake::checkFee(quint64 i,const Review &r,const QString &tip,Done next){
    if(!st::valid(r)){finish("invalid",true);return;}
    rpc(i,"get_fee_estimate",{{"grace_blocks",0}},[this,i,r,tip,next=std::move(next)](QJsonObject f){
        const auto p=natural(f["fee"]),m=f.contains("quantization_mask")?natural(f["quantization_mask"]):std::optional<quint64>(1);
        const auto w=st::weight(r),max=std::numeric_limits<quint64>::max();
        if(!good(f)||!p||*p<30||!m||!*m||!w||w>(max-(*m-1))/ *p){finish("unavailable",true);return;}
        const auto minimum=(w* *p+*m-1)/ *m* *m;
        if(r.fee<minimum){minFee=st::display(minimum);finish("fee",true);return;}
        rpc(i,"get_last_block_header",{},[this,tip,next=std::move(next)](QJsonObject d){
            const auto h=d["block_header"].toObject();
            if(!good(d)||h["hash"].toString()!=tip||h["orphan_status"].toBool(true)){finish("changed",true);return;}
            next();
        });
    });
}
void PqStake::checkLive(quint64 i,const Review &r,Done next){
    gate(i,[this,i,r,next=std::move(next)](qint64 height){
        readStake(i,st::hex(r.stake),r.stakeIndex,[this,i,r,height,next=std::move(next)](Review current,QString tip,qint64 h,QString){
            if(h!=height||!sameTerms(r,current)){finish("changed",true);return;}
            if(!r.binding){checkFee(i,r,tip,next);return;}
            rpc(i,"get_cath_pq_stake_fee_source",{{"txid",st::hex(r.feeTx)},{"output_index",qint64(r.feeIndex)}},
                [this,i,r,tip,h,next](QJsonObject v){
                    if(!good(v)||!v["found"].toBool()||v["genesis"].toString()!=genesis||
                       v["height"].toInteger(-1)!=h||v["tip_hash"].toString()!=tip||v["owner"].toString()!=owner||
                       natural(v["amount"])!=std::optional<quint64>(r.feeInput)||
                       v["created_height"].toInteger(-1)<0||v["created_height"].toInteger(-1)>=h||
                       v["unlock_height"].toInteger(-1)<0||v["unlock_height"].toInteger(-1)>h){
                        finish("changed",true);return;
                    }
                    checkFee(i,r,tip,next);
                });
        });
    });
}
void PqStake::preview(const QString &deposit,int index,const QString &feeText){
    if(!view()["canPrepare"].toBool())return;
    const auto fee=st::coins(feeText);
    if(!hash(deposit)||index<0||!fee||!*fee){finish("invalid",true);return;}
    busy=true;minFee.clear();lastId.clear();state="checking";const auto i=++generation;update();
    gate(i,[this,i,deposit,index,fee](qint64 height){
        call(i,"cath_stakes",{},[this,i,deposit,index,fee,height](QJsonObject result){
            QJsonObject owned;int matches=0;
            for(const auto &v:result["positions"].toArray()){
                const auto p=v.toObject();
                if(p["deposit_txid"].toString()==deposit&&p["output_index"].toInteger(-1)==index){owned=p;++matches;}
            }
            if(!result["active"].toBool()||matches!=1||!owned["withdrawal_txid"].toString().isEmpty()){
                finish("owner",true);return;
            }
            readStake(i,deposit,quint32(index),[this,i,owned,fee,height](Review r,QString tip,qint64 h,QString){
                if(h!=height||natural(owned["principal"])!=std::optional<quint64>(r.principal)||
                   owned["term_days"].toInteger(-1)!=r.days){finish("changed",true);return;}
                r.fee=*fee;
                auto offer=[this,i,tip](Review candidate){
                    checkFee(i,candidate,tip,[this,candidate]{draft=candidate;finish("review");});
                };
                if(!r.binding){
                    if(r.principal>std::numeric_limits<quint64>::max()-r.reward){finish("invalid",true);return;}
                    const auto gross=r.principal+(r.mature?r.reward:0);
                    if(r.fee>=gross){finish("funds",true);return;}
                    r.output=gross-r.fee;offer(r);return;
                }
                auto send=[this,i](const QString &route,const QJsonObject &p,cath_pq_scan::Answer a){post(i,route,p,std::move(a));};
                cath_pq_scan::runDetailed(owner,genesis,send,[this,i,r,tip,h,offer](bool ok,quint64,quint64,QString scanned,QList<cath_pq_scan::Output> list)mutable{
                    if(!fresh(i))return;
                    if(!ok||scanned!=tip){finish("changed",true);return;}
                    std::sort(list.begin(),list.end(),[](auto a,auto b){return a.amount==b.amount?(a.txid==b.txid?a.index<b.index:a.txid<b.txid):a.amount<b.amount;});
                    const auto it=std::find_if(list.cbegin(),list.cend(),[&](const auto &o){return o.amount>r.fee&&o.txid!=st::hex(r.stake);});
                    if(it==list.cend()){finish("funds",true);return;}
                    r.feeTx=st::strictHex(it->txid,32);r.feeIndex=it->index;r.feeInput=it->amount;r.output=it->amount-r.fee;
                    rpc(i,"get_cath_pq_stake_fee_source",{{"txid",it->txid},{"output_index",qint64(it->index)}},
                        [this,r,tip,h,offer](QJsonObject f){
                            if(!good(f)||!f["found"].toBool()||f["owner"].toString()!=owner||f["genesis"].toString()!=genesis||
                               f["height"].toInteger(-1)!=h||f["tip_hash"].toString()!=tip||natural(f["amount"])!=std::optional<quint64>(r.feeInput)||
                               f["created_height"].toInteger(-1)<0||f["created_height"].toInteger(-1)>=h||
                               f["unlock_height"].toInteger(-1)<0||f["unlock_height"].toInteger(-1)>h){finish("changed",true);return;}
                            offer(r);
                        });
                });
            });
        });
    });
}
void PqStake::cancel(){
    if(pending)return;
    ++generation;busy=false;draft.reset();finish(allowed()?"ready":"blocked");
}
void PqStake::confirm(const QUrl &file,const QString &code){
    if(!allowed()||busy||pending||!draft||otherBusy()||!wallet.syncReady()||wallet.busy())return;
    const auto r=*draft;const auto signedDraft=st::signDraft(readBackup(file),code,r);
    if(!signedDraft){finish("backup");return;}
    busy=true;state="checking";const auto i=++generation;update();
    checkLive(i,r,[this,i,r,signedDraft]{
        if(!r.binding){persist(r,*signedDraft);return;}
        call(i,"cath_prepare_pq_stake_bind",{{"tx_blob",st::hex(signedDraft->wire)},{"deposit_txid",st::hex(r.stake)},
          {"output_index",qint64(r.stakeIndex)},{"owner",owner},{"max_fee",qint64(r.fee)}},
          [this,i,r,signedDraft](QJsonObject v){
            const auto wire=v["tx_blob"].toString();
            Signed signedTx{st::strictHex(v["tx_hash"].toString(),32),wire.size()<=16000?st::strictHex(wire,wire.size()/2):QByteArray{}};
            if(natural(v["fee"])!=std::optional<quint64>(r.fee)||!st::exactCountersign(r,*signedDraft,signedTx)){finish("signer",true);return;}
            checkLive(i,r,[this,r,signedTx]{persist(r,signedTx);});
          });
    });
}
void PqStake::persist(const Review &r,const Signed &tx){
    if(!allowed()||!journal().persist({r,tx})){finish("storage",true);return;}
    lastId=st::hex(tx.txid);draft.reset();finish("saved");
    QTimer::singleShot(0,this,&PqStake::reconcile);
}
void PqStake::reconcile(){
    if(!allowed()||!pending||busy||otherBusy())return;
    auto record=journal().load();if(!record){finish("storage");return;}
    busy=true;lastId=st::hex(record->tx.txid);state="checking";const auto i=++generation;update();
    gate(i,[this,i,record](qint64){
        post(i,"get_transactions",{{"txs_hashes",QJsonArray{lastId}},{"prune",false}},
          [this,i,record](QJsonObject d){
            if(!good(d)){finish("unavailable");return;}
            const auto rows=d["txs"].toArray();
            if(rows.size()==1){
                const auto row=rows.first().toObject();auto wire=row["as_hex"].toString();
                if(wire.isEmpty())wire=row["pruned_as_hex"].toString()+row["prunable_as_hex"].toString();
                if(row["tx_hash"].toString()!=lastId||wire!=st::hex(record->tx.wire)||!row["in_pool"].isBool()){
                    finish("uncertain");return;
                }
                if(row["in_pool"].toBool()){finish("pool");return;}
                const auto height=row["block_height"].toInteger(-1);
                rpc(i,"get_block",{{"height",height}},[this,record,height](QJsonObject b){
                    const auto h=b["block_header"].toObject();
                    if(!good(b)||cath_mainnet::pq_stake_height==0||height<cath_mainnet::pq_stake_height||h["height"].toInteger(-1)!=height||h["orphan_status"].toBool(true)||
                       !hash(h["hash"].toString())||!b["tx_hashes"].toArray().contains(lastId)){
                        finish("unavailable");return;
                    }
                    if(!journal().archive(*record)){finish("storage");return;}
                    finish(record->review.binding?"protected":"withdrawn");
                    wallet.refresh();
                });
            }else if(rows.isEmpty()&&d["missed_tx"].toArray()==QJsonArray{lastId}){
                checkLive(i,record->review,[this,i,record]{
                    const auto saved=journal().load();
                    if(!saved||saved->tx.wire!=record->tx.wire||saved->tx.txid!=record->tx.txid){finish("storage");return;}
                    post(i,"send_raw_transaction",{{"tx_as_hex",st::hex(saved->tx.wire)},{"do_not_relay",false}},
                         [this](QJsonObject v){finish(good(v)?"submitted":"uncertain");});
                });
            }else finish("uncertain");
        });
    });
}
