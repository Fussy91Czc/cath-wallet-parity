#include "pqbackup.h"
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryFile>
#include <openssl/core_names.h>
#include <openssl/pkcs12.h>
#include <openssl/rand.h>
#include <array>

namespace cath_pq_backup {
namespace {
constexpr int iterations = 600000;
constexpr qsizetype maxArchiveSize = 16384;
constexpr size_t publicSize = 1952;
using Encrypted = std::unique_ptr<X509_SIG, decltype(&X509_SIG_free)>;
using PrivateInfo = std::unique_ptr<PKCS8_PRIV_KEY_INFO, decltype(&PKCS8_PRIV_KEY_INFO_free)>;

bool validSecret(QByteArrayView secret)
{
    return secret.size() >= 32 && secret.size() <= 256;
}

QByteArray owner(EVP_PKEY *key)
{
    std::array<unsigned char, publicSize> pub{};
    size_t length = 0;
    if (!key || !EVP_PKEY_is_a(key, "ML-DSA-65") ||
        !EVP_PKEY_get_octet_string_param(key, OSSL_PKEY_PARAM_PUB_KEY, pub.data(), pub.size(), &length) ||
        length != pub.size()) return {};
    return QCryptographicHash::hash(QByteArrayView(reinterpret_cast<const char *>(pub.data()), length),
                                    QCryptographicHash::Sha3_256);
}

bool expectedProfile(const X509_SIG *encrypted)
{
    const X509_ALGOR *algorithm = nullptr;
    X509_SIG_get0(encrypted, &algorithm, nullptr);
    if (OBJ_obj2nid(algorithm->algorithm) != NID_pbes2 || !algorithm->parameter) return false;
    std::unique_ptr<PBE2PARAM, decltype(&PBE2PARAM_free)> pbe(
        static_cast<PBE2PARAM *>(ASN1_TYPE_unpack_sequence(ASN1_ITEM_rptr(PBE2PARAM), algorithm->parameter)),
        PBE2PARAM_free);
    if (!pbe || OBJ_obj2nid(pbe->encryption->algorithm) != NID_aes_256_cbc ||
        !pbe->encryption->parameter || pbe->encryption->parameter->type != V_ASN1_OCTET_STRING ||
        ASN1_STRING_length(pbe->encryption->parameter->value.octet_string) != 16 ||
        OBJ_obj2nid(pbe->keyfunc->algorithm) != NID_id_pbkdf2 || !pbe->keyfunc->parameter) return false;
    std::unique_ptr<PBKDF2PARAM, decltype(&PBKDF2PARAM_free)> kdf(
        static_cast<PBKDF2PARAM *>(ASN1_TYPE_unpack_sequence(ASN1_ITEM_rptr(PBKDF2PARAM), pbe->keyfunc->parameter)),
        PBKDF2PARAM_free);
    return kdf && ASN1_INTEGER_get(kdf->iter) == iterations &&
           (!kdf->keylength || ASN1_INTEGER_get(kdf->keylength) == 32) &&
           kdf->salt->type == V_ASN1_OCTET_STRING && ASN1_STRING_length(kdf->salt->value.octet_string) == 16 &&
           kdf->prf && OBJ_obj2nid(kdf->prf->algorithm) == NID_hmacWithSHA256;
}

Encrypted parseEncrypted(QByteArrayView der)
{
    Encrypted fail(nullptr, X509_SIG_free);
    if (der.empty() || der.size() > maxArchiveSize) return fail;
    const auto *first = reinterpret_cast<const unsigned char *>(der.data());
    const auto *cursor = first;
    Encrypted encrypted(d2i_X509_SIG(nullptr, &cursor, der.size()), X509_SIG_free);
    if (!encrypted || cursor != first + der.size() || !expectedProfile(encrypted.get())) return fail;
    return encrypted;
}
}

std::optional<Backup> create(QByteArrayView recoverySecret)
{
    if (!validSecret(recoverySecret)) return std::nullopt;
    Key key(EVP_PKEY_Q_keygen(nullptr, nullptr, "ML-DSA-65"), EVP_PKEY_free);
    const auto identity = owner(key.get());
    if (identity.size() != 32) return std::nullopt;
    PrivateInfo clear(EVP_PKEY2PKCS8(key.get()), PKCS8_PRIV_KEY_INFO_free);
    std::array<unsigned char, 16> salt{};
    if (!clear || RAND_bytes(salt.data(), salt.size()) != 1) return std::nullopt;
    Encrypted encrypted(PKCS8_encrypt(-1, EVP_aes_256_cbc(), recoverySecret.data(), int(recoverySecret.size()),
                        salt.data(), salt.size(), iterations, clear.get()), X509_SIG_free);
    if (!encrypted || !expectedProfile(encrypted.get())) return std::nullopt;
    const int size = i2d_X509_SIG(encrypted.get(), nullptr);
    if (size <= 0 || size > maxArchiveSize) return std::nullopt;
    QByteArray der(size, Qt::Uninitialized);
    auto *out = reinterpret_cast<unsigned char *>(der.data());
    if (i2d_X509_SIG(encrypted.get(), &out) != size) return std::nullopt;
    return Backup{der, {identity, QCryptographicHash::hash(der, QCryptographicHash::Sha256)}};
}

Key restore(QByteArrayView encryptedDer, const Pins &expected, QByteArrayView recoverySecret)
{
    Key fail(nullptr, EVP_PKEY_free);
    if (!validSecret(recoverySecret) || encryptedDer.empty() || encryptedDer.size() > maxArchiveSize ||
        expected.owner.size() != 32 || expected.fileHash.size() != 32 ||
        QCryptographicHash::hash(encryptedDer, QCryptographicHash::Sha256) != expected.fileHash) return fail;
    auto encrypted = parseEncrypted(encryptedDer);
    if (!encrypted) return fail;
    PrivateInfo clear(PKCS8_decrypt(encrypted.get(), recoverySecret.data(), int(recoverySecret.size())),
                      PKCS8_PRIV_KEY_INFO_free);
    if (!clear) return fail;
    Key key(EVP_PKCS82PKEY(clear.get()), EVP_PKEY_free);
    if (owner(key.get()) != expected.owner) return fail;
    return key;
}

bool saveNewLocal(const QString &destination, const Backup &backup)
{
    if (destination.isEmpty() || backup.encryptedDer.isEmpty() || backup.encryptedDer.size() > maxArchiveSize ||
        QCryptographicHash::hash(backup.encryptedDer, QCryptographicHash::Sha256) != backup.pins.fileHash ||
        !parseEncrypted(backup.encryptedDer))
        return false;
    // QTemporaryFile uses owner-only permissions. The same-directory rename never replaces another backup.
    QTemporaryFile staging(QFileInfo(destination).absolutePath() + "/.cath-pq-XXXXXX");
    if (!staging.open() || staging.write(backup.encryptedDer) != backup.encryptedDer.size() ||
        !staging.flush() || !staging.seek(0) || staging.read(maxArchiveSize + 1) != backup.encryptedDer ||
        staging.error() != QFileDevice::NoError || !staging.rename(destination)) return false;
    staging.setAutoRemove(false);
    return true;
}
}
