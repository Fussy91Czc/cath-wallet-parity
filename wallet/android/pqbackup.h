#pragma once

#include <QByteArray>
#include <QString>
#include <openssl/evp.h>
#include <memory>
#include <optional>

// Private rehearsal format. Pins must be retained independently of the encrypted file.
namespace cath_pq_backup {
struct Pins {
    QByteArray owner;
    QByteArray fileHash;
};
struct Backup {
    QByteArray encryptedDer;
    Pins pins;
};
using Key = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;

std::optional<Backup> create(QByteArrayView recoverySecret);
Key restore(QByteArrayView encryptedDer, const Pins &expected, QByteArrayView recoverySecret);
bool saveNewLocal(const QString &destination, const Backup &backup);
}
