#pragma once
// Durable, explicitly spend-key-signed CATH PQ migration plan. Public signed
// transaction wires and public key images only, never seeds or private keys.
// Separate from the irreversible per-transaction journal.
#include "pqplan.h"
#include "cathnetwork.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <algorithm>
#include <limits>

namespace cath_pq_approved {
using cath_pq_plan::Plan;
using cath_pq_journal::Scope;
using cath_pq_journal::SignedTx;
constexpr qint64 maxFileBytes = qint64(cath_pq_plan::maxWire)*2+2*1024*1024;
constexpr const char* fileName = "pq-approved-plan-v1.json";
enum class Result { Ok, Missing, Corrupt, Mismatch, IoError };
struct Saved {
    Plan plan;
    QStringList baseIds;
    QString signature;
};
inline QString path(const QDir &dir) { return dir.filePath(QLatin1String(fileName)); }
inline bool canonicalNumber(const QJsonValue &v,quint64 &out) {
    const QString s=v.toString();
    if(s.isEmpty()||s.size()>20||(s.size()>1&&s.startsWith(u'0')))return false;
    bool ok=false;out=s.toULongLong(&ok);
    return ok&&QString::number(out)==s;
}
inline QStringList sortedImages(const QStringList &images) {
    auto x=images;x.sort();return x;
}
inline QString planMessage(const Scope &scope,const Saved &s) {
    // Every plan-specific field is included in the independent native spend-key
    // consent: a change to any signed blob, budget, input or history prefix
    // invalidates the signed message.
    QStringList fields{
        QString::fromLatin1(cath_mainnet::pq_consent_domain)+"/PLAN/v2",
        scope.genesis,scope.walletAddress,scope.owner,"public","account=0",
        QString::number(s.plan.cap.maxSource),QString::number(s.plan.cap.maxFee),
        QString::number(s.baseIds.size())
    };
    fields.append(s.baseIds);
    fields.append(QString::number(s.plan.batches.size()));
    for (const auto &b:s.plan.batches) {
        fields.append({b.tx.txid,
            QString::number(b.tx.source),QString::number(b.tx.principal),
            QString::number(b.tx.change),QString::number(b.tx.fee),
            QString::fromLatin1(QCryptographicHash::hash(b.tx.blob,QCryptographicHash::Sha256).toHex()),
            QString::number(b.images.size())});
        fields.append(sortedImages(b.images));
    }
    return fields.join(u'\n');
}
inline QJsonObject encode(const Scope &scope,const Saved &s) {
    QJsonArray history;
    for(const auto &id:s.baseIds)history.append(id);
    QJsonArray batches;
    for (const auto &b:s.plan.batches) {
        batches.append(QJsonObject{
            {"txid",b.tx.txid},{"blob",QString::fromLatin1(b.tx.blob.toHex())},
            {"source",QString::number(b.tx.source)},{"principal",QString::number(b.tx.principal)},
            {"change",QString::number(b.tx.change)},{"fee",QString::number(b.tx.fee)},
            {"images",QJsonArray::fromStringList(sortedImages(b.images))}
        });
    }
    return {
        {"version",1},{"wallet",scope.walletAddress},
        {"genesis",scope.genesis},{"owner",scope.owner},
        {"budget_source",QString::number(s.plan.cap.maxSource)},
        {"budget_fee",QString::number(s.plan.cap.maxFee)},
        {"base_ids",history},{"batches",batches},{"signature",s.signature}
    };
}
inline bool validScope(const Scope &scope){
    return !scope.walletAddress.isEmpty()&&scope.walletAddress.size()<=256&&
        cath_pq_plan::id(scope.genesis)&&cath_pq_plan::id(scope.owner);
}
inline Result read(const QDir &dir,const Scope &scope,Saved &out){
    out={};
    if(!validScope(scope))return Result::Mismatch;
    const auto name=path(dir);
    const QFileInfo metadata(name);
    if(!metadata.exists()&&!metadata.isSymLink())return Result::Missing;
    if(!metadata.isFile()||metadata.isSymLink()||metadata.size()<32||metadata.size()>maxFileBytes)
        return Result::Corrupt;
    QFile file(name);
    if(!file.open(QIODevice::ReadOnly))return Result::IoError;
    const auto bytes=file.read(maxFileBytes+1);
    if(bytes.size()>maxFileBytes||!file.atEnd()||file.error()!=QFile::NoError)return Result::Corrupt;
    QJsonParseError error{};
    const auto doc=QJsonDocument::fromJson(bytes,&error);
    if(error.error!=QJsonParseError::NoError||!doc.isObject())return Result::Corrupt;
    const auto o=doc.object();
    if(o.value("version").toInteger(-1)!=1||o.value("wallet").toString()!=scope.walletAddress||
       o.value("genesis").toString()!=scope.genesis||o.value("owner").toString()!=scope.owner)
        return Result::Mismatch;
    Saved proposed;
    if(!canonicalNumber(o.value("budget_source"),proposed.plan.cap.maxSource)||
       !canonicalNumber(o.value("budget_fee"),proposed.plan.cap.maxFee)||
       proposed.plan.cap.maxSource<=proposed.plan.cap.maxFee||!proposed.plan.cap.maxFee)
        return Result::Corrupt;
    const auto sig=o.value("signature").toString();
    if(sig.size()<10||sig.size()>256||sig.contains(u'\n')||sig.contains(u'\r'))
        return Result::Corrupt;
    proposed.signature=sig;
    if(!o.value("base_ids").isArray()||!o.value("batches").isArray())
        return Result::Corrupt;
    const auto bases=o.value("base_ids").toArray(),batch=o.value("batches").toArray();
    if(bases.size()>1024||batch.isEmpty()||batch.size()>cath_pq_plan::maxBatches)
        return Result::Corrupt;
    for (const auto &v:bases){
        const auto id=v.toString();
        if(!cath_pq_plan::id(id))return Result::Corrupt;
        proposed.baseIds.append(id);
    }
    for (const auto &value:batch) {
        if(!value.isObject())return Result::Corrupt;
        const auto b=value.toObject();
        SignedTx tx;
        tx.txid=b.value("txid").toString();
        const auto blob=b.value("blob").toString();
        if(blob.size()<16||blob.size()>2*1024*1024||blob.size()%2)return Result::Corrupt;
        tx.blob=QByteArray::fromHex(blob.toLatin1());
        if(QString::fromLatin1(tx.blob.toHex())!=blob)return Result::Corrupt;
        if(!canonicalNumber(b.value("source"),tx.source)||
           !canonicalNumber(b.value("principal"),tx.principal)||
           !canonicalNumber(b.value("change"),tx.change)||
           !canonicalNumber(b.value("fee"),tx.fee))return Result::Corrupt;
        const auto images=cath_pq_plan::images(b.value("images"));
        if(images.isEmpty()||!proposed.plan.add(tx,images))return Result::Corrupt;
    }
    out=std::move(proposed);
    return Result::Ok;
}
inline Result save(const QDir &dir,const Scope &scope,const Saved &s){
    if(!validScope(scope)||s.signature.size()<10||s.signature.size()>256||
       s.plan.batches.isEmpty()||s.baseIds.size()>1024||s.plan.bytes>cath_pq_plan::maxWire)
        return Result::Corrupt;
    Saved prior;
    const auto existing=read(dir,scope,prior);
    if(existing!=Result::Missing)return existing==Result::Ok?Result::Mismatch:existing;
    const auto data=QJsonDocument(encode(scope,s)).toJson(QJsonDocument::Compact);
    if(data.size()>maxFileBytes)return Result::Corrupt;
    QSaveFile file(path(dir));
    if(!file.open(QIODevice::WriteOnly))return Result::IoError;
    if(!file.setPermissions(QFileDevice::ReadOwner|QFileDevice::WriteOwner)){
        file.cancelWriting();return Result::IoError;
    }
    if(file.write(data)!=data.size()||!file.commit())return Result::IoError;
    Saved verified;
    if(read(dir,scope,verified)!=Result::Ok||verified.signature!=s.signature||
       verified.plan.batches.size()!=s.plan.batches.size()||
       planMessage(scope,verified)!=planMessage(scope,s))
        return Result::Corrupt;
    return Result::Ok;
}
inline Result discard(const QDir &dir,const Scope &scope){
    Saved prior;
    const auto code=read(dir,scope,prior);
    if(code==Result::Missing)return Result::Ok;
    if(code!=Result::Ok)return code;
    return QFile::remove(path(dir))?Result::Ok:Result::IoError;
}
} // namespace cath_pq_approved
