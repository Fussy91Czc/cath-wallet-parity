// Wire adapter for the selected native CATH PQ stake profile.
#pragma once
#include "pqpaymentv6.h"
#include <QJsonObject>
#include <optional>
namespace cath_pq_stake_wallet {
using Signed=cath_pq_payment::Signed;
struct Review {
    QByteArray genesis, stake, classicalOwner, owner, feeTx;
    quint32 stakeIndex=0,feeIndex=0,days=0;
    quint64 principal=0,reward=0,opened=0,unlock=0,feeInput=0,fee=0,output=0;
    bool binding=false,mature=false;
};
bool valid(const Review &r);
quint64 weight(const Review &r);
// For v7, the returned draft has a zero classical signature. Only the local
// native wallet may replace those 64 bytes after verifying its stake authority.
std::optional<Signed> signDraft(QByteArrayView envelope,const QString &code,const Review &r);
bool verify(const Review &r,const Signed &tx,bool finalSignature);
bool exactCountersign(const Review &r,const Signed &draft,const Signed &result);
QJsonObject encode(const Review &r);
std::optional<Review> decode(const QJsonObject &o);
QString hex(QByteArrayView bytes);
QByteArray strictHex(const QString &s,qsizetype bytes);
std::optional<quint64> decimal(const QJsonValue &v);
std::optional<quint64> coins(const QString &s);
QString display(quint64 atoms);
}
