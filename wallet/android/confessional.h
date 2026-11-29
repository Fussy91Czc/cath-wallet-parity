#pragma once

#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QTimer>
#include <QVariantList>
#include <functional>

class Confessional final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList rooms MEMBER rooms NOTIFY changed)
    Q_PROPERTY(QVariantList messages MEMBER messages NOTIFY changed)
    Q_PROPERTY(QString nickname MEMBER nickname NOTIFY changed)
    Q_PROPERTY(QString error MEMBER error NOTIFY changed)
    Q_PROPERTY(bool joined READ joined NOTIFY changed)
    Q_PROPERTY(bool busy MEMBER busy NOTIFY changed)
    Q_PROPERTY(int online MEMBER online NOTIFY changed)
public:
    explicit Confessional(QObject *parent = nullptr);
    bool joined() const { return !currentRoom.isEmpty(); }
    Q_INVOKABLE void setVisible(bool visible);
    Q_INVOKABLE void join(const QString &room);
    Q_INVOKABLE void leave();
    Q_INVOKABLE void send(const QString &text);
    Q_INVOKABLE void report(qint64 id);
signals:
    void changed();
    void sent();
private:
    using Receive = std::function<void(const QJsonObject &)>;
    void post(QJsonObject request, Receive received);
    void poll();
    void resetRoom();
    QString translatedError(const QString &code) const;
    QNetworkAccessManager network;
    QTimer timer;
    QVariantList rooms, messages;
    QString token, currentRoom, nickname, error;
    qint64 lastId = 0;
    quint64 epoch = 0;
    bool busy = false, visible = false, polling = false;
    int online = 0;
};
