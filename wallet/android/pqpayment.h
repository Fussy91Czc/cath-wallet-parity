#pragma once
#include "pqpaymentv6.h"
#include "pqmigrationscan.h"
#include <QObject>
#include <QUrl>
#include <QTimer>
#include <QVariantMap>
#include <optional>
class NativeWallet;
class PqSetup;
class Preferences;
class PqPayment final:public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap view READ view NOTIFY changed)
public:
    PqPayment(NativeWallet &wallet,PqSetup &setup,Preferences &preferences);
    QVariantMap view() const;
    Q_INVOKABLE void preview(QString destination,QString amount,QString fee);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void confirm(const QUrl &file,const QString &code);
    Q_INVOKABLE void reconcile();
    Q_INVOKABLE void copyAddress() const;
signals:
    void changed();
private:
    using Review=cath_pq_payment::Review;
    using Signed=cath_pq_payment::Signed;
    using Output=cath_pq_scan::Output;
    struct Record {Review review; Signed signedTx;};
    NativeWallet &wallet;
    PqSetup &setup;
    Preferences &preferences;
    QString owner, address, choice, endpoint, state, previousBlock, lastTxid, minimumFee;
    quint64 epoch=0;
    bool busy=false, pending=false, networkReady=false;
    QTimer policyTimer;
    void refreshReceivingPolicy();
    std::optional<Review> draft;
    void session();
    void status(const QString &s);
    bool allowed() const;
    QString directory() const;
    std::optional<Record> load() const;
    bool persist(const Record &r) const;
    bool archive(const Record &r) const;
    void post(quint64 i,const QString &route,const QJsonObject &params,cath_pq_scan::Answer next);
    void rpc(quint64 i,const QString &method,const QJsonObject &params,cath_pq_scan::Answer next);
    void gate(quint64 i,std::function<void()> next);
    void outputs(quint64 i,std::function<void(QList<Output>)> next);
};
