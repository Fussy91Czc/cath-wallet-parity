#pragma once

#include <QNetworkAccessManager>
#include <QSettings>
#include <QTimer>

class WalletUpdates final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool automatic READ automatic WRITE setAutomatic NOTIFY changed)
    Q_PROPERTY(bool checking READ checking NOTIFY changed)
    Q_PROPERTY(QString availableVersion MEMBER m_availableVersion NOTIFY changed)
    Q_PROPERTY(QString status MEMBER m_status NOTIFY changed)
public:
    explicit WalletUpdates(QObject *parent = nullptr);
    bool automatic() const { return m_automatic; }
    bool checking() const { return m_checking; }
    void setAutomatic(bool enabled);

    Q_INVOKABLE void checkNow();
    Q_INVOKABLE void openDownload();
signals:
    void changed();
private:
    QSettings settings;
    QTimer timer;
    QNetworkAccessManager network;
    bool m_automatic = false;
    bool m_checking = false;
    QString m_status, m_availableVersion;
};
