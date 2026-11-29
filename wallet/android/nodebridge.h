#pragma once
#include <QNetworkAccessManager>
#include <QTcpServer>
#include <functional>

class NodeBridge final : public QTcpServer {
public:
    explicit NodeBridge(QObject *parent = nullptr);
    bool start();
    void stop();
    void blockCount(std::function<void(qint64)> received);
private:
    void attach(QTcpSocket *socket);
    QNetworkAccessManager network;
};
