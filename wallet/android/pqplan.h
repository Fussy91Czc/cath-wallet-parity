#pragma once
#include "pqjournal.h"
#include <QSet>
#include <QStringList>
#include <QJsonArray>
#include <algorithm>
namespace cath_pq_plan {
constexpr qsizetype maxBatches=64;
constexpr qsizetype maxWire=8*1024*1024;
inline bool id(const QString &s) {
    return s.size()==64 && s!=QString(64,u'0') &&
        std::all_of(s.cbegin(),s.cend(),[](QChar c){return (c>=u'0'&&c<=u'9')||(c>=u'a'&&c<=u'f');});
}
inline QStringList images(const QJsonValue &value) {
    if(!value.isArray())return {};
    const auto a=value.toArray();
    if(a.isEmpty()||a.size()>16)return {};
    QSet<QString> seen;QStringList out;
    for(const auto &v:a){
        const auto s=v.toString();
        if(!id(s)||seen.contains(s))return {};
        seen.insert(s);out.append(s);
    }
    out.sort();return out;
}
struct Batch {cath_pq_journal::SignedTx tx; QStringList images;};
struct Plan {
    cath_pq_journal::Budget cap{};
    QList<Batch> batches;
    QSet<QString> usedImages,usedIds;
    quint64 source=0,fee=0,principal=0;
    qsizetype bytes=0;
    bool add(const cath_pq_journal::SignedTx &tx,const QStringList &inputs) {
        if(batches.size()>=maxBatches||!id(tx.txid)||usedIds.contains(tx.txid)||
            tx.blob.size()<8||tx.blob.size()>maxWire-bytes||tx.blob.at(0)!=5||
            tx.change||!tx.principal||!tx.fee||tx.fee>=tx.source||
            tx.principal!=tx.source-tx.fee||source>cap.maxSource||fee>cap.maxFee||
            tx.source>cap.maxSource-source||tx.fee>cap.maxFee-fee||
            inputs.isEmpty()||inputs.size()>16)return false;
        QSet<QString> local;
        for(const auto &i:inputs){
            if(!id(i)||local.contains(i)||usedImages.contains(i))return false;
            local.insert(i);
        }
        usedImages.unite(local);usedIds.insert(tx.txid);batches.append({tx,inputs});
        source+=tx.source;fee+=tx.fee;principal+=tx.principal;bytes+=tx.blob.size();
        return true;
    }
    bool full() const {return batches.size()>=maxBatches||source>=cap.maxSource||fee>=cap.maxFee;}
    QStringList exclusions() const {QStringList a=usedImages.values();a.sort();return a;}
};
}
