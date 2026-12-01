#pragma once

#include "cathnetwork.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStringList>
#include <sodium.h>

namespace cath_node {
inline constexpr auto publicKeyHex = "4216456cdaae7b61db6fbcd240b7cbca1effc9971c572603abe692dd98dd4002";
inline constexpr qint64 maximumArchiveBytes = 128 * 1024 * 1024;
struct Manifest {
    QJsonObject document;
    QString version, filename, archiveHash, binaryHash;
    qint64 bytes = 0, serial = 0;
};

inline QString sha256(const QByteArray &data)
{
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

inline bool decode(const QByteArray &envelope, const QString &platform, qint64 now,
                   qint64 minimumSerial, bool requireFresh, Manifest &out, QString &error)
{
    const auto fail = [&error](const char *text) { error = QString::fromUtf8(text); return false; };
    if (sodium_init() < 0 || envelope.size() > 65536 || envelope.isEmpty())
        return fail("Podepsaný seznam uzlů nelze ověřit.");
    const auto root = QJsonDocument::fromJson(envelope).object();
    const auto bytes = QByteArray::fromBase64(root.value("manifest").toString().toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
    const auto signature = QByteArray::fromBase64(root.value("signature").toString().toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
    const auto key = QByteArray::fromHex(publicKeyHex);
    if (bytes.isEmpty() || bytes.size() > 32768 || signature.size() != crypto_sign_BYTES
        || crypto_sign_verify_detached(reinterpret_cast<const unsigned char *>(signature.constData()),
                                       reinterpret_cast<const unsigned char *>(bytes.constData()), bytes.size(),
                                       reinterpret_cast<const unsigned char *>(key.constData())) != 0)
        return fail("Podpis vydavatele CATH uzlu není platný.");
    const auto doc = QJsonDocument::fromJson(bytes).object();
    const auto serial = doc.value("serial").toInteger(-1);
    const auto published = doc.value("published").toInteger(-1);
    const auto expires = doc.value("expires").toInteger(-1);
    if (doc.value("schema").toString() != "cath-node-updates-v1"
        || doc.value("genesis").toString() != QLatin1String(cath_mainnet::genesis)
        || !doc.value("compatible_with_existing_data").toBool()
        || serial < qMax<qint64>(2, minimumSerial) || serial > 100000000
        || published <= 0 || expires <= published || expires - published > 60 * 86400)
        return fail("Vydání uzlu není kompatibilní s touto CATH sítí nebo by snížilo verzi.");
    if (requireFresh && (published > now + 300 || expires <= now))
        return fail("Platnost podepsaného seznamu uzlů vypršela. Nainstalovaný uzel zůstává zachován.");
    if (platform != "linux-x86_64" && platform != "windows-x64")
        return fail("Pro tento systém zatím není ověřený balík uzlu.");
    const auto asset = doc.value("assets").toObject().value(platform).toObject();
    const auto version = asset.value("version").toString();
    static const QRegularExpression versionPattern(QStringLiteral("^[0-9]{1,4}\\.[0-9]{1,4}\\.[0-9]{1,4}$"));
    static const QRegularExpression hashPattern(QStringLiteral("^[0-9a-f]{64}$"));
    const auto filename = QStringLiteral("CATH-Node-%1-%2").arg(version, platform == "windows-x64"
        ? QStringLiteral("Windows-x64.zip") : QStringLiteral("linux-x86_64.tar.gz"));
    const auto size = asset.value("bytes").toInteger(-1);
    if (!versionPattern.match(version).hasMatch() || asset.value("filename").toString() != filename
        || size < 1 || size > maximumArchiveBytes
        || !hashPattern.match(asset.value("sha256").toString()).hasMatch()
        || !hashPattern.match(asset.value("binary_sha256").toString()).hasMatch())
        return fail("Balík uzlu má neplatný název, velikost nebo kontrolní součet.");
    out = {doc, version, filename, asset.value("sha256").toString(), asset.value("binary_sha256").toString(), size, serial};
    error.clear();
    return true;
}

inline bool safeArchiveListing(const QByteArray &names, const QByteArray &details, QString &topDirectory)
{
    if (names.isEmpty() || names.size() > 1024 * 1024 || details.size() > 2 * 1024 * 1024) return false;
    const auto lines = QString::fromUtf8(names).split('\n', Qt::SkipEmptyParts);
    if (lines.isEmpty() || lines.size() > 4096) return false;
    QString top;
    for (auto name : lines) {
        if (name.endsWith('\r')) name.chop(1);
        if (name.isEmpty() || name.startsWith('/') || name.contains('\\') || name.contains(':')
            || name.contains(QChar::Null) || name.size() > 1024) return false;
        const auto parts = name.split('/');
        for (const auto &part : parts) if (part == "." || part == "..") return false;
        if (top.isEmpty()) top = parts.first();
        if (parts.first() != top || top.isEmpty()) return false;
    }
    const auto entries = details.split('\n');
    int count = 0;
    for (auto line : entries) {
        if (line.endsWith('\r')) line.chop(1);
        if (line.isEmpty()) continue;
        // Both GNU tar and Windows bsdtar expose the entry type first.
        // Links, devices, FIFOs and unusual special entries are never extracted.
        if (line.front() != '-' && line.front() != 'd') return false;
        ++count;
    }
    if (count != lines.size()) return false;
    topDirectory = top;
    return true;
}
}
