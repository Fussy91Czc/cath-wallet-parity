#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QSettings>
#include <QVariantMap>

class WalletAds final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    Q_PROPERTY(bool whileLocked READ whileLocked WRITE setWhileLocked NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(QString minimum READ minimum NOTIFY changed)
    Q_PROPERTY(int dailyLimit READ dailyLimit NOTIFY changed)
    Q_PROPERTY(QString country READ country NOTIFY changed)
    Q_PROPERTY(QString region READ region NOTIFY changed)
    Q_PROPERTY(QVariantMap current READ current NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
public:
    explicit WalletAds(QObject *parent = nullptr);
    bool enabled() const { return m_enabled; }
    bool whileLocked() const { return m_whileLocked; }
    bool loading() const { return m_loading; }
    QString minimum() const { return m_minimum; }
    int dailyLimit() const { return m_dailyLimit; }
    QString country() const { return m_country; }
    QString region() const { return m_region; }
    QVariantMap current() const;
    QString status() const { return m_status; }
    void setEnabled(bool value);
    void setWhileLocked(bool value);
    void setWalletOpen(bool value);
    Q_INVOKABLE bool save(const QString &minimum, int limit, const QString &country, const QString &region);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void openAd();
    Q_INVOKABLE void dismissAd();

signals:
    void changed();

private:
    bool allowed() const;
    void show(const QJsonObject &catalog);
    void closeAd();
    QSettings settings;
    QNetworkAccessManager network;
    bool m_enabled = false, m_whileLocked = false, m_walletOpen = false, m_loading = false;
    quint64 requestId = 0;
    int m_dailyLimit = 3;
    QString m_minimum, m_country, m_region, m_status;
    QVariantMap m_current;
};
