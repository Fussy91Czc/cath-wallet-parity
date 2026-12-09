#pragma once
#include "pqstakejournal.h"
#include "pqmigrationscan.h"
#include <QObject>
#include <QUrl>
#include <QVariantMap>
#include <functional>
class NativeWallet;class PqSetup;class Preferences;class PqMigration;class PqPayment;
class PqStake final:public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap view READ view NOTIFY changed)
public:
    PqStake(NativeWallet&,PqSetup&,Preferences&,PqMigration&,PqPayment&);
    QVariantMap view() const;
    Q_INVOKABLE void preview(const QString &deposit,int index,const QString &fee);
    Q_INVOKABLE void confirm(const QUrl &file,const QString &code);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void reconcile();
signals:
    void changed();
private:
    using Review=cath_pq_stake_wallet::Review;using Record=cath_pq_stake_wallet::Record;
    using Signed=cath_pq_stake_wallet::Signed;using Answer=std::function<void(QJsonObject)>;
    using Done=std::function<void()>;
    NativeWallet &wallet;PqSetup &setup;Preferences &preferences;PqMigration &migration;PqPayment &payment;
    QString address,owner,visibility,endpoint,state,lastId,minFee;
    quint64 generation=0;bool busy=false,pending=false;
    std::optional<Review> draft;
    void session();bool allowed()const;bool fresh(quint64)const;bool otherBusy()const;
    void update();void finish(QString state,bool discard=false);
    cath_pq_stake_wallet::Journal journal()const;
    void post(quint64,const QString&,const QJsonObject&,Answer);
    void rpc(quint64,const QString&,const QJsonObject&,Answer);
    void call(quint64,const QString&,const QJsonObject&,Answer);
    void gate(quint64,std::function<void(qint64)>);
    void readStake(quint64,const QString&,quint32,std::function<void(Review,QString,qint64,QString)>);
    void checkLive(quint64,const Review&,Done);
    void checkFee(quint64,const Review&,const QString&,Done);
    void persist(const Review&,const Signed&);
};
