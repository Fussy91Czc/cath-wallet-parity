#include "confessional.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>

Confessional::Confessional(QObject *parent) : QObject(parent)
{
    timer.setInterval(3000);
    connect(&timer, &QTimer::timeout, this, &Confessional::poll);
}

void Confessional::post(QJsonObject data, Receive received)
{
    QNetworkRequest request(QUrl(QStringLiteral("https://lajkto.eu/cath/mainnet/zpovednice.php")));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(8000);
    if (!token.isEmpty()) data.insert("token", token);
    auto *reply = network.post(request, QJsonDocument(data).toJson(QJsonDocument::Compact));
    constexpr int limit = 160 * 1024;
    reply->setReadBufferSize(limit + 1);
    connect(reply, &QNetworkReply::readyRead, reply, [reply] {
        if (reply->bytesAvailable() > limit) reply->abort();
    });
    const auto generation = epoch;
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation, received = std::move(received)] {
        if (generation == epoch) {
            const auto code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const auto result = code >= 200 && code < 500 && reply->bytesAvailable() <= limit
                ? QJsonDocument::fromJson(reply->readAll()).object() : QJsonObject{};
            received(result);
        }
        reply->deleteLater();
    });
}

void Confessional::setVisible(bool show)
{
    visible = show;
    if (!show) {
        timer.stop();
        return;
    }
    if (joined()) {
        timer.start();
        poll();
    }
    post({{"action", "rooms"}}, [this](const QJsonObject &result) {
        const auto list = result.value("rooms").toObject();
        rooms.clear();
        for (auto it = list.begin(); it != list.end(); ++it)
            rooms.append(QVariantMap{{"code", it.key()}, {"name", it.value().toString()}});
        if (rooms.isEmpty()) error = translatedError({});
        else if (!joined()) error.clear();
        emit changed();
    });
}

void Confessional::resetRoom()
{
    timer.stop();
    polling = false;
    currentRoom.clear();
    messages.clear();
    lastId = 0;
    online = 0;
}

void Confessional::join(const QString &room)
{
    if (busy || room.isEmpty()) return;
    ++epoch;
    resetRoom();
    busy = true;
    error.clear();
    emit changed();
    post({{"action", "join"}, {"room", room}}, [this](const QJsonObject &result) {
        busy = false;
        if (result.value("ok").toBool() && !result.value("token").toString().isEmpty()) {
            token = result.value("token").toString();
            nickname = result.value("nick").toString();
            currentRoom = result.value("room").toString();
            if (visible && joined()) {
                timer.start();
                poll();
            }
        } else {
            error = translatedError(result.value("error").toString());
        }
        emit changed();
    });
}

void Confessional::leave()
{
    if (busy || !joined()) return;
    ++epoch;
    resetRoom();
    busy = true;
    error.clear();
    post({{"action", "leave"}}, [this](const QJsonObject &result) {
        busy = false;
        if (!result.value("ok").toBool()) error = translatedError(result.value("error").toString());
        emit changed();
    });
    emit changed();
}

void Confessional::poll()
{
    if (!visible || !joined() || polling) return;
    polling = true;
    post({{"action", "poll"}, {"after", lastId}}, [this](const QJsonObject &result) {
        polling = false;
        if (result.value("ok").toBool()) {
            online = result.value("online").toInt();
            for (const auto item : result.value("messages").toArray()) {
                const auto message = item.toObject();
                const auto id = message.value("id").toInteger();
                if (id <= lastId) continue;
                lastId = id;
                messages.append(message.toVariantMap());
            }
            while (messages.size() > 160) messages.removeFirst();
        } else {
            const auto code = result.value("error").toString();
            if (code == "session_expired" || code == "not_in_room") {
                ++epoch;
                resetRoom();
                busy = false;
                if (code == "session_expired") token.clear();
            }
            error = translatedError(code);
        }
        emit changed();
    });
}

void Confessional::send(const QString &text)
{
    if (busy || !joined() || text.trimmed().isEmpty()) return;
    busy = true;
    emit changed();
    post({{"action", "send"}, {"text", text}}, [this](const QJsonObject &result) {
        busy = false;
        if (result.value("ok").toBool()) {
            error.clear();
            emit sent();
            poll();
        } else {
            error = translatedError(result.value("error").toString());
        }
        emit changed();
    });
}

void Confessional::report(qint64 id)
{
    if (!joined() || busy || id < 1) return;
    busy = true;
    emit changed();
    post({{"action", "report"}, {"id", id}}, [this](const QJsonObject &result) {
        busy = false;
        error = result.value("ok").toBool()
            ? tr("Zpráva byla nahlášena.") : translatedError(result.value("error").toString());
        emit changed();
    });
}

QString Confessional::translatedError(const QString &code) const
{
    if (code == "session_expired" || code == "not_in_room") return tr("Vstup do místnosti znovu.");
    if (code == "rate_limited") return tr("Počkej chvíli před dalším pokusem.");
    if (code == "links_or_phone") return tr("Zpráva obsahuje odkaz nebo telefonní číslo.");
    if (code == "invalid_length") return tr("Zpráva musí mít 1 až 500 znaků.");
    return tr("Se Zpovědnicí se nepodařilo spojit.");
}
