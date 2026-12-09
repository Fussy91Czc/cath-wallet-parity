#pragma once
#include <QJsonObject>
#include <QString>
#include <QList>
#include <functional>
namespace cath_pq_scan {
using Answer=std::function<void(QJsonObject)>;
using Post=std::function<void(const QString &,const QJsonObject &,Answer)>;
struct Output { QString txid, block; quint32 index; quint64 amount, unlock; };
using Detailed=std::function<void(bool,quint64,quint64,QString,QList<Output>)>;
void runDetailed(const QString &owner,const QString &genesis,Post post,Detailed result,quint64 firstHeight=0);
using Result=std::function<void(bool,quint64,quint64,QString)>;
// The owner is compared locally. Requests contain block heights and canonical transaction IDs.
void run(const QString &owner,const QString &genesis,Post post,Result result,quint64 firstHeight=0);
}
