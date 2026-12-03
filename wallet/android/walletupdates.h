#pragma once

#include <QNetworkAccessManager>
#include <QSettings>
#include <QTimer>

class WalletUpdates final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool automatic READ automatic WRITE setAutomatic NOTIFY changed)
    Q_PROPERTY(bool checking READ checking NOTIFY changed)
    Q_PROPERTY(bool downloading READ downloading NOTIFY changed)
    Q_PROPERTY(bool updateReady READ updateReady NOTIFY changed)
    Q_PROPERTY(bool inAppInstallSupported READ inAppInstallSupported CONSTANT)
    Q_PROPERTY(QString availableVersion MEMBER m_availableVersion NOTIFY changed)
    Q_PROPERTY(QString status MEMBER m_status NOTIFY changed)
public:
    explicit WalletUpdates(QObject *parent = nullptr);
    bool automatic() const { return m_automatic; }
    bool checking() const { return m_checking; }
    bool downloading() const { return m_downloading; }
    bool updateReady() const { return !m_verifiedVersion.isEmpty() && m_verifiedVersion == m_availableVersion; }
    bool inAppInstallSupported() const;
    void setAutomatic(bool enabled);

    void androidDownloadFinished(bool ok,const QString &version);
    Q_INVOKABLE void checkNow();
    Q_INVOKABLE void openDownload();
    Q_INVOKABLE void downloadUpdate();
    Q_INVOKABLE void installUpdate();
signals:
    void changed();
private:
    QSettings settings;
    QTimer timer, downloadTimer;
    QNetworkAccessManager network;
    bool m_automatic = false;
    bool m_checking = false;
    bool m_downloading = false;
    QString m_status, m_availableVersion, m_verifiedVersion, m_downloadUrl;
};
