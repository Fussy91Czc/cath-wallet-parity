#pragma once

#include <QByteArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QVariantMap>

class QNetworkReply;

class DevWallet final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool hasKey READ hasKey NOTIFY identityChanged)
    Q_PROPERTY(QString address READ address NOTIFY identityChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY viewChanged)
    Q_PROPERTY(QVariantMap view READ view NOTIFY viewChanged)
    Q_PROPERTY(QString error READ error NOTIFY viewChanged)

public:
    explicit DevWallet(QString identityPath, QObject *parent = nullptr);
    static QString chainId();
    static bool validAddress(const QString &address);

    bool hasKey() const;
    QString address() const { return m_address; }
    bool busy() const { return !m_reply.isNull(); }
    QVariantMap view() const { return m_view; }
    QString error() const { return m_error; }

    Q_INVOKABLE QString createKey(const QString &password);
    Q_INVOKABLE QString unlock(const QString &password);
    Q_INVOKABLE void copyAddress();
    Q_INVOKABLE void demo();
    Q_INVOKABLE void refresh(const QString &endpoint, const QString &watchAddress);

signals:
    void identityChanged();
    void viewChanged();

private:
    void cancel();
    void fail(const QString &message);
    bool accept(const QByteArray &data, const QString &expectedAddress, bool demo);

    QString m_identityPath;
    QString m_address;
    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_reply;
    QByteArray m_body;
    QVariantMap m_view;
    QString m_error;
};
