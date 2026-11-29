#include "devwallet.h"
#include "vendor/amount_format.h"

#include <QClipboard>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QNetworkReply>
#include <QNetworkProxy>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUrl>
#include <array>
#include <limits>
#include <optional>
#include <utility>
#include <sodium.h>

namespace {
constexpr quint64 Atoms = 100000000;
constexpr qint64 ResponseLimit = 4 * 1024 * 1024 + 4096;
constexpr unsigned long long KdfOps = 2;
constexpr size_t KdfMemory = 64 * 1024 * 1024;

template <size_t N>
struct Secret {
    std::array<unsigned char, N> value{};
    ~Secret() { sodium_memzero(value.data(), value.size()); }
    unsigned char *data() { return value.data(); }
};

QByteArray addressChecksum(const QString &body)
{
    const QJsonArray input{QStringLiteral("CATH-dev-address-v1"), QJsonArray{DevWallet::chainId(), body}};
    return QCryptographicHash::hash(QJsonDocument(input).toJson(QJsonDocument::Compact),
                                    QCryptographicHash::Sha256).toHex().left(8);
}

QString seedAddress(const unsigned char *seed)
{
    std::array<unsigned char, crypto_sign_PUBLICKEYBYTES> publicKey{};
    Secret<crypto_sign_SECRETKEYBYTES> secretKey;
    if (crypto_sign_seed_keypair(publicKey.data(), secretKey.data(), seed) != 0)
        return {};
    constexpr char base32[] = "abcdefghijklmnopqrstuvwxyz234567";
    QByteArray encoded;
    quint32 bits = 0;
    int pending = 0;
    for (auto byte : publicKey) {
        bits = (bits << 8) | byte;
        pending += 8;
        while (pending >= 5) {
            pending -= 5;
            encoded += base32[(bits >> pending) & 31];
        }
    }
    if (pending)
        encoded += base32[(bits << (5 - pending)) & 31];
    const auto body = QString::fromLatin1(encoded);
    return QStringLiteral("ctd1") + body + QString::fromLatin1(addressChecksum(body));
}

bool derive(const QString &password, const QByteArray &salt,
            Secret<crypto_secretbox_KEYBYTES> &key)
{
    if (sodium_init() < 0 || password.size() > 256)
        return false;
    auto utf8 = password.toUtf8();
    const bool ok = crypto_pwhash(key.data(), key.value.size(), utf8.constData(), utf8.size(),
        reinterpret_cast<const unsigned char *>(salt.constData()), KdfOps, KdfMemory,
        crypto_pwhash_ALG_ARGON2ID13) == 0;
    sodium_memzero(utf8.data(), utf8.size());
    return ok;
}

QByteArray bytesFrom(const QJsonObject &object, const char *name, qsizetype size)
{
    const auto base64 = object.value(QLatin1String(name)).toString().toLatin1();
    if (base64.size() != 4 * ((size + 2) / 3))
        return {};
    const auto bytes = QByteArray::fromBase64(base64, QByteArray::AbortOnBase64DecodingErrors);
    return bytes.size() == size ? bytes : QByteArray{};
}

QString formatAtoms(qint64 value)
{
    const auto magnitude = value < 0 ? quint64(-(value + 1)) + 1 : quint64(value);
    QString result = (value < 0 ? QStringLiteral("-") : QString{}) +
                     LkctAmount::groupInteger(QString::number(magnitude / Atoms));
    if (const auto remainder = magnitude % Atoms) {
        auto fraction = QString::number(remainder).rightJustified(8, QLatin1Char('0'));
        while (fraction.endsWith(QLatin1Char('0')))
            fraction.chop(1);
        result += QLatin1Char(',') + fraction;
    }
    return result;
}

std::optional<QUrl> walletUrl(const QString &endpoint, const QString &address)
{
    auto url = QUrl(endpoint.trimmed(), QUrl::StrictMode);
    const bool loopback = url.host() == QStringLiteral("127.0.0.1") || url.host() == QStringLiteral("::1");
    const bool safeScheme = url.scheme() == QStringLiteral("https") ||
                            (url.scheme() == QStringLiteral("http") && loopback);
    if (!url.isValid() || url.host().isEmpty() || !safeScheme || !url.userInfo().isEmpty() ||
        url.hasQuery() || url.hasFragment() || url.port(1) == 0 ||
        (!url.path().isEmpty() && url.path() != QStringLiteral("/")))
        return std::nullopt;
    url.setPath(QStringLiteral("/v1/devnet/wallet/") + address);
    return url;
}
}

DevWallet::DevWallet(QString identityPath, QObject *parent)
    : QObject(parent), m_identityPath(std::move(identityPath))
{
    m_network.setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
}

QString DevWallet::chainId()
{
    return QStringLiteral("85dce6c7dd0f1a13bd23ce048c59776526bfe550f79cce498da81fffad29b7df");
}

bool DevWallet::validAddress(const QString &address)
{
    static const QRegularExpression pattern(QStringLiteral("\\Actd1[a-z2-7]{51}[aq][0-9a-f]{8}\\z"));
    return pattern.match(address).hasMatch() && address.right(8).toLatin1() == addressChecksum(address.mid(4, 52));
}

bool DevWallet::hasKey() const
{
    return QFileInfo::exists(m_identityPath);
}

QString DevWallet::createKey(const QString &password)
{
    if (password.size() < 12 || password.size() > 256)
        return tr("Zvol heslo dlouhé 12 až 256 znaků.");
    if (sodium_init() < 0 || !QDir().mkpath(QFileInfo(m_identityPath).absolutePath()))
        return tr("Úložiště klíče není dostupné.");
    QLockFile lock(m_identityPath + QStringLiteral(".lock"));
    if (!lock.tryLock() || hasKey())
        return tr("Klíč už existuje nebo se právě vytváří.");

    Secret<crypto_sign_SEEDBYTES> seed;
    randombytes_buf(seed.data(), seed.value.size());
    const auto address = seedAddress(seed.data());
    QByteArray salt(crypto_pwhash_SALTBYTES, Qt::Uninitialized);
    QByteArray nonce(crypto_secretbox_NONCEBYTES, Qt::Uninitialized);
    randombytes_buf(salt.data(), salt.size());
    randombytes_buf(nonce.data(), nonce.size());
    Secret<crypto_secretbox_KEYBYTES> key;
    if (address.isEmpty() || !derive(password, salt, key))
        return tr("Vytvoření klíče selhalo.");

    QByteArray encrypted(crypto_sign_SEEDBYTES + crypto_secretbox_MACBYTES, Qt::Uninitialized);
    if (crypto_secretbox_easy(reinterpret_cast<unsigned char *>(encrypted.data()), seed.data(),
                              seed.value.size(), reinterpret_cast<const unsigned char *>(nonce.constData()),
                              key.data()) != 0)
        return tr("Šifrování klíče selhalo.");
    const QJsonObject object{
        {"version", 1}, {"chain_id", chainId()}, {"address", address},
        {"salt", QString::fromLatin1(salt.toBase64())}, {"nonce", QString::fromLatin1(nonce.toBase64())},
        {"encrypted", QString::fromLatin1(encrypted.toBase64())}
    };
    QSaveFile saved(m_identityPath);
    const auto data = QJsonDocument(object).toJson(QJsonDocument::Compact);
    if (!saved.open(QIODevice::WriteOnly) ||
        !saved.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner) ||
        saved.write(data) != data.size() || !saved.commit())
        return tr("Zašifrovaný klíč se nepodařilo uložit.");
    m_address = address;
    emit identityChanged();
    return {};
}

QString DevWallet::unlock(const QString &password)
{
    QFile file(m_identityPath);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 2048)
        return tr("Soubor klíče není dostupný.");
    const auto object = QJsonDocument::fromJson(file.readAll()).object();
    const auto address = object["address"].toString();
    const auto salt = bytesFrom(object, "salt", crypto_pwhash_SALTBYTES);
    const auto nonce = bytesFrom(object, "nonce", crypto_secretbox_NONCEBYTES);
    const auto encrypted = bytesFrom(object, "encrypted", crypto_sign_SEEDBYTES + crypto_secretbox_MACBYTES);
    if (object["version"].toInt(-1) != 1 || object["chain_id"].toString() != chainId() ||
        !validAddress(address) || salt.isEmpty() || nonce.isEmpty() || encrypted.isEmpty())
        return tr("Soubor klíče je poškozený nebo patří jiné síti.");

    Secret<crypto_secretbox_KEYBYTES> key;
    Secret<crypto_sign_SEEDBYTES> seed;
    if (!derive(password, salt, key) ||
        crypto_secretbox_open_easy(seed.data(), reinterpret_cast<const unsigned char *>(encrypted.constData()),
                                  encrypted.size(), reinterpret_cast<const unsigned char *>(nonce.constData()),
                                  key.data()) != 0 || seedAddress(seed.data()) != address)
        return tr("Nesprávné heslo nebo poškozený klíč.");
    m_address = address;
    emit identityChanged();
    return {};
}

void DevWallet::copyAddress()
{
    if (!m_address.isEmpty())
        QGuiApplication::clipboard()->setText(m_address);
}

void DevWallet::cancel()
{
    if (auto *old = m_reply.data()) {
        m_reply.clear();
        old->abort();
    }
    m_body.clear();
    m_view.clear();
    m_error.clear();
}

void DevWallet::fail(const QString &message)
{
    m_view.clear();
    m_error = message;
    emit viewChanged();
}

bool DevWallet::accept(const QByteArray &data, const QString &expectedAddress, bool isDemo)
{
    const auto object = QJsonDocument::fromJson(data).object();
    const auto address = object["address"].toString();
    const auto confirmed = object["confirmed_atoms"].toInteger(-1);
    const auto spendable = object["spendable_atoms"].toInteger(-1);
    const auto height = object["height"].toInteger(-1);
    static const QRegularExpression idPattern(QStringLiteral("\\A[0-9a-f]{64}\\z"));
    if (object["chain_id"].toString() != chainId() || !validAddress(address) ||
        (!expectedAddress.isEmpty() && address != expectedAddress) ||
        confirmed < 0 || spendable < 0 || spendable > confirmed || height < 0 ||
        !idPattern.match(object["tip"].toString()).hasMatch() || !object["history"].isArray())
        return false;

    QVariantList history;
    const auto entries = object["history"].toArray();
    for (const auto item : entries) {
        const auto entry = item.toObject();
        const auto kind = entry["kind"].toString();
        const auto txid = entry["txid"].toString();
        const auto delta = entry["delta_atoms"].toInteger(std::numeric_limits<qint64>::min());
        const auto block = entry["height"].toInteger(-1);
        if ((kind != QStringLiteral("transfer") && kind != QStringLiteral("mining")) ||
            !idPattern.match(txid).hasMatch() || block < 1 || block > height ||
            delta == std::numeric_limits<qint64>::min() || (kind == QStringLiteral("mining") && delta <= 0))
            return false;
        if (history.size() == 60)
            continue;
        history.append(QVariantMap{{"label", kind == QStringLiteral("mining") ? tr("Odměna za těžbu") :
                                       delta >= 0 ? tr("Příchozí převod") : tr("Odchozí převod")},
                                   {"txid", txid}, {"height", QString::number(block)},
                                   {"amount", (delta > 0 ? QStringLiteral("+") : QString{}) + formatAtoms(delta)}});
    }
    m_view = {{"demo", isDemo}, {"address", address}, {"height", QString::number(height)},
              {"confirmed", formatAtoms(confirmed)}, {"spendable", formatAtoms(spendable)},
              {"history", history}, {"historyCount", entries.size()}};
    emit viewChanged();
    return true;
}

void DevWallet::demo()
{
    cancel();
    QFile file(QStringLiteral(":/qt/qml/CathWallet/assets/payment-demo.json"));
    if (!file.open(QIODevice::ReadOnly) || !accept(file.readAll(), {}, true))
        fail(tr("Snímek testovacího účtu je nedostupný."));
}

void DevWallet::refresh(const QString &endpoint, const QString &watchAddress)
{
    cancel();
    const auto address = watchAddress.trimmed().isEmpty() ? m_address : watchAddress.trimmed();
    if (!validAddress(address)) {
        fail(tr("Vytvoř, odemkni nebo zadej platnou testovací adresu CATH."));
        return;
    }
    const auto url = walletUrl(endpoint, address);
    if (!url) {
        fail(tr("Použij adresu HTTPS nebo místní HTTP na 127.0.0.1 bez další cesty."));
        return;
    }

    QNetworkRequest request(*url);
    request.setRawHeader("Accept", "application/json");
    request.setTransferTimeout(7000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    auto *reply = m_network.get(request);
    m_reply = reply;
    reply->setReadBufferSize(ResponseLimit + 1);
    connect(reply, &QNetworkReply::readyRead, this, [this, reply] {
        if (m_reply != reply)
            return;
        if (m_body.size() + reply->bytesAvailable() > ResponseLimit) {
            cancel();
            fail(tr("Odpověď uzlu je příliš velká."));
            return;
        }
        m_body += reply->readAll();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, address] {
        reply->deleteLater();
        if (m_reply != reply)
            return;
        m_reply.clear();
        if (reply->error() != QNetworkReply::NoError ||
            reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) {
            m_body.clear();
            fail(tr("Uzel neodpověděl platně. Zkontroluj připojení a adresu uzlu."));
            return;
        }
        const bool accepted = m_body.size() + reply->bytesAvailable() <= ResponseLimit &&
                              accept(m_body + reply->readAll(), address, false);
        m_body.clear();
        if (!accepted)
            fail(tr("Odpověď neodpovídá testovací síti nebo sledované adrese."));
    });
    emit viewChanged();
}
