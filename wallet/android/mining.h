#pragma once
#include <QObject>
#include <QSettings>
#include <QThread>
#include <QTimer>
#include <QVariantList>

class EmbeddedMiner;

class Mining final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY changed)
    Q_PROPERTY(double rate MEMBER hashRate NOTIFY changed)
    Q_PROPERTY(int accepted MEMBER acceptedShares NOTIFY changed)
    Q_PROPERTY(int rejected MEMBER rejectedShares NOTIFY changed)
    Q_PROPERTY(QVariantList events MEMBER events NOTIFY eventsChanged)
    Q_PROPERTY(QString status MEMBER statusText NOTIFY changed)
    Q_PROPERTY(int threads READ threads WRITE setThreads NOTIFY changed)
    Q_PROPERTY(int limit READ limit WRITE setLimit NOTIFY changed)
    Q_PROPERTY(bool solo READ solo WRITE setSolo NOTIFY changed)
    Q_PROPERTY(int maxThreads READ maxThreads CONSTANT)
    Q_PROPERTY(QString endpoint READ endpoint CONSTANT)
    Q_PROPERTY(bool mineOnStartup READ mineOnStartup WRITE setMineOnStartup NOTIFY changed)
    Q_PROPERTY(QString startupAddress READ startupAddress NOTIFY changed)
    Q_PROPERTY(QString payoutAddress READ payoutAddress NOTIFY changed)
public:
    explicit Mining(QObject *parent = nullptr);
    ~Mining();
    bool active() const { return running; }
    int threads() const { return threadCount; }
    int limit() const { return loadLimit; }
    bool solo() const { return soloMode; }
    int maxThreads() const;
    QString endpoint() const;
    bool mineOnStartup() const { return startAutomatically; }
    QString startupAddress() const { return savedAddress; }
    QString payoutAddress() const { return activeAddress; }
    void setThreads(int n);
    void setLimit(int percent);
    void setSolo(bool enabled);
    void setMineOnStartup(bool enabled);
    void rememberAddress(const QString &address);
    void switchWallet();
    void startIfEnabled();
    Q_INVOKABLE void start(const QString &address);
    Q_INVOKABLE void stop();
signals:
    void changed();
    void eventsChanged();
private:
    void record(const QString &message, const QString &detail = {});
    QVariantList events;
    QSettings settings;
    QThread thread;
    QObject *context;
    EmbeddedMiner *worker = nullptr; // accessed only in the worker thread
    QTimer serviceTimer;
    bool running = false;
    bool soloMode = false;
    bool startAutomatically = false;
    QString savedAddress, activeAddress;
    quint64 session = 0;
    int threadCount = 1, loadLimit = 50;
    int acceptedShares = 0, rejectedShares = 0;
    double hashRate = 0;
    QString statusText;
};
