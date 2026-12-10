#pragma once
#include <QObject>
#include <QTimer>
#include <QString>
#include <QJsonObject>
#include <functional>
class NativeWallet;class PqSetup;
class PqStatusBadge final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool confirmed READ confirmed NOTIFY changed)
    Q_PROPERTY(bool balanceVerified READ balanceVerified NOTIFY changed)
    Q_PROPERTY(QString amount READ amount NOTIFY changed)
    Q_PROPERTY(QString lastKnownAmount READ lastKnownAmount NOTIFY changed)
    Q_PROPERTY(QString combinedAmount READ combinedAmount NOTIFY changed)
    Q_PROPERTY(QString confirmedNativeAmount READ confirmedNativeAmount NOTIFY changed)
    Q_PROPERTY(QString lastCombinedAmount READ lastCombinedAmount NOTIFY changed)
    Q_PROPERTY(QString lastConfirmedNativeAmount READ lastConfirmedNativeAmount NOTIFY changed)
    Q_PROPERTY(QString lastPairedPqAmount READ lastPairedPqAmount NOTIFY changed)
public:
    PqStatusBadge(NativeWallet&,PqSetup&,std::function<bool()> operationBusy={});
    bool confirmed()const;
    bool balanceVerified()const;
    QString amount()const;
    QString lastKnownAmount()const;
    QString combinedAmount()const;
    QString confirmedNativeAmount()const;
    QString lastCombinedAmount()const;
    QString lastConfirmedNativeAmount()const;
    QString lastPairedPqAmount()const;
signals:
    void changed();
private:
    friend class PqStatusProof;
    NativeWallet &wallet;PqSetup &setup;
    std::function<bool()> operationBusy;
    QTimer timer;
    QString walletAddress,owner,endpoint,tip,nativeAmount,confirmedNative,combined;
    QString lastCombined,lastConfirmedNative,lastPairedPq;
    qint64 count=-1,checkedAt=0;
    quint64 atoms=0,lastAtoms=0,generation=0;
    bool running=false,verified=false;
    bool remembered=false,paired=false,awaitingNative=false,nativeRefreshStarted=false,pairChecking=false;
    bool eligible()const;
    bool historyIdentity()const;
    bool spendingActive()const;
    void session();
    void refresh();
    void invalidate(bool clearHistory=false);
    void finish(quint64,bool,QString={},quint64=0);
    void requestNativeRefresh();
    void confirmPair();
    using Answer=std::function<void(QJsonObject)>;
    void post(quint64,const QString&,const QJsonObject&,Answer);
    void rpc(quint64,const QString&,const QJsonObject&,Answer);
};
