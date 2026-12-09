#include "pqpaymentv6.h"
#include "pqbackup.h"
#include "pqenvelope.h"
#include "cathnetwork.h"

#include <QCryptographicHash>
#include <QtEndian>
#include <openssl/core_names.h>
#include <openssl/evp.h>
#include <memory>

namespace cath_pq_payment {
namespace {
constexpr qsizetype publicSize = 1952, signatureSize = 3309, witnessSize = publicSize + signatureSize;
const QByteArray genesis = QByteArray::fromHex(cath_mainnet::genesis);
const QByteArray zero(32, 0);
using Context = std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)>;

const unsigned char *bytes(QByteArrayView v)
{
    return reinterpret_cast<const unsigned char *>(v.data());
}

bool valid(const Review &r)
{
    if (r.genesis != genesis || r.prevTx.size() != 32 || r.prevTx == zero ||
        r.owner.size() != 32 || r.owner == zero || r.recipient.size() != 32 ||
        r.recipient == zero || r.recipient == r.owner || !r.fee || !r.recipientAmount ||
        !r.changeAmount || r.recipientAmount > r.inputAmount) return false;
    const quint64 remaining = r.inputAmount - r.recipientAmount;
    return r.fee <= remaining && remaining - r.fee == r.changeAmount;
}

template<typename UInt>
QByteArray little(UInt n)
{
    n = qToLittleEndian(n);
    return QByteArray(reinterpret_cast<const char *>(&n), sizeof(n));
}

QByteArray varint(quint64 n)
{
    QByteArray result;
    while (n >= 128) {
        result.append(char((n & 127) | 128));
        n >>= 7;
    }
    result.append(char(n));
    return result;
}

QByteArray statement(const Review &r)
{
    return QByteArray(cath_mainnet::pq_change_domain) + r.genesis + char(1) + r.prevTx + little(r.prevIndex) +
           r.owner + little(r.inputAmount) + r.recipient + little(r.recipientAmount) +
           r.owner + little(r.changeAmount) + little(r.fee);
}

QByteArray prefix(const Review &r)
{
    return QByteArray::fromHex("0600") + varint(r.fee) + QByteArray::fromHex("0100") +
           r.prevTx + varint(r.prevIndex) + varint(witnessSize);
}

QByteArray suffix(const Review &r)
{
    return QByteArray(1, 2) + varint(r.recipientAmount) + char(1) + r.recipient +
           varint(r.changeAmount) + char(1) + r.owner + QByteArray(2, 0);
}

QByteArray transactionId(QByteArrayView wire)
{
    // Native v6 tx prefix includes empty extra. The final byte is Null RingCT's base.
    const auto keccak = [](QByteArrayView data) {
        return QCryptographicHash::hash(data, QCryptographicHash::Keccak_256);
    };
    return keccak(keccak(wire.chopped(1)) + keccak(wire.last(1)) + zero);
}
}

quint64 serializedWeight(const Review &r)
{
    return valid(r) ? quint64(prefix(r).size()+witnessSize+suffix(r).size()) : 0;
}

bool verify(const Review &r, const Signed &s)
{
    if (!valid(r) || s.txid.size() != 32) return false;
    const auto head = prefix(r);
    const auto tail = suffix(r);
    const QByteArrayView wire(s.wire);
    if (wire.size() != head.size()+witnessSize+tail.size() || !wire.startsWith(head) ||
        !wire.endsWith(tail) || transactionId(wire) != s.txid) return false;
    const auto pub = wire.sliced(head.size(), publicSize);
    if (QCryptographicHash::hash(pub, QCryptographicHash::Sha3_256) != r.owner) return false;
    const auto signature = wire.sliced(head.size()+publicSize, signatureSize);
    cath_pq_backup::Key key(EVP_PKEY_new_raw_public_key_ex(nullptr, "ML-DSA-65", nullptr,
                                         bytes(pub), size_t(pub.size())), EVP_PKEY_free);
    Context verifier(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    const auto message = statement(r);
    return key && verifier && EVP_DigestVerifyInit_ex(verifier.get(), nullptr, nullptr,
                                nullptr, nullptr, key.get(), nullptr) == 1 &&
           EVP_DigestVerify(verifier.get(), bytes(signature), size_t(signature.size()),
                            bytes(message), size_t(message.size())) == 1;
}

std::optional<Signed> signEnvelope(QByteArrayView envelope, const QString &code, const Review &r)
{
    if (!valid(r)) return std::nullopt;
    Signed result;
    const bool signedAndVerified = cath_pq_envelope::authenticated(envelope, code,
        [&](QByteArrayView der, QByteArrayView owner, QByteArrayView digest, QByteArrayView password) {
            if (owner != r.owner) return false;
            auto key = cath_pq_backup::restore(der, {r.owner, digest.toByteArray()}, password);
            if (!key) return false;
            QByteArray witness(witnessSize, Qt::Uninitialized);
            auto *out = reinterpret_cast<unsigned char *>(witness.data());
            size_t pk = 0, sig = signatureSize;
            Context signer(EVP_MD_CTX_new(), EVP_MD_CTX_free);
            const auto message = statement(r);
            if (!signer || EVP_PKEY_get_octet_string_param(key.get(), OSSL_PKEY_PARAM_PUB_KEY,
                                  out, publicSize, &pk) != 1 || pk != publicSize ||
                EVP_DigestSignInit_ex(signer.get(), nullptr, nullptr, nullptr, nullptr, key.get(), nullptr) != 1 ||
                EVP_DigestSign(signer.get(), out+pk, &sig, bytes(message), size_t(message.size())) != 1 ||
                sig != signatureSize) return false;
            result.wire = prefix(r) + witness + suffix(r);
            result.txid = transactionId(result.wire);
            return verify(r, result);
        });
    if (!signedAndVerified) return std::nullopt;
    return result;
}
}
