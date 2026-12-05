#pragma once
#include <QByteArray>
#include <optional>

namespace cath_pq_setup {
struct IdentityFile { QByteArray der, owner, digest; };
bool cryptoAvailable();
std::optional<IdentityFile> createIdentity(QByteArrayView recoverySecret);
bool verifyIdentity(QByteArrayView der, QByteArrayView owner, QByteArrayView digest, QByteArrayView recoverySecret);
}
