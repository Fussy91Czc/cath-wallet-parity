#include "pqsetup.h"
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QLockFile>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <algorithm>
#include <sodium.h>
#include <optional>
#ifdef CATH_WALLET_PQ_SETUP_AVAILABLE
#include "pqsetupcrypto.h"
#ifdef Q_OS_ANDROID
#include "pqbackupandroidio.h"
#endif
#endif

namespace {
const QByteArray magic("CATH-PQB\x01");
constexpr qsizetype maximum = 17 * 1024;
bool validOwner(const QString &value) {
    return value.size()==64 && value!=QString(64,u'0') &&
           QByteArray::fromHex(value.toLatin1()).toHex()==value.toLatin1();
}
void erase(QByteArray &value) {
    if (!value.isEmpty()) sodium_memzero(value.data(), value.size());
    value.clear();
}
void erase(QString &value) {
    if (!value.isEmpty()) sodium_memzero(value.data(), value.size() * sizeof(QChar));
    value.clear();
}
QByteArray mac(QByteArrayView key, QByteArrayView data) {
    Q_ASSERT(key.size() == crypto_auth_hmacsha256_KEYBYTES);
    QByteArray out(crypto_auth_hmacsha256_BYTES, Qt::Uninitialized);
    crypto_auth_hmacsha256(reinterpret_cast<unsigned char *>(out.data()),
        reinterpret_cast<const unsigned char *>(data.data()), data.size(),
        reinterpret_cast<const unsigned char *>(key.data()));
    return out;
}
QByteArray pass(QByteArrayView master) { return mac(master, "CATH-PQ-BACKUP/PKCS8-PASSWORD/v1"); }
QByteArray tag(QByteArrayView master, QByteArrayView record) {
    auto key = mac(master, "CATH-PQ-BACKUP/RECORD-MAC/v1");
    auto result = mac(key, record);
    erase(key);
    return result;
}
QString formatCode(const QByteArray &master) {
    auto checksum = mac(master, "CATH-PQ-BACKUP/CODE-CHECK/v1").left(3).toHex();
    auto hex = master.toHex();
    QString out;
    for (int i = 0; i < hex.size(); i += 8) {
        out += QString::fromLatin1(hex.constData()+i, 8);
        out += '-';
    }
    out += QString::fromLatin1(checksum);
    erase(hex);
    return out;
}
QByteArray decodeCode(const QString &value) {
    if (value.size() > 150) return {};
    auto compact = value.trimmed().toLower().toLatin1();
    compact.replace("-", ""); compact.replace(" ", "");
    if (compact.size() != 70) { erase(compact); return {}; }
    auto raw = QByteArray::fromHex(QByteArrayView(compact).first(64).toByteArray());
    const bool ok = raw.size() == 32 && std::all_of(compact.cbegin(),compact.cend(),[](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    }) && mac(raw, "CATH-PQ-BACKUP/CODE-CHECK/v1").left(3).toHex() == QByteArrayView(compact).last(6);
    erase(compact);
    if (!ok) erase(raw);
    return raw;
}
bool writeEnvelope(const QUrl &url, const QByteArray &data) {
#if defined(Q_OS_ANDROID) && defined(CATH_WALLET_PQ_SETUP_AVAILABLE)
    if (url.scheme() == "content") return cath_pq_backup::exportAndroidNewDocument(url, data);
#endif
    if (!url.isLocalFile()) return false;
    const auto path = url.toLocalFile();
    QTemporaryFile tmp(QFileInfo(path).absolutePath()+"/.cath-pq-XXXXXX");
    if (!tmp.open() || tmp.write(data) != data.size() || !tmp.flush() || !tmp.seek(0) ||
        tmp.read(maximum+1) != data || tmp.error() != QFileDevice::NoError || !tmp.rename(path)) return false;
    tmp.setAutoRemove(false);
    return true;
}
QByteArray readEnvelope(const QUrl &url) {
#if defined(Q_OS_ANDROID) && defined(CATH_WALLET_PQ_SETUP_AVAILABLE)
    if (url.scheme() == "content") return cath_pq_backup::readAndroidDocument(url, maximum).value_or(QByteArray());
#endif
    if (!url.isLocalFile()) return {};
    QFile file(url.toLocalFile());
    if (!file.open(QIODevice::ReadOnly)) return {};
    auto data = file.read(maximum+1);
    return data.size() <= maximum && file.atEnd() && file.error() == QFileDevice::NoError ? data : QByteArray();
}
}

PqSetup::~PqSetup() { clearTransient(); }
bool PqSetup::available() const {
#ifdef CATH_WALLET_PQ_SETUP_AVAILABLE
    return sodium_init() >= 0 && cath_pq_setup::cryptoAvailable();
#else
    return false;
#endif
}
void PqSetup::clearTransient() { pickerPending = false; erase(code); envelope.clear(); expectedOwner.clear(); issue.clear(); }
void PqSetup::reset() {
    clearTransient();
    settings.sync();
    currentStage = backupState()==Saved ? VerifyFile : Choose;
    if(currentStage==VerifyFile)expectedOwner=QByteArray::fromHex(pendingOwner().toLatin1());
    emit changed();
}
void PqSetup::setSession(const QString &value, bool locked) {
    if (address == value && privacyLocked == locked) return;
    const bool changedWallet = address != value;
    address = value;
    privacyLocked = locked;
    if (changedWallet || !pickerPending) { reset(); return; }
    if (locked) erase(code);
    emit changed();
}
bool PqSetup::beginPicker() {
    if (!unlocked() || (currentStage != RecordCode && currentStage != VerifyFile)) return false;
    pickerPending = true;
    emit changed();
    return true;
}
void PqSetup::finishPicker() {
    if (pickerPending) { pickerPending = false; emit changed(); }
}
QString PqSetup::settingsKey() const {
    return "security/pqSetupOwner/v1/" + QString::fromLatin1(QCryptographicHash::hash(address.toUtf8(), QCryptographicHash::Sha256).toHex());
}
QString PqSetup::pendingKey() const {
    // Separate from the verified owner. A successful export is NOT a
    // successful recovery. The marker contains only a public commitment.
    return "security/pqSetupSavedOwner/v1/" + QString::fromLatin1(QCryptographicHash::hash(address.toUtf8(), QCryptographicHash::Sha256).toHex());
}
QString PqSetup::pendingOwner() const {
    return unlocked() ? settings.value(pendingKey()).toString() : QString{};
}
int PqSetup::backupState() const {
    if(!unlocked())return Hidden;
    const auto verified=settings.value(settingsKey()).toString();
    const auto pending=pendingOwner();
    if(settings.status()!=QSettings::NoError ||
       (!verified.isEmpty()&&!validOwner(verified)) ||
       (!pending.isEmpty()&&!validOwner(pending)) ||
       (!verified.isEmpty()&&!pending.isEmpty()&&verified!=pending))
        return StorageError;
    if(validOwner(verified))return Confirmed;
    if(validOwner(pending))return Saved;
    return Missing;
}
QString PqSetup::owner() const {
    return backupState()==Confirmed ? settings.value(settingsKey()).toString() : QString{};
}
bool PqSetup::fail(const QString &reason) { issue = reason; emit changed(); return false; }
void PqSetup::generate() {
    if (!unlocked() || !available() || currentStage != Choose || backupState()!=Missing) return;
#ifdef CATH_WALLET_PQ_SETUP_AVAILABLE
    QByteArray master(32, Qt::Uninitialized);
    randombytes_buf(master.data(), master.size());
    auto password = pass(master);
    const auto identity = cath_pq_setup::createIdentity(password);
    erase(password);
    if (!identity) { erase(master); fail("create"); return; }
    envelope = magic + identity->owner + identity->digest + identity->der;
    envelope += tag(master, envelope);
    expectedOwner = identity->owner;
    code = formatCode(master);
    erase(master);
    currentStage = RecordCode; issue.clear(); emit changed();
#endif
}
bool PqSetup::save(const QUrl &url) {
    if (!unlocked() || currentStage != RecordCode || envelope.isEmpty() || expectedOwner.size()!=32) return false;
    const auto root=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if(root.isEmpty()||!QDir().mkpath(root))return fail("persist");
    QLockFile lock(QDir(root).filePath("pq-backup-registration.lock"));
    if(!lock.tryLock(1000))return fail("persist");
    settings.sync();
    if(backupState()!=Missing)return fail("persist");
    if (!writeEnvelope(url, envelope)) return fail("save");
    // Never persist the code, encrypted file path, or key bytes.
    // The exported file is kept even if the local state write fails.
    settings.setValue(pendingKey(),QString::fromLatin1(expectedOwner.toHex()));
    settings.sync();
    erase(code); envelope.clear(); currentStage = VerifyFile;
    if(settings.status()!=QSettings::NoError ||
       pendingOwner()!=QString::fromLatin1(expectedOwner.toHex()))
        return fail("saved-persist");
    issue.clear(); emit changed(); return true;
}
void PqSetup::beginRestore() {
    if (!unlocked() || !available() || currentStage != Choose || backupState()==StorageError) return;
    const auto pending=pendingOwner();
    if(validOwner(pending))expectedOwner=QByteArray::fromHex(pending.toLatin1());
    currentStage = VerifyFile; issue.clear(); emit changed();
}
bool PqSetup::restore(const QUrl &url, const QString &entry) {
    if (!unlocked() || !available() || currentStage != VerifyFile || backupState()==StorageError) return false;
#ifdef CATH_WALLET_PQ_SETUP_AVAILABLE
    auto master = decodeCode(entry);
    if (master.size() != 32) return fail("restore");
    const auto data = readEnvelope(url);
    const bool shape = data.size() > magic.size()+96 && data.size() <= maximum && data.startsWith(magic);
    if (!shape || sodium_memcmp(tag(master, QByteArrayView(data).chopped(32)).constData(), data.constEnd()-32, 32) != 0) {
        erase(master); return fail("restore");
    }
    const auto identity = data.mid(magic.size(), 32);
    const auto hashed = data.mid(magic.size()+32, 32);
    const auto der = QByteArrayView(data).sliced(magic.size()+64).chopped(32);
    auto password = pass(master); erase(master);
    const bool matches = (expectedOwner.isEmpty() || identity == expectedOwner) &&
                         (owner().isEmpty() || identity.toHex() == owner().toLatin1()) &&
                         (pendingOwner().isEmpty() || identity.toHex() == pendingOwner().toLatin1());
    const bool verified = matches && cath_pq_setup::verifyIdentity(der, identity, hashed, password);
    erase(password);
    if (!verified) return fail("restore");
    const auto root = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (root.isEmpty() || !QDir().mkpath(root)) return fail("persist");
    QLockFile lock(QDir(root).filePath("pq-backup-registration.lock"));
    if (!lock.tryLock(1000)) return fail("persist");
    settings.sync();
    if (settings.status() != QSettings::NoError) return fail("persist");
    const auto existingOwner = settings.value(settingsKey()).toString();
    const auto pending = pendingOwner();
    const auto restored=QString::fromLatin1(identity.toHex());
    if(backupState()==StorageError ||
       (!existingOwner.isEmpty()&&existingOwner!=restored) ||
       (!pending.isEmpty()&&pending!=restored))return fail("restore");
    const auto key = settingsKey();
    settings.setValue(key, restored);
    settings.sync();
    if(settings.status()!=QSettings::NoError || settings.value(key).toString()!=restored){
        if(existingOwner.isEmpty())settings.remove(key);
        return fail("persist");
    }
    // If a crash leaves both records, matching public commitments are
    // still interpreted as verified. Never overwrite an existing owner.
    settings.remove(pendingKey());
    settings.sync();
    if(backupState()!=Confirmed)return fail("persist");
    clearTransient(); currentStage = Verified; emit changed(); return true;
#else
    return false;
#endif
}
