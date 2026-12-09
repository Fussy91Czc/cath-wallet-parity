#pragma once
#include <QObject>
#include <QDir>
#include <QUrl>
#include <QJsonObject>
#include <QStringList>
#include <deque>
#include <functional>
#include <utility>
using Answer = std::function<void(QJsonObject)>;
struct Mock {
    QStringList calls;
    QString walletErrorMethod;
    std::deque<std::function<void()>> queue;
    std::function<QJsonObject(QString,QJsonObject)> answer;
    void post(QString method,QJsonObject params,Answer done) {
        calls << method;
        queue.emplace_back([=]{done(answer(method,params));});
    }
    void drain() { for(int i=0;i<100 && !queue.empty();++i) {auto f=std::move(queue.front());queue.pop_front();f();} }
};
class NodeBridge:public QObject {
    Q_OBJECT
public:
    Mock *mock;
    QUrl verifiedLocalEndpoint() const {return QUrl("http://127.0.0.1:12345");}
    void pqLocalPost(QString route,QJsonObject request,Answer done) {
        if(route=="json_rpc")mock->post(request.value("method").toString(),request.value("params").toObject(),[done](QJsonObject r){done({{"result",r}});});
        else mock->post(route,request,done);
    }
signals:
    void routeChanged();
};
class NativeWallet:public QObject {
    Q_OBJECT
public:
    QDir dir;
    QString m_address="fixture-address", m_unlocked="3";
    qint64 m_networkBlocks=20001;
    QStringList pending;
    NodeBridge bridge;
    bool ready=true,working=false,staking=false;
    bool isOpen()const{return true;}
    bool busy()const{return working;}
    bool syncReady()const{return ready;}
    bool pqStakeExclusive()const{return staking;}
    void call(QString method,QJsonObject params,Answer done,std::function<void()> failed) {
        bridge.mock->post(method,params,[this,method,done,failed](QJsonObject result){
            if(bridge.mock->walletErrorMethod==method)failed();
            else done(std::move(result));
        });
    }
signals:
    void changed();
    void syncChanged();
};
class PqSetup:public QObject {
    Q_OBJECT
public:
    enum {Confirmed,StorageError};
    bool proof=true, visible=true;
    bool unlocked()const{return visible;}
    bool hasCurrentProof()const{return proof;}
    QString owner()const{return QString(64,'b');}
    int backupState()const{return Confirmed;}
signals:
    void changed();
};
class Preferences:public QObject {
    Q_OBJECT
public:
    QString visibility="public";
    QString readAmountVisibility(QString)const{return visibility;}
signals:
    void amountVisibilityChanged();
};
