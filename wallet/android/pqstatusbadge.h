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
    Q_PROPERTY(QString amount READ amount NOTIFY changed)
public:
    PqStatusBadge(NativeWallet&,PqSetup&);
    bool confirmed()const;
    QString amount()const;
signals:
    void changed();
private:
    NativeWallet &wallet;PqSetup &setup;
    QTimer timer;
    QString walletAddress,owner,endpoint,tip;
    qint64 count=-1,checkedAt=0;
    quint64 atoms=0,generation=0;
    bool running=false,verified=false;
    bool eligible()const;
    void session();
    void refresh();
    void invalidate();
    void finish(quint64,bool,QString={},quint64=0);
    using Answer=std::function<void(QJsonObject)>;
    void post(quint64,const QString&,const QJsonObject&,Answer);
    void rpc(quint64,const QString&,const QJsonObject&,Answer);
};
