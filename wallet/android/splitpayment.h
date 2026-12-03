#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <limits>

namespace cath_split {
constexpr qint64 journalLimit = 32 * 1024 * 1024;
constexpr int maxParts = 128;

inline bool add(qint64 &total, qint64 amount) {
    if (amount <= 0 || total > std::numeric_limits<qint64>::max() - amount) return false;
    total += amount;
    return true;
}

inline bool validParts(const QJsonArray &parts, qint64 amount, qint64 fee) {
    static const QRegularExpression txId(QStringLiteral(R"(\A[0-9a-f]{64}\z)"));
    static const QRegularExpression hex(QStringLiteral(R"(\A[0-9a-fA-F]+\z)"));
    if (parts.isEmpty() || parts.size()>maxParts) return false;
    QSet<QString> ids;
    qint64 sum=0, fees=0, bytes=0;
    for (const auto &entry : parts) {
        const auto item=entry.toObject();
        const auto id=item.value("id").toString(), data=item.value("metadata").toString();
        if (data.isEmpty() || data.size()%2 || data.size()>journalLimit || bytes>journalLimit-data.size()
            || !txId.match(id).hasMatch() || !hex.match(data).hasMatch() || ids.contains(id)
            || !add(sum,item.value("atoms").toInteger(-1)) || !add(fees,item.value("fee").toInteger(-1))) return false;
        ids.insert(id);
        bytes+=data.size();
    }
    return sum==amount && fees==fee;
}

inline QJsonArray decode(const QJsonObject &result, qint64 expected, qint64 &fees) {
    const auto ids=result.value("tx_hash_list").toArray(), bytes=result.value("tx_metadata_list").toArray();
    const auto amounts=result.value("amount_list").toArray(), feeList=result.value("fee_list").toArray();
    const auto recipients=result.value("amounts_by_dest_list").toArray();
    const auto n=ids.size();
    if (n<1 || n>maxParts || bytes.size()!=n || amounts.size()!=n || feeList.size()!=n || recipients.size()!=n) return {};
    QJsonArray parts;
    qint64 sumFees=0;
    for (qsizetype i=0;i<n;++i) {
        const auto outputs=recipients.at(i).toObject().value("amounts").toArray();
        const auto a=amounts.at(i).toInteger(-1), f=feeList.at(i).toInteger(-1);
        if (outputs.size()!=1 || outputs.first().toInteger(-1)!=a || !add(sumFees,f)) return {};
        parts.append(QJsonObject{{"id",ids.at(i)},{"metadata",bytes.at(i)},{"atoms",a},{"fee",f}});
    }
    if (!validParts(parts,expected,sumFees)) return {};
    fees=sumFees;
    return parts;
}

inline void selectPart(QJsonObject &record, int index) {
    const auto part=record.value("parts").toArray().at(index).toObject();
    record["partIndex"]=index;
    record["id"]=part.value("id");
    record["metadata"]=part.value("metadata");
}

inline bool validJournal(const QJsonObject &record) {
    const auto parts=record.value("parts").toArray();
    const int i=record.value("partIndex").toInt(-1);
    if (i<0 || i>=parts.size() || !validParts(parts,record.value("totalAtoms").toInteger(-1),record.value("feeAtoms").toInteger(-1))) return false;
    const auto part=parts.at(i).toObject();
    return part.value("id")==record.value("id") && part.value("metadata")==record.value("metadata");
}
}
