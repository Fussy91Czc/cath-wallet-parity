#include "../paymentattachment.h"
#include <QCoreApplication>
#include <QDebug>
#include <sodium.h>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    bool ok = true;
    auto check = [&](bool result, const char *description) {
        if (!result) qCritical() << description;
        ok &= result;
    };
    using namespace cath_attachment;
    const auto text = QString::fromUtf8("Ahoj! Díky za pomoc.\nPlatba za prosinec 🎄");
    const auto onlyText = encode({{"text", text}});
    check(onlyText.valid && onlyText.format == EnvelopeFormat, "text envelope");
    const auto opened = decode(onlyText.data, onlyText.format);
    check(opened.valid && opened.text == text && opened.audio.isEmpty(), "Unicode text roundtrip");
    check(validText(QString(4096, u'x')), "4096 ASCII bytes should fit");
    check(!validText(QString(4097, u'x')), "4097 ASCII bytes should fail");
    check(validText(QString(2048, QChar(0x017e))), "4096 UTF-8 bytes should fit");
    check(!validText(QString(2049, QChar(0x017e))), "UTF-8 byte limit must not count characters");
    check(!validText(QStringLiteral(" \n\t ")), "blank message");
    check(!validText(QStringLiteral("hello") + QChar(0) + QStringLiteral("world")), "NUL message");
    check(!validText(QString(QChar(0xd800))), "unpaired surrogate");
    check(!encode({}).valid, "empty draft");
    check(!encode({{"text", text}, {"format", "ogg"}, {"data", "!!!"}}).valid, "invalid base64 media");

    QByteArray ogg(256, 'x'); ogg.replace(0, 4, "OggS");
    const QJsonObject audio{{"format", "ogg"}, {"data", QString::fromLatin1(ogg.toBase64())}};
    const auto legacy = encode(audio);
    check(legacy.valid && legacy.format == "ogg" && legacy.data == ogg, "legacy audio byte identity");
    const auto oldDecoded = decode(legacy.data, legacy.format);
    check(oldDecoded.valid && oldDecoded.text.isEmpty() && oldDecoded.audio == ogg, "legacy playback compatibility");
    auto both = audio; both.insert("text", text);
    const auto composite = encode(both);
    const auto compositeDecoded = decode(composite.data, composite.format);
    check(compositeDecoded.valid && compositeDecoded.text == text && compositeDecoded.audio == ogg &&
          compositeDecoded.audioFormat == "ogg", "combined text and audio");

    // A real MPEG-1 Layer III frame layout, 256 kbps at 48 kHz, under 30 seconds.
    QByteArray frame(768, '\0');
    frame[0] = char(0xff); frame[1] = char(0xfb); frame[2] = char(0xd4);
    const auto mp3 = frame.repeated(666); // 511488 bytes, <512000 media limit
    const auto largest = encode({{"text", QString(4096, u'"')}, {"format", "mp3"},
                                 {"data", QString::fromLatin1(mp3.toBase64())}});
    check(largest.valid && largest.data.size() <= MaxEnvelopeBytes, "maximum MP3 and escaped text fit");
    check(decode(largest.data, largest.format).audio == mp3, "maximum MP3 roundtrip");
    check(!validCiphertextSize(SealBytes + MaxEnvelopeBytes + 1, EnvelopeFormat), "ciphertext cap");
    check(!validCiphertextSize(51, "ogg"), "legacy minimum remains strict");
    check(validCiphertextSize(onlyText.data.size() + SealBytes, EnvelopeFormat), "short text ciphertext allowed");
    check(!validCiphertextSize(100, "unknown"), "unknown format");

    for (const auto &bad : {
             QByteArray("{\"version\":2,\"text\":\"hello\"}"),
             QByteArray("{\"version\":1.5,\"text\":\"hello\"}"),
             QByteArray("{\"version\":1,\"text\":42}"),
             QByteArray("{\"version\":1,\"text\":\"hello\",\"html\":\"x\"}"),
             QByteArray("{\"version\":1,\"text\":\"hello\",\"audio\":{}}"),
             QByteArray("[1,2,3]"), onlyText.data.chopped(1),
             QByteArray("{\"version\":1,\"text\":\"") + char(0xff) + QByteArray("\"}")}) {
        check(!decode(bad, EnvelopeFormat).valid, "malformed or unsupported envelope accepted");
    }

    check(sodium_init() >= 0, "libsodium initialization");
    unsigned char receiverPk[crypto_box_PUBLICKEYBYTES], receiverSk[crypto_box_SECRETKEYBYTES];
    unsigned char senderPk[crypto_box_PUBLICKEYBYTES], senderSk[crypto_box_SECRETKEYBYTES];
    crypto_box_keypair(receiverPk, receiverSk);
    crypto_box_keypair(senderPk, senderSk);
    QByteArray cipher(composite.data.size() + crypto_box_SEALBYTES, Qt::Uninitialized);
    check(crypto_box_seal(reinterpret_cast<unsigned char *>(cipher.data()),
                         reinterpret_cast<const unsigned char *>(composite.data.constData()),
                         composite.data.size(), receiverPk) == 0, "sealed encryption");
    QByteArray clear(composite.data.size(), Qt::Uninitialized);
    auto decrypt = [&](const unsigned char *pk, const unsigned char *sk) {
        return crypto_box_seal_open(reinterpret_cast<unsigned char *>(clear.data()),
                                    reinterpret_cast<const unsigned char *>(cipher.constData()),
                                    cipher.size(), pk, sk);
    };
    check(decrypt(senderPk, senderSk) != 0, "wrong wallet must not decrypt recipient copy");
    check(decrypt(receiverPk, receiverSk) == 0 && decode(clear, EnvelopeFormat).text == text,
          "recipient decrypts original message");
    cipher[cipher.size() / 2] ^= 1;
    check(decrypt(receiverPk, receiverSk) != 0, "tampered ciphertext rejected");
    sodium_memzero(receiverSk, sizeof(receiverSk));
    sodium_memzero(senderSk, sizeof(senderSk));
    sodium_memzero(clear.data(), clear.size());
    if (ok) qInfo() << "Payment text, legacy audio, combined attachment, UTF-8 limits, malformed payloads, encryption and tampering passed";
    return ok ? 0 : 1;
}
