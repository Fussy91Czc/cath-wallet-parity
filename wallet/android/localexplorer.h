#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUrl>
#include <QVariantMap>

class QNetworkReply;

// The only endpoint setter is a C++ slot wired to the verified owned CathNodeHost.
class LocalExplorer final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QVariantMap result READ result NOTIFY changed)
public:
    explicit LocalExplorer(QObject *parent = nullptr);
    bool available() const { return m_endpoint.isValid() && !m_endpoint.isEmpty(); }
    bool busy() const { return !m_reply.isNull(); }
    QString error() const { return m_error; }
    QVariantMap result() const { return m_result; }
    Q_INVOKABLE void latest();
    Q_INVOKABLE void findHeight(const QString &value);
    Q_INVOKABLE void findBlock(const QString &value);
    Q_INVOKABLE void findTransaction(const QString &value);
    Q_INVOKABLE void clear();
    void setVerifiedEndpoint(const QString &endpoint);
signals:
    void changed();
private:
    enum class Lookup { Latest, Height, Block, Transaction };
    void query(Lookup lookup, const QString &value = {});
    void cancel();
    QNetworkAccessManager m_network;
    QUrl m_endpoint;
    QPointer<QNetworkReply> m_reply;
    QString m_error;
    QVariantMap m_result;
};
