#pragma once

#include "cathnodemanifest.h"
#include <QObject>
#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>
#include <functional>
#include <memory>

class QNetworkReply;
class QLockFile;

class CathNodeHost final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool supported READ supported CONSTANT)
    Q_PROPERTY(bool bundledNode READ bundledNode CONSTANT)
    Q_PROPERTY(bool installed READ installed NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
    Q_PROPERTY(bool autoStart READ autoStart WRITE setAutoStart NOTIFY changed)
    Q_PROPERTY(int progress READ progress NOTIFY changed)
    Q_PROPERTY(qint64 height READ height NOTIFY changed)
    Q_PROPERTY(qint64 targetHeight READ targetHeight NOTIFY changed)
    Q_PROPERTY(int peerCount READ peerCount NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString version READ version NOTIFY changed)
    Q_PROPERTY(QString dataDirectory READ dataDirectory CONSTANT)
    Q_PROPERTY(QString localEndpoint READ localEndpoint NOTIFY changed)
    Q_PROPERTY(QString peersText READ peersText NOTIFY changed)
    Q_PROPERTY(bool shareEnabled READ shareEnabled NOTIFY changed)
    Q_PROPERTY(int listenPort READ listenPort NOTIFY changed)
    Q_PROPERTY(int activeListenPort READ activeListenPort NOTIFY changed)
    Q_PROPERTY(QString sharingStatus READ sharingStatus NOTIFY changed)
public:
    explicit CathNodeHost(QObject *parent = nullptr, const QString &isolatedStorage = QString());
    ~CathNodeHost() override;
    static QString platform();
    bool supported() const { return !platform().isEmpty(); }
    bool bundledNode() const {
#if defined(Q_OS_ANDROID) && defined(CATH_ANDROID_EMBEDDED_NODE_SHA256)
        return true;
#else
        return false;
#endif
    }
    bool installed() const { return !m_package.isEmpty(); }
    bool busy() const { return m_installing || m_preparing; }
    bool running() const { return m_process.state() != QProcess::NotRunning; }
    bool ready() const { return m_rpcVerified && m_peerReady && running() && !m_stopping; }
    bool autoStart() const { return m_autoStart; }
    int progress() const { return m_progress; }
    qint64 height() const { return m_height; }
    qint64 targetHeight() const { return m_targetHeight; }
    int peerCount() const { return m_peerCount; }
    QString status() const { return m_status; }
    QString error() const { return m_error; }
    QString version() const { return m_manifest.version; }
    QString dataDirectory() const;
    QString localEndpoint() const { return ready() ? rpcEndpoint() : QString(); }
    QStringList peers() const { return m_peers; }
    QString peersText() const { return m_peers.join('\n'); }
    bool shareEnabled() const { return m_shareEnabled; }
    int listenPort() const { return m_listenPort; }
    int activeListenPort() const { return m_activeListenPort; }
    QString sharingStatus() const { return m_sharingStatus; }
    Q_INVOKABLE void installAndStart();
    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void setAutoStart(bool enabled);
    void startIfEnabled();
    Q_INVOKABLE bool configurePeers(const QString &addresses, int port, bool share);
public slots:
    void setPeerState(bool ready, qint64 localHeight, qint64 targetHeight, int peerCount, const QString &status);
    void setListenState(int activePort, const QString &status);
signals:
    void changed();
    // The sync controller receives only an identity-checked owned daemon.
    void rpcEndpointChanged(const QString &endpoint);
    // The wallet bridge receives an endpoint only after peer synchronization.
    void localEndpointChanged(const QString &endpoint);
    void peerConfigurationChanged(const QStringList &peers, int listenPort, bool shareEnabled);
private:
    friend class CathNodeTest;
    using ToolCallback = std::function<void(bool, const QByteArray &, const QByteArray &)>;
    QString rootDirectory() const;
    QString rpcEndpoint() const;
    QString archivePath() const;
    bool readInstalled();
    bool validateArchive();
    void downloadArchive(const QByteArray &envelope, const cath_node::Manifest &manifest);
    void activate(const QByteArray &envelope, const cath_node::Manifest &manifest, const QString &download);
    void rejectCandidate(const QString &reason);
    void prepareRuntime();
    void launch(const QString &bundle);
    void pollRpc();
    void invalidateRpc();
    void publishState();
    void fail(const QString &message);
    void restartAfterCrash();
    void shutdownProcess();
    void runTool(const QString &, const QStringList &, ToolCallback, const QString &bundle = QString());
    void callRpc(const QString &, const QJsonObject &, std::function<void(QJsonObject, bool)>);
    QNetworkAccessManager m_downloadNetwork, m_localNetwork;
    QPointer<QNetworkReply> m_download;
    QProcess m_process;
    QTimer m_rpcTimer, m_restartTimer;
    QElapsedTimer m_uptime;
    std::shared_ptr<QTemporaryDir> m_runtime, m_downloadDirectory;
    std::unique_ptr<QLockFile> m_installLock;
    cath_node::Manifest m_manifest;
    cath_node::Manifest m_previousManifest;
    QString m_previousPackage;
    bool m_activationPending = false;
    QString m_package, m_status, m_error, m_announcedEndpoint, m_rpcAnnouncement;
    QString m_runtimeBundle;
    QString m_isolatedStorage;
    bool m_autoStart = false, m_wantRun = false, m_installing = false, m_preparing = false;
    bool m_stopping = false, m_rpcVerified = false, m_peerReady = false, m_polling = false;
    int m_progress = 0, m_generation = 0, m_healthFailures = 0, m_restartAttempt = 0;
    quint16 m_rpcPort = 0;
    qint64 m_height = 0, m_targetHeight = 0;
    int m_peerCount = 0;
    QStringList m_peers;
    int m_listenPort = 39480;
    bool m_shareEnabled = false;
    int m_activeListenPort = 0;
    QString m_sharingStatus;
};
