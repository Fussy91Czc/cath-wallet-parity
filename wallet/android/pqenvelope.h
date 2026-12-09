#pragma once
#include <QByteArray>
#include <QScopeGuard>
#include <QString>
#include <sodium.h>

namespace cath_pq_envelope {
inline const QByteArray magic("CATH-PQB\x01");
constexpr qsizetype maximum = 17 * 1024;
inline void erase(QByteArray &value) {
    if (!value.isEmpty()) sodium_memzero(value.data(), value.size());
    value.clear();
}
inline void erase(QString &value) {
    if (!value.isEmpty()) sodium_memzero(value.data(), value.size() * sizeof(QChar));
    value.clear();
}
inline QByteArray mac(QByteArrayView key, QByteArrayView data) {
    Q_ASSERT(key.size() == crypto_auth_hmacsha256_KEYBYTES);
    QByteArray out(crypto_auth_hmacsha256_BYTES, Qt::Uninitialized);
    crypto_auth_hmacsha256(reinterpret_cast<unsigned char *>(out.data()),
        reinterpret_cast<const unsigned char *>(data.data()), data.size(),
        reinterpret_cast<const unsigned char *>(key.data()));
    return out;
}
inline QByteArray pass(QByteArrayView master) { return mac(master, "CATH-PQ-BACKUP/PKCS8-PASSWORD/v1"); }
inline QByteArray tag(QByteArrayView master, QByteArrayView record) {
    auto key = mac(master, "CATH-PQ-BACKUP/RECORD-MAC/v1");
    auto result = mac(key, record);
    erase(key);
    return result;
}
inline QString formatCode(const QByteArray &master) {
    auto checksum = mac(master, "CATH-PQ-BACKUP/CODE-CHECK/v1").left(3).toHex();
    auto hex = master.toHex();
    QString out;
    for (int i = 0; i < hex.size(); i += 8) {
        out += QString::fromLatin1(hex.constData()+i, 8);
        out += '-';
    }
    out += QString::fromLatin1(checksum);
    erase(hex);
    return out;
}
inline QByteArray decodeCode(const QString &value) {
    if (value.size() > 150) return {};
    QByteArray compact;
    compact.reserve(70);
    const auto clearCompact = qScopeGuard([&] { erase(compact); });
    for (const QChar ch : QStringView(value).trimmed()) {
        if (ch == u'-' || ch.isSpace()) continue;
        ushort n = ch.unicode();
        if (n >= 'A' && n <= 'F') n += 'a' - 'A';
        if (compact.size() >= 70 || !((n >= '0' && n <= '9') || (n >= 'a' && n <= 'f'))) return {};
        compact.append(char(n));
    }
    if (compact.size() != 70) return {};
    QByteArray raw(32, Qt::Uninitialized);
    if (sodium_hex2bin(reinterpret_cast<unsigned char*>(raw.data()), 32,
                       compact.constData(), 64, nullptr, nullptr, nullptr) != 0 ||
        mac(raw, "CATH-PQ-BACKUP/CODE-CHECK/v1").left(3).toHex() != QByteArrayView(compact).last(6)) {
        erase(raw);
        return {};
    }
    return raw;
}

// The caller may use the derived password only during the callback.
template<typename Callback>
bool authenticated(QByteArrayView data, const QString &code, Callback use) {
    if (sodium_init() < 0 || data.size() <= magic.size()+96 || data.size() > maximum ||
        !data.startsWith(magic)) return false;
    auto master = decodeCode(code);
    const auto clearMaster = qScopeGuard([&] { erase(master); });
    if (master.size() != 32) return false;
    const auto signedPart = data.chopped(32);
    const auto expectedTag = tag(master, signedPart);
    if (sodium_memcmp(expectedTag.constData(), data.last(32).data(), 32) != 0) return false;
    const auto owner = data.sliced(magic.size(), 32);
    const auto digest = data.sliced(magic.size()+32, 32);
    const auto der = signedPart.sliced(magic.size()+64);
    auto password = pass(master);
    const auto clearPassword = qScopeGuard([&] { erase(password); });
    return use(der, owner, digest, QByteArrayView(password));
}
}
