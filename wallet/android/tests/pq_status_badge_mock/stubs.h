#pragma once
#include <QObject>
#include <QJsonObject>
#include <QStringList>
#include <QUrl>
#include <deque>
#include <functional>

using Answer=std::function<void(QJsonObject)>;
struct Mock {
    QStringList calls;
    std::deque<std::function<void()>> queue;
    std::function<QJsonObject(QString,QJsonObject)> answer;
    void post(QString method,QJsonObject params,Answer next){
        calls<<method;
        queue.emplace_back([=]{next(answer(method,params));});
    }
};
class NodeBridge:public QObject {
    Q_OBJECT
public:
    Mock *mock=nullptr;
    QUrl endpoint{"http://127.0.0.1:12345"};
    QUrl verifiedLocalEndpoint()const{return endpoint;}
    void pqLocalPost(QString route,QJsonObject request,Answer next){
        if(route=="json_rpc")mock->post(request["method"].toString(),request["params"].toObject(),
            [next](QJsonObject value){next({{"result",value}});});
        else mock->post(route,request,next);
    }
signals:
    void routeChanged();
};
class NativeWallet:public QObject {
    Q_OBJECT
public:
    NodeBridge bridge;
    QString m_address="fixture-wallet",m_balance="273 763,738 569 97";
    QJsonObject pending;
    qint64 m_networkBlocks=5686;
    bool opened=true,ready=true,working=false,stakeOperation=false;
    int refreshCalls=0;
    bool isOpen()const{return opened;}
    bool syncReady()const{return opened&&ready;}
    bool busy()const{return working;}
    bool pqStakeExclusive()const{return stakeOperation;}
    void refresh(){++refreshCalls;ready=false;emit syncChanged();}
    void completeRefresh(){ready=true;emit syncChanged();emit changed();}
    void call(QString method,QJsonObject params,Answer next,std::function<void()> failed){
        bridge.mock->post(method,params,[next,failed](QJsonObject result){
            if(result.contains("error"))failed();else next(result);
        });
    }
signals:
    void changed();
    void syncChanged();
};
class PqSetup:public QObject {
    Q_OBJECT
public:
    QString ownerKey=QString(64,u'b');
    bool visible=true;
    bool unlocked()const{return visible;}
    QString owner()const{return ownerKey;}
signals:
    void changed();
};
