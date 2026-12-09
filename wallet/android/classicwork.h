#pragma once
#include "classicalgorithm.h"
#include <QByteArray>
#include <QJsonArray>
#include <QtEndian>
#include <array>
#include <cmath>
#include <sodium.h>
#include <cstring>
// The Android distribution already carries this libcrypto. Its baseline ARM64
// build detects the SHA2 instruction set at runtime. Portable builds use sodium.
#ifdef CATH_CLASSIC_OPENSSL_SHA256
#define OPENSSL_SUPPRESS_DEPRECATED
#include <openssl/sha.h>
#endif

namespace cath_classic {

struct Work {
    QByteArray header, target;
    QString id, extra, time;
};

inline bool hexField(const QString &s, int digits = -1) {
    if (s.size() % 2 || (digits >= 0 && s.size() != digits)) return false;
    for (const QChar c : s) {
        const ushort u = c.unicode();
        if (!(u >= '0' && u <= '9') && !(u >= 'a' && u <= 'f') && !(u >= 'A' && u <= 'F')) return false;
    }
    return true;
}
inline void hash256d(const unsigned char *data, size_t size, unsigned char *result) {
    unsigned char first[crypto_hash_sha256_BYTES];
    crypto_hash_sha256(first, data, size);
    crypto_hash_sha256(result, first, sizeof first);
}
// A classic job has one fixed first 64-byte SHA-256 block. Only the nonce
// changes, at offset 76. Keep all work on the worker stack; never allocate a cache.
class Sha256dWork {
public:
    bool prepare(const QByteArray &header) {
        if (header.size() != 80) { ready = false; return false; }
        const auto *bytes = reinterpret_cast<const unsigned char *>(header.constData());
        std::memcpy(tail.data(), bytes + 64, tail.size());
#ifdef CATH_CLASSIC_OPENSSL_SHA256
        ready = SHA256_Init(&prefix) == 1 && SHA256_Update(&prefix, bytes, 64) == 1;
#else
        ready = crypto_hash_sha256_init(&prefix) == 0 &&
                crypto_hash_sha256_update(&prefix, bytes, 64) == 0;
#endif
        return ready;
    }
    bool hash(quint32 nonce, unsigned char *result) {
        if (!ready) return false;
        qToLittleEndian(nonce, tail.data() + 12);
        unsigned char first[32];
        auto state = prefix;
#ifdef CATH_CLASSIC_OPENSSL_SHA256
        if (SHA256_Update(&state, tail.data(), tail.size()) != 1 ||
            SHA256_Final(first, &state) != 1 || SHA256_Init(&state) != 1 ||
            SHA256_Update(&state, first, sizeof first) != 1 ||
            SHA256_Final(result, &state) != 1) return false;
#else
        if (crypto_hash_sha256_update(&state, tail.data(), tail.size()) != 0 ||
            crypto_hash_sha256_final(&state, first) != 0 ||
            crypto_hash_sha256(result, first, sizeof first) != 0) return false;
#endif
        return true;
    }
private:
#ifdef CATH_CLASSIC_OPENSSL_SHA256
    SHA256_CTX prefix{};
#else
    crypto_hash_sha256_state prefix{};
#endif
    std::array<unsigned char, 16> tail{};
    bool ready = false;
};
inline QByteArray merkleHash(const QByteArray &input) {
    QByteArray out(32, Qt::Uninitialized);
    hash256d(reinterpret_cast<const unsigned char *>(input.constData()), size_t(input.size()),
             reinterpret_cast<unsigned char *>(out.data()));
    return out;
}
// Stratum difficulty one is 65536 times larger for Scrypt. Store targets most-significant byte first.
inline QByteArray shareTarget(Algorithm algo, double difficulty) {
    if (!std::isfinite(difficulty) || difficulty <= 0) return {};
    long double value = std::ldexp(65535.0L, algo == Algorithm::Scrypt ? 224 : 208) / difficulty;
    if (value >= std::ldexp(1.0L,256)) return QByteArray(32,char(255));
    if (value < 1) return {};
    QByteArray target(32, char(0));
    for (int i=0;i<32;++i) {
        const int shift=8*(31-i);
        const auto digit=static_cast<unsigned int>(std::ldexp(value,-shift));
        target[i]=char(digit);
        value -= std::ldexp(static_cast<long double>(digit),shift);
    }
    return target;
}
inline bool makeWork(const QJsonArray &p, const QByteArray &extra1, const QByteArray &extra2,
                     const QByteArray &target, Work &work) {
    if (p.size()!=9 || !p[0].isString() || p[0].toString().isEmpty() || p[0].toString().size()>128 ||
        !hexField(p[1].toString(),64) || !p[2].isString() || !p[3].isString() ||
        !hexField(p[2].toString()) || !hexField(p[3].toString()) || !p[4].isArray() ||
        p[4].toArray().size()>32 || !hexField(p[5].toString(),8) || !hexField(p[6].toString(),8) ||
        !hexField(p[7].toString(),8) || target.size()!=32 || extra1.isEmpty() || extra2.isEmpty()) return false;
    auto bin=[](const QJsonValue &v){return QByteArray::fromHex(v.toString().toLatin1());};
    auto merkle=merkleHash(bin(p[2])+extra1+extra2+bin(p[3]));
    for (const auto &branch:p[4].toArray()) {
        if (!hexField(branch.toString(),64)) return false;
        merkle=merkleHash(merkle+bin(branch));
    }
    QByteArray header(80,char(0));
    auto word=[&](int at,const QJsonValue &v){qToLittleEndian(v.toString().toUInt(nullptr,16),header.data()+at);};
    word(0,p[5]);
    const auto parent=bin(p[1]);
    for (int i=0;i<32;i+=4)
        for (int j=0;j<4;++j) header[4+i+j]=parent[i+3-j];
    header.replace(36,32,merkle);
    word(68,p[7]); word(72,p[6]);
    work={header,target,p[0].toString(),QString::fromLatin1(extra2.toHex()),p[7].toString()};
    return true;
}
inline bool meetsTarget(const unsigned char *hash, const QByteArray &target) {
    for (int i=0;i<32;++i) {
        const auto b=static_cast<unsigned char>(target[i]);
        if (hash[31-i]!=b) return hash[31-i]<b;
    }
    return true;
}
inline bool hash(Algorithm algo,const QByteArray &header,unsigned char *out) {
    const auto *data=reinterpret_cast<const unsigned char*>(header.constData());
    if (algo==Algorithm::Sha256d) {hash256d(data,80,out);return true;}
    return crypto_pwhash_scryptsalsa208sha256_ll(data,80,data,80,1024,1,1,out,32)==0;
}
}
