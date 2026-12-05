#include "pqsetupcrypto.h"
#include "pqbackup.h"
#include <openssl/rand.h>
#include <array>

namespace cath_pq_setup {
bool cryptoAvailable()
{
    auto *ctx = EVP_PKEY_CTX_new_from_name(nullptr, "ML-DSA-65", nullptr);
    const bool available = ctx != nullptr;
    EVP_PKEY_CTX_free(ctx);
    return available;
}
std::optional<IdentityFile> createIdentity(QByteArrayView recoverySecret)
{
    auto result = cath_pq_backup::create(recoverySecret);
    if (!result) return std::nullopt;
    return IdentityFile{result->encryptedDer, result->pins.owner, result->pins.fileHash};
}
bool verifyIdentity(QByteArrayView der, QByteArrayView owner, QByteArrayView digest, QByteArrayView recoverySecret)
{
    auto key = cath_pq_backup::restore(der, {owner.toByteArray(), digest.toByteArray()}, recoverySecret);
    if (!key) return false;
    QByteArray challenge("CATH-PQ-SETUP/RECOVERY-CHECK/v1");
    std::array<unsigned char, 32> nonce{};
    if (RAND_bytes(nonce.data(), nonce.size()) != 1) return false;
    challenge.append(reinterpret_cast<const char *>(nonce.data()), nonce.size());
    const auto *msg = reinterpret_cast<const unsigned char *>(challenge.constData());
    std::array<unsigned char, 3309> signature{};
    size_t length = signature.size();
    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    if (!ctx || EVP_DigestSignInit_ex(ctx.get(), nullptr, nullptr, nullptr, nullptr, key.get(), nullptr) != 1 ||
        EVP_DigestSign(ctx.get(), signature.data(), &length, msg, challenge.size()) != 1 ||
        length != signature.size() || EVP_MD_CTX_reset(ctx.get()) != 1) return false;
    return EVP_DigestVerifyInit_ex(ctx.get(), nullptr, nullptr, nullptr, nullptr, key.get(), nullptr) == 1 &&
           EVP_DigestVerify(ctx.get(), signature.data(), length, msg, challenge.size()) == 1;
}
}
