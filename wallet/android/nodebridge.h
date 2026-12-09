#pragma once
#include <QNetworkAccessManager>
#include <QJsonObject>
#include <QTcpServer>
#include <QUrl>
#include <functional>

class NodeBridge final : public QTcpServer {
    Q_OBJECT
public:
    explicit NodeBridge(QObject *parent = nullptr);
    bool start();
    void stop();
    void setLocalEndpoint(const QString &endpoint);
#ifdef CATH_WALLET_PQ_TRANSFER_SUPPORT
    QUrl verifiedLocalEndpoint() const {return localEndpoint;}
    void pqLocalPost(const QString &route, const QJsonObject &body, std::function<void(QJsonObject)> result);
#endif
    bool usingLocalNode() const { return !localEndpoint.isEmpty(); }
    void blockCount(std::function<void(qint64)> received);
    void publicRead(const QString &route, const QJsonObject &body, std::function<void(QJsonObject)> received);
signals:
    void routeChanged();
    void localTransactionQueued();
private:
    friend class BridgeProof;
    using Bytes = std::function<void(QByteArray)>;
    void post(const QString &route, const QByteArray &body, qsizetype limit, Bytes received, bool forceGateway = false);
    void identityRead(const QUrl &endpoint, quint64 generation, const QString &method,
                      const QJsonObject &params, std::function<void(QJsonObject)> received);
    void attach(QTcpSocket *socket);
    QNetworkAccessManager network, localNetwork;
    QUrl localEndpoint, candidateEndpoint, gatewayEndpoint;
    quint64 revision = 0;
};
