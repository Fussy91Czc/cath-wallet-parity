#pragma once

#include "voicelimits.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

// The existing voice transport already authenticates the wallet, binds the
// ciphertext to a transaction proof, and encrypts separately for both parties.
// Version 1 adds text inside that ciphertext. Legacy audio remains unchanged.
namespace cath_attachment {
inline constexpr qsizetype MaxTextBytes = 4096;
inline constexpr qsizetype MaxEnvelopeBytes = 704000;
inline constexpr qsizetype SealBytes = 48;
inline const QString EnvelopeFormat = QStringLiteral("payment-v1");

struct Encoded {
    QString format;
    QByteArray data;
    bool valid = false;
};
struct Decoded {
    QString text;
    QString audioFormat;
    QByteArray audio;
    bool valid = false;
};

inline bool validText(const QString &text) {
    const auto utf8 = text.toUtf8();
    if (text.trimmed().isEmpty() || utf8.size() > MaxTextBytes ||
        QString::fromUtf8(utf8) != text) return false;
    for (const auto character : text) {
        if (character.category() == QChar::Other_Control &&
            character != u'\n' && character != u'\r' && character != u'\t') return false;
    }
    return true;
}

inline bool allowedFormat(const QString &format) {
    return format == EnvelopeFormat || cath_voice::allowedFormat(format);
}
inline qsizetype maxBytes(const QString &format) {
    return format == EnvelopeFormat ? MaxEnvelopeBytes : cath_voice::maxBytes(format);
}
inline bool validCiphertextSize(qsizetype size, const QString &format) {
    return allowedFormat(format) && size > SealBytes + (format == EnvelopeFormat ? 2 : 128) &&
           size <= SealBytes + maxBytes(format);
}

inline Decoded decode(const QByteArray &raw, const QString &format) {
    if (format != EnvelopeFormat) {
        if (!cath_voice::validMedia(raw, format)) return {};
        return {QString(), format, raw, true};
    }
    if (raw.size() > MaxEnvelopeBytes || QString::fromUtf8(raw).toUtf8() != raw) return {};
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(raw, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) return {};
    const auto envelope = document.object();
    const auto keys = envelope.keys();
    const QSet<QString> actual(keys.begin(), keys.end());
    const QSet<QString> textKeys{QStringLiteral("version"), QStringLiteral("text")};
    const QSet<QString> mediaKeys{QStringLiteral("version"), QStringLiteral("text"), QStringLiteral("audio")};
    if ((actual != textKeys && actual != mediaKeys) ||
        envelope.value("version").toInteger(-1) != 1 || !envelope.value("text").isString()) return {};
    Decoded result;
    result.text = envelope.value("text").toString();
    if (!validText(result.text)) return {};
    if (envelope.contains("audio")) {
        if (!envelope.value("audio").isObject()) return {};
        const auto audio = envelope.value("audio").toObject();
        if (audio.size() != 2 || !audio.value("format").isString() || !audio.value("data").isString()) return {};
        result.audioFormat = audio.value("format").toString();
        const auto encoded = audio.value("data").toString().toLatin1();
        result.audio = QByteArray::fromBase64(encoded, QByteArray::AbortOnBase64DecodingErrors);
        if (result.audio.toBase64() != encoded || !cath_voice::validMedia(result.audio, result.audioFormat)) return {};
    }
    result.valid = true;
    return result;
}

inline Encoded encode(const QJsonObject &draft) {
    const auto text = draft.value("text").toString();
    const bool audio = draft.contains("data") || draft.contains("format");
    const auto format = draft.value("format").toString();
    const auto encoded = draft.value("data").toString().toLatin1();
    const auto raw = QByteArray::fromBase64(encoded, QByteArray::AbortOnBase64DecodingErrors);
    if (audio && (raw.toBase64() != encoded || !cath_voice::validMedia(raw, format))) return {};
    if (text.isEmpty()) return audio ? Encoded{format, raw, true} : Encoded{};
    if (!validText(text)) return {};
    QJsonObject envelope{{"version", 1}, {"text", text}};
    if (audio) envelope.insert("audio", QJsonObject{{"format", format}, {"data", QString::fromLatin1(encoded)}});
    auto payload = QJsonDocument(envelope).toJson(QJsonDocument::Compact);
    if (payload.size() > MaxEnvelopeBytes) return {};
    return {EnvelopeFormat, std::move(payload), true};
}
}
