#include "pqstakewire.h"
#include "pqbackup.h"
#include "pqenvelope.h"
#include "cathnetwork.h"
#include <QCryptographicHash>
#include <QRegularExpression>
#include <QtEndian>
#include <openssl/core_names.h>
#include <openssl/evp.h>
#include <limits>
#include <memory>

#ifndef CATH_WALLET_PQ_STAKE_SUPPORT
#error "The stake wallet adapter requires a checked PQ profile"
#endif
namespace cath_pq_stake_wallet {
namespace {
constexpr quint64 scale=100000000,maximum=std::numeric_limits<quint64>::max();
constexpr qsizetype pkSize=1952,sigSize=3309,witnessSize=pkSize+sigSize;
const QByteArray genesis=QByteArray::fromHex(cath_mainnet::genesis),zero(32,0);
const QByteArray uuid=QByteArray::fromHex(cath_mainnet::pq_stake_uuid);
const auto *bytes(QByteArrayView v){return reinterpret_cast<const unsigned char*>(v.data());}
bool digest(QByteArrayView v){return v.size()==32&&v!=QByteArrayView(zero);}
template<typename UInt> QByteArray le(UInt v){v=qToLittleEndian(v);return QByteArray(reinterpret_cast<const char*>(&v),sizeof(v));}
QByteArray varint(quint64 v){QByteArray out;while(v>=128){out+=char((v&127)|128);v>>=7;}out+=char(v);return out;}
QByteArray statement(const Review &r){
    QByteArray m=QByteArray(cath_mainnet::pq_stake_domain)+(r.binding?"bind":"claim");
    m+=char(0);m+=r.genesis;m+=char(0);m+=uuid;m+=r.stake;m+=le(quint64(r.stakeIndex));
    m+=r.classicalOwner+le(r.principal)+le(r.reward)+le(r.opened)+le(r.unlock)+le(r.days);
    m+=r.owner+le(r.output)+le(r.fee);
    if(r.binding)m+=r.feeTx+le(r.feeIndex)+r.owner+le(r.feeInput);
    return m;
}
QByteArray headBeforeClassical(const Review &r){
    return QByteArray(1,r.binding?char(7):char(8))+char(0)+varint(r.fee)+
      (r.binding?QByteArray::fromHex("0203"):QByteArray::fromHex("0100"))+r.stake+varint(r.stakeIndex);
}
QByteArray restOfHead(const Review &r){
    return (r.binding?QByteArray(1,char(0))+r.feeTx+varint(r.feeIndex):QByteArray())+varint(witnessSize);
}
QByteArray tail(const Review &r){return QByteArray(1,char(1))+varint(r.output)+char(1)+r.owner+QByteArray(2,char(0));}
QByteArray txid(QByteArrayView wire){
    auto h=[](QByteArrayView v){return QCryptographicHash::hash(v,QCryptographicHash::Keccak_256);};
    return h(h(wire.chopped(1))+h(wire.last(1))+zero);
}
bool pqVerify(const Review &r,QByteArrayView proof){
    if(proof.size()!=witnessSize||QCryptographicHash::hash(proof.first(pkSize),QCryptographicHash::Sha3_256)!=r.owner)return false;
    cath_pq_backup::Key k(EVP_PKEY_new_raw_public_key_ex(nullptr,"ML-DSA-65",nullptr,bytes(proof.first(pkSize)),pkSize),EVP_PKEY_free);
    std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)> md(EVP_MD_CTX_new(),EVP_MD_CTX_free);
    auto msg=statement(r);
    return k&&md&&EVP_DigestVerifyInit_ex(md.get(),nullptr,nullptr,nullptr,nullptr,k.get(),nullptr)==1&&
      EVP_DigestVerify(md.get(),bytes(proof.last(sigSize)),sigSize,bytes(msg),msg.size())==1;
}
}
QString hex(QByteArrayView b){return QString::fromLatin1(b.toByteArray().toHex());}
QByteArray strictHex(const QString &s,qsizetype n){if(n<1||s.size()!=n*2)return {};auto b=QByteArray::fromHex(s.toLatin1());return b.size()==n&&hex(b)==s?b:QByteArray();}
std::optional<quint64> decimal(const QJsonValue &v){
    bool ok=false;const auto s=v.toString();const auto n=s.toULongLong(&ok);
    return ok&&QString::number(n)==s?std::optional<quint64>(n):std::nullopt;
}
std::optional<quint64> coins(const QString &s){
    static const QRegularExpression f("^(0|[1-9][0-9]{0,11})(?:[.,]([0-9]{1,8}))?$");
    const auto m=f.match(s.trimmed());if(!m.hasMatch())return {};
    const auto a=m.captured(1).toULongLong(),b=m.captured(2).leftJustified(8,u'0').toULongLong();
    if(a>(maximum-b)/scale)return {};return a*scale+b;
}
QString display(quint64 v){return QString::number(v/scale)+u'.'+QString::number(v%scale).rightJustified(8,u'0');}
bool valid(const Review &r){
    if(r.genesis!=genesis||!digest(r.stake)||!digest(r.classicalOwner)||!digest(r.owner)||!r.fee||!r.output||!r.principal||!r.reward||!r.opened)return false;
    quint64 rate=0;switch(r.days){case 10:rate=33;break;case 30:rate=100;break;case 90:rate=300;break;case 180:rate=500;break;case 365:rate=1000;break;default:return false;}
    if(r.principal/10000*rate+r.principal%10000*rate/10000!=r.reward||
       r.principal>maximum-r.reward||r.opened>maximum-quint64(r.days)*86400||
       r.unlock!=r.opened+quint64(r.days)*86400)return false;
    if(r.binding)return digest(r.feeTx)&&r.feeTx!=r.stake&&r.feeInput>r.fee&&r.output==r.feeInput-r.fee;
    const auto gross=r.principal+(r.mature?r.reward:0);
    return r.feeTx.isEmpty()&&!r.feeIndex&&!r.feeInput&&gross>r.fee&&r.output==gross-r.fee;
}
quint64 weight(const Review &r){return valid(r)?headBeforeClassical(r).size()+(r.binding?64:0)+restOfHead(r).size()+witnessSize+tail(r).size():0;}
bool verify(const Review &r,const Signed &tx,bool finalSignature){
    if(!valid(r)||tx.txid.size()!=32||quint64(tx.wire.size())!=weight(r))return false;
    const auto first=headBeforeClassical(r),rest=restOfHead(r);QByteArrayView wire(tx.wire);
    if(!wire.startsWith(first)||!wire.endsWith(tail(r))||txid(wire)!=tx.txid)return false;
    qsizetype pos=first.size();
    if(r.binding){const auto auth=wire.sliced(pos,64);if((auth==QByteArray(64,0))==finalSignature)return false;pos+=64;}
    if(wire.sliced(pos,rest.size())!=rest)return false;pos+=rest.size();
    return pqVerify(r,wire.sliced(pos,witnessSize));
}
bool exactCountersign(const Review &r,const Signed &draft,const Signed &result){
    if(!r.binding||!verify(r,draft,false)||!verify(r,result,true))return false;
    const auto pos=headBeforeClassical(r).size();
    return draft.wire.left(pos)==result.wire.left(pos)&&draft.wire.mid(pos+64)==result.wire.mid(pos+64);
}
std::optional<Signed> signDraft(QByteArrayView env,const QString &code,const Review &r){
    if(!valid(r))return {};
    Signed out;
    const bool good=cath_pq_envelope::authenticated(env,code,[&](QByteArrayView der,QByteArrayView owner,QByteArrayView digest,QByteArrayView password){
        if(owner!=r.owner)return false;
        auto key=cath_pq_backup::restore(der,{r.owner,digest.toByteArray()},password);if(!key)return false;
        QByteArray witness(witnessSize,Qt::Uninitialized);auto *dst=reinterpret_cast<unsigned char*>(witness.data());size_t pk=0,sig=sigSize;
        std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(),EVP_MD_CTX_free);
        const auto msg=statement(r);
        if(!ctx||EVP_PKEY_get_octet_string_param(key.get(),OSSL_PKEY_PARAM_PUB_KEY,dst,pkSize,&pk)!=1||pk!=pkSize||
           EVP_DigestSignInit_ex(ctx.get(),nullptr,nullptr,nullptr,nullptr,key.get(),nullptr)!=1||
           EVP_DigestSign(ctx.get(),dst+pk,&sig,bytes(msg),msg.size())!=1||sig!=sigSize)return false;
        out.wire=headBeforeClassical(r)+(r.binding?QByteArray(64,0):QByteArray())+restOfHead(r)+witness+tail(r);
        out.txid=txid(out.wire);return verify(r,out,!r.binding);
    });
    if(!good)return {};return out;
}
QJsonObject encode(const Review &r){
    return {{"genesis",hex(r.genesis)},{"stake",hex(r.stake)},{"classical",hex(r.classicalOwner)},{"owner",hex(r.owner)},
        {"fee_tx",hex(r.feeTx)},{"stake_index",qint64(r.stakeIndex)},{"fee_index",qint64(r.feeIndex)},{"days",qint64(r.days)},
        {"principal",QString::number(r.principal)},{"reward",QString::number(r.reward)},{"opened",QString::number(r.opened)},
        {"unlock",QString::number(r.unlock)},{"fee_input",QString::number(r.feeInput)},{"fee",QString::number(r.fee)},
        {"output",QString::number(r.output)},{"binding",r.binding},{"mature",r.mature}};
}
std::optional<Review> decode(const QJsonObject &o){
    Review r;r.genesis=strictHex(o["genesis"].toString(),32);r.stake=strictHex(o["stake"].toString(),32);
    r.classicalOwner=strictHex(o["classical"].toString(),32);r.owner=strictHex(o["owner"].toString(),32);
    r.feeTx=strictHex(o["fee_tx"].toString(),32);
    if(!o["binding"].isBool()||!o["mature"].isBool()||!o["fee_tx"].isString())return {};
    r.binding=o["binding"].toBool();r.mature=o["mature"].toBool();
    if(!r.binding&&!o["fee_tx"].toString().isEmpty())return {};
    for(auto x:{qMakePair("stake_index",&r.stakeIndex),qMakePair("fee_index",&r.feeIndex),qMakePair("days",&r.days)}){
        auto n=o[x.first].toInteger(-1);if(n<0||quint64(n)>std::numeric_limits<quint32>::max())return {};*x.second=quint32(n);}
    for(auto x:{qMakePair("principal",&r.principal),qMakePair("reward",&r.reward),qMakePair("opened",&r.opened),
                qMakePair("unlock",&r.unlock),qMakePair("fee_input",&r.feeInput),qMakePair("fee",&r.fee),qMakePair("output",&r.output)}){
        auto n=decimal(o[x.first]);if(!n)return {};*x.second=*n;}
    return valid(r)?std::optional<Review>(r):std::nullopt;
}
}
