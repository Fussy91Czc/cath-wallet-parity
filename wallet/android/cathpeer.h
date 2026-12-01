#pragma once

#include <QObject>
#include <QJsonObject>
#include <QStringList>
#include <memory>

namespace cath_peer {
// Work stays an exact 128-bit hexadecimal string throughout the protocol.
struct Head {
    qint64 height = 0; // Block count, including genesis.
    QString hash, work;
    bool operator==(const Head &other) const;
    bool outranks(const Head &other) const;
};
struct Network {
    QString wireName, genesis, nettype, fallbackGateway;
    qint64 stakingHeight = -1, rulesVersion = -1;
    static Network mainnet();
};
bool parseHeader(const QJsonObject &, Head &);
bool validHash(const QString &);
bool validHex(const QString &, qsizetype maximum);
bool readRound(const QJsonObject &, qint64 position, const Head &end,
               QJsonObject &payload, qint64 &next, QString &hash, qsizetype &hexSize);
}

// Owns no wallet or keys. Only the owned loopback daemon can validate/import
// blocks or transactions. The public listener exposes a fixed, read-mostly API.
class CathPeer final : public QObject {
    Q_OBJECT
public:
    explicit CathPeer(QObject *parent = nullptr);
    // Explicit profile supports isolated regtest integration; never exposed to QML.
    explicit CathPeer(const cath_peer::Network &network, QObject *parent = nullptr);
    ~CathPeer() override;
    int activePort() const;
public slots:
    void setLocalEndpoint(const QString &endpoint);
    void setPeers(const QStringList &urls);
    void setListenPort(int port);
    void setShareEnabled(bool enabled);
    void pollNow();
    void requestRelay();
signals:
    void stateChanged(bool synchronized, qint64 localHeight, qint64 targetHeight,
                      int peers, const QString &status);
    void listenChanged(int activePort, const QString &status);
    // True means a separate native peer accepted the transaction, not confirmation.
    void transactionRelayed(const QString &txid, bool acceptedByPeer);
private:
    struct Impl;
    std::unique_ptr<Impl> d;
};
