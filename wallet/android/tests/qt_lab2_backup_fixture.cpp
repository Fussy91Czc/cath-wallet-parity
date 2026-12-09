// Test fixture for precisely one fixed-value payment on the private LAB2 genesis.
#include "pqbackup.h"
#include <QCoreApplication>
#include <QFile>
#include <QtEndian>
#include <openssl/core_names.h>
#include <cstdio>

namespace {
QByteArray digest(const QString &hex)
{
    const auto bytes = hex.toLatin1();
    const auto raw = QByteArray::fromHex(bytes);
    return raw.size() == 32 && raw.toHex() == bytes ? raw : QByteArray{};
}
QByteArray le64(quint64 n)
{
    n = qToLittleEndian(n);
    return QByteArray(reinterpret_cast<const char *>(&n), sizeof(n));
}
bool run(const QStringList &args, QByteArrayView secret)
{
    using namespace cath_pq_backup;
    if (args.size() == 3 && args[1] == "create") {
        const auto backup = create(secret);
        if (!backup || !saveNewLocal(args[2], *backup)) return false;
        const auto pins = backup->pins.owner.toHex() + ' ' + backup->pins.fileHash.toHex() + '\n';
        return std::fwrite(pins.constData(), 1, pins.size(), stdout) == size_t(pins.size());
    }
    if (args.size() != 7 || args[1] != "witness") return false;
    const Pins pins{digest(args[3]), digest(args[4])};
    const auto previous = digest(args[5]), recipient = digest(args[6]);
    if (previous.isEmpty() || recipient.isEmpty() || recipient == pins.owner) return false;
    QFile file(args[2]);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 16384) return false;
    auto key = restore(file.read(16385), pins, secret);
    if (!key) return false;
    const auto genesis = QByteArray::fromHex("758834fc8690982b60f21cf3e75a9c55b50915cebcbf9b36b2e1adbf214cb0c1");
    const auto transcript = QByteArray("CATH-PQ-LAB2/SPEND") + genesis + char(1) + previous +
        QByteArray(4, char(0)) + pins.owner + le64(20000000000ULL) + recipient + le64(19900000000ULL) + le64(100000000ULL);
    QByteArray witness(1952 + 3309, Qt::Uninitialized);
    auto *out = reinterpret_cast<unsigned char *>(witness.data());
    size_t pkSize = 0, sigSize = 3309;
    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> signer(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    if (!signer || EVP_PKEY_get_octet_string_param(key.get(), OSSL_PKEY_PARAM_PUB_KEY, out, 1952, &pkSize) != 1 ||
        pkSize != 1952 || EVP_DigestSignInit_ex(signer.get(), nullptr, nullptr, nullptr, nullptr, key.get(), nullptr) != 1 ||
        EVP_DigestSign(signer.get(), out + pkSize, &sigSize,
                       reinterpret_cast<const unsigned char *>(transcript.constData()), transcript.size()) != 1 ||
        sigSize != 3309) return false;
    const auto hex = witness.toHex();
    return std::fwrite(hex.constData(), 1, hex.size(), stdout) == size_t(hex.size());
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QByteArray secret(64, Qt::Uninitialized);
    // The caller supplies exactly 32 random bytes encoded as 64 hex characters via a private pipe.
    const bool haveSecret = std::fread(secret.data(), 1, size_t(secret.size()), stdin) == size_t(secret.size()) &&
                            std::fgetc(stdin) == EOF;
    const bool ok = haveSecret && run(app.arguments(), secret);
    OPENSSL_cleanse(secret.data(), secret.size());
    return ok ? 0 : 1;
}
