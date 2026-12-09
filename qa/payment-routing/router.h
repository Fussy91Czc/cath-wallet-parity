#pragma once
// QA-only routing model; never linked into the wallet.

#include <QByteArray>
#include <QString>
#include <QCryptographicHash>
#include <QRegularExpression>
#include <optional>
#include <limits>
#include <iostream>
#include <cstring>
#include <functional>
#include <string>
#include <algorithm>
#include <cstdlib>
std::string nativeFixture(bool);
bool nativeValidate(const std::string&);
#include "cathnetwork.h"
namespace {
const QByteArray genesis=QByteArray::fromHex(cath_mainnet::genesis);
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
std::optional<quint64> amount(const QString &input)
{
    static const QRegularExpression rx("^(0|[1-9][0-9]{0,11})(?:[.,]([0-9]{1,8}))?$");
    const auto m=rx.match(input.trimmed());if(!m.hasMatch())return {};
    const auto n=m.captured(1).toULongLong(),f=m.captured(2).leftJustified(8,u'0').toULongLong();
    if(n>(std::numeric_limits<quint64>::max()-f)/unit)return {};
    return n*unit+f;
}

bool pqValid(const QString& destination,const QString& owner) {
    const auto parts=destination.trimmed().split(u':');
    const auto to=parts.size()==3?strictHex(parts[1],32):QByteArray();

    return !(to.size()!=32||to==QByteArray(32,'\0')||destination!=receiving(to)||to==strictHex(owner,32));
}
enum class Rail {invalid, classic, pq};
struct Pick {
    Rail rail=Rail::invalid;
    bool review=false;
    bool split=false;
    bool atomic=false;
    quint64 c=0,p=0,feeC=0,feeP=0;
};
Rail classify(const QString& recipient,const QString& own,
              const std::function<bool(const QString&)>& classic) {
    if(recipient.isEmpty()||recipient.size()>512||recipient!=recipient.trimmed())return Rail::invalid;
    const auto l=recipient.toLower();
    if(l.startsWith("cathpq")||l.startsWith("cath-pq")||recipient.contains(u':'))
       return pqValid(recipient,own)?Rail::pq:Rail::invalid;
    static const QRegularExpression ascii(QStringLiteral("\\A[!-~]+\\z"));
    if(!ascii.match(recipient).hasMatch())return Rail::invalid;
    return classic(recipient)?Rail::classic:Rail::invalid;
}
struct VerifiedPair {
    QString classic,pq,classicPayee,pqPayee; bool authenticated=false;
};
Pick quote(const QString& target,const QString& requested,const QString& own,
           quint64 ordinarySpendable,quint64 pqInput,quint64 classicFee,quint64 pqFee,
           const std::function<bool(const QString&)>& validate,
           const std::optional<VerifiedPair>& pair={}) {
    const auto rail=classify(target,own,validate);
    Pick no; no.rail=rail;
    const auto need=amount(requested);
    if(!need||!*need||rail==Rail::invalid)return no;
    const auto m=std::numeric_limits<quint64>::max();
    const quint64 capC=ordinarySpendable>classicFee?ordinarySpendable-classicFee:0;
    const quint64 capP=pqFee>0 && pqInput>pqFee?pqInput-pqFee-1:0;
    if(rail==Rail::classic&&capC>=*need)return {rail,true,false,true,*need,0,classicFee,0};
    if(rail==Rail::pq&&capP>=*need)return {rail,true,false,true,0,*need,0,pqFee};
    if(!pair||!pair->authenticated||pair->classicPayee.isEmpty()||pair->classicPayee!=pair->pqPayee||
       (rail==Rail::classic?target!=pair->classic:target!=pair->pq)||
       classify(pair->classic,own,validate)!=Rail::classic||classify(pair->pq,own,validate)!=Rail::pq)return no;
    const auto c=std::min(capC,*need-1), p=*need-c;
    if(!c||!p||p>capP||classicFee>m-pqFee||*need>m-classicFee-pqFee)return no;
    return {rail,true,true,false,c,p,classicFee,pqFee};
}
}
