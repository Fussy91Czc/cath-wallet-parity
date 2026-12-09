#include "pqmigrationscan.h"
#include "cathnetwork.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QHash>
#include <QSet>
#include <memory>
#include <limits>
#include <QtEndian>

namespace cath_pq_scan {
namespace {
bool hash(const QString &s) {
    return s.size()==64 && QString::fromLatin1(QByteArray::fromHex(s.toLatin1()).toHex())==s;
}
bool ok(const QJsonObject &d) {return d.value("status").toString()=="OK" && !d.value("untrusted").toBool();}

struct Scan final:std::enable_shared_from_this<Scan> {
    QString owner,genesis,tip,prev=QString(64,u'0'); qint64 height=0,end=-1; quint64 firstHeight=0;
    QHash<QString,Output> coins; Post post; Detailed done;
    QStringList ids;
    void fail() {if(done){auto f=std::move(done);f(false,0,0,{},{});}}
    void rpc(const QString &method,QJsonObject params,Answer reply) {
        post("json_rpc",{{"jsonrpc","2.0"},{"id","pq-scan"},{"method",method},{"params",params}},
            [reply=std::move(reply)](QJsonObject r){reply(r.contains("error")?QJsonObject{}:r.value("result").toObject());});
    }
    void getTip(bool last) {
        rpc("get_last_block_header",{},[s=shared_from_this(),last](QJsonObject r){
            auto h=r.value("block_header").toObject();auto n=h.value("height").toInteger(-1);auto id=h.value("hash").toString();
            if(!ok(r)||n<0||!hash(id)||h.value("orphan_status").toBool(true)){s->fail();return;}
            if(!last){s->tip=id;s->end=n;s->begin();return;}
            if(n!=s->end||id!=s->tip||s->prev!=id){s->fail();return;}
            quint64 total=0,available=0;
            for(const auto &c:s->coins){
                if(c.amount>std::numeric_limits<quint64>::max()-total){s->fail();return;}
                total+=c.amount;if(c.unlock<=quint64(n)+1)available+=c.amount;
            }
            QList<Output> spendable;
            for(const auto &coin:s->coins)if(coin.unlock<=quint64(n)+1)spendable.append(coin);
            s->done(true,total,available,id,spendable);
        });
    }
    void begin() {
        if(!firstHeight){block();return;}
        rpc("get_block_header_by_height",{{"height",0}},[s=shared_from_this()](QJsonObject r){
            const auto h=r["block_header"].toObject();
            if(!ok(r)||h["height"].toInteger(-1)!=0||h["hash"].toString()!=s->genesis||
               h["orphan_status"].toBool(true)){s->fail();return;}
            if(quint64(s->end)<s->firstHeight){
                // No PQ outputs exist under this locally compiled schedule.
                // Still recheck the pinned tip to detect a changed chain.
                s->prev=s->tip;s->getTip(true);return;
            }
            if(s->firstHeight>quint64(std::numeric_limits<qint64>::max())){s->fail();return;}
            s->height=qint64(s->firstHeight);
            s->rpc("get_block_header_by_height",{{"height",s->height-1}},[s](QJsonObject a){
                const auto header=a["block_header"].toObject();const auto id=header["hash"].toString();
                if(!ok(a)||header["height"].toInteger(-1)!=s->height-1||!hash(id)||
                   header["orphan_status"].toBool(true)){s->fail();return;}
                s->prev=id;s->block();
            });
        });
    }
    bool visit(const QString &id,const QJsonObject &tx,bool miner) {
        const auto v=tx.value("version").toInteger(-1), unlock=tx.value("unlock_time").toInteger(-1);
#ifdef CATH_WALLET_PQ_STAKE_SUPPORT
        constexpr int maxVersion=8;
#else
        constexpr int maxVersion=6;
#endif
        if(!hash(id)||v<1||v>maxVersion||unlock<0||!tx.value("vin").isArray()||!tx.value("vout").isArray())return false;
        if(!miner&&(v==4||v==6
#ifdef CATH_WALLET_PQ_STAKE_SUPPORT
            ||v==7
#endif
           )) {
            const auto inputs=tx["vin"].toArray();
            if(inputs.size()!=(v==7?2:1))return false;
            const auto in=inputs.last().toObject()["script"].toObject();auto previous=in["prev"].toString();
            const auto index=in["prevout"].toInteger(-1);if(!hash(previous)||index<0||quint64(index)>std::numeric_limits<quint32>::max())return false;
            coins.remove(previous+u'/'+QString::number(index));
        }
#ifdef CATH_WALLET_PQ_STAKE_SUPPORT
        if(v==7||v==8) {
            if(miner||cath_mainnet::pq_stake_height==0||height<cath_mainnet::pq_stake_height||unlock!=0||tx["vout"].toArray().size()!=1)return false;
            if(v==7 && !tx["vin"].toArray().first().toObject().contains("from_stake"))return false;
            if(v==8) {
                const auto inputs=tx["vin"].toArray();if(inputs.size()!=1)return false;
                const auto in=inputs.first().toObject()["script"].toObject();
                auto index=in["prevout"].toInteger(-1);
                if(!hash(in["prev"].toString())||index<0||quint64(index)>std::numeric_limits<quint32>::max())return false;
            }
            if(!tx["vout"].toArray().first().toObject()["target"].toObject().contains("scripthash"))return false;
        }
#endif
        const auto outputs=tx["vout"].toArray();
        for(qsizetype i=0;i<outputs.size();++i) {
            const auto out=outputs.at(i).toObject(),target=out["target"].toObject();
            QString commitment;quint64 amount=0;
            if(!miner&&v==5&&i==0) {
                const auto json=target["script"].toObject()["script"];
                QByteArray bytes;
                if(json.isString()) {const auto s=json.toString();bytes=QByteArray::fromHex(s.toLatin1());if(bytes.toHex()!=s.toLatin1())return false;}
                else if(json.isArray()){for(auto value:json.toArray()){auto n=value.toInteger(-1);if(n<0||n>255)return false;bytes+=char(n);}}
                if(bytes.size()!=72 || bytes.left(32).toHex()!=genesis.toLatin1() || out["amount"].toInteger(-1)!=0)return false;
                commitment=QString::fromLatin1(bytes.mid(32,32).toHex());amount=qFromLittleEndian<quint64>(bytes.constData()+64);
            } else if((miner&&v==2 || !miner&&(v==4||v==6
#ifdef CATH_WALLET_PQ_STAKE_SUPPORT
                ||v==7||v==8
#endif
                )) && target.contains("scripthash")){
                const auto x=target["scripthash"];commitment=x.isObject()?x.toObject()["hash"].toString():x.toString();
                auto n=out["amount"].toInteger(-1);if(n<1)return false;amount=quint64(n);
            } else continue;
            if(!hash(commitment)||!amount)return false;
            const auto ref=id+u'/'+QString::number(i);
            if(commitment==owner){if(coins.contains(ref))return false;coins.insert(ref,{id,prev,quint32(i),amount,quint64(unlock)});}
        }
        return true;
    }
    void transactions(qsizetype start) {
        if(start==ids.size()){++height;block();return;}
        const auto batch=ids.mid(start,10);
        post("get_transactions",{{"txs_hashes",QJsonArray::fromStringList(batch)},{"decode_as_json",true}},
            [s=shared_from_this(),batch,start](QJsonObject r){
                if(!ok(r)||r.value("txs").toArray().size()!=batch.size()){s->fail();return;}
                QHash<QString,QJsonObject> decoded;
                for(const auto &v:r["txs"].toArray()){
                    const auto entry=v.toObject();const auto txid=entry["tx_hash"].toString();
                    if(!batch.contains(txid)||decoded.contains(txid)||entry["in_pool"].toBool(true)||
                       entry["block_height"].toInteger(-1)!=s->height){s->fail();return;}
                    decoded.insert(txid,QJsonDocument::fromJson(entry["as_json"].toString().toUtf8()).object());
                }
                for(const auto &id:batch)if(!s->visit(id,decoded[id],false)){s->fail();return;}
                s->transactions(start+batch.size());
            });
    }
    void block() {
        if(height>end){getTip(true);return;}
        rpc("get_block",{{"height",height}},[s=shared_from_this()](QJsonObject r){
            const auto h=r["block_header"].toObject();const auto id=h["hash"].toString();
            if(!ok(r)||!hash(id)||h["height"].toInteger(-1)!=s->height||h["prev_hash"].toString()!=s->prev||
               h["orphan_status"].toBool(true)||(s->height==0&&id!=s->genesis)){s->fail();return;}
            s->prev=id;const auto b=QJsonDocument::fromJson(r["json"].toString().toUtf8()).object();
            if(!s->visit(r["miner_tx_hash"].toString(),b["miner_tx"].toObject(),true)||!b["tx_hashes"].isArray()){s->fail();return;}
            s->ids.clear();QSet<QString> seen;
            for(const auto &v:b["tx_hashes"].toArray()){
                const auto id=v.toString();if(!hash(id)||seen.contains(id)){s->fail();return;}s->ids.push_back(id);seen.insert(id);
            }
            s->transactions(0);
        });
    }
};
}
void runDetailed(const QString &owner,const QString &genesis,Post post,Detailed result,quint64 firstHeight) {
    auto s=std::make_shared<Scan>();s->owner=owner;s->genesis=genesis;s->post=std::move(post);s->done=std::move(result);s->firstHeight=firstHeight;
    if(!hash(owner)||!hash(genesis)){s->fail();return;}s->getTip(false);
}
void run(const QString &owner,const QString &genesis,Post post,Result result,quint64 firstHeight) {
    runDetailed(owner,genesis,std::move(post),[result=std::move(result)](bool ok,quint64 all,quint64 available,QString tip,QList<Output>){
        result(ok,all,available,tip);
    },firstHeight);
}
}
