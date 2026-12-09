#include "pqsetup.h"
#include "pqenvelope.h"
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
using cath_pq_envelope::erase;
using cath_pq_envelope::formatCode;
using cath_pq_envelope::magic;
using cath_pq_envelope::maximum;
using cath_pq_envelope::pass;
using cath_pq_envelope::tag;
bool validOwner(const QString &value) {
    return value.size()==64 && value!=QString(64,u'0') &&
           QByteArray::fromHex(value.toLatin1()).toHex()==value.toLatin1();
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
    // The privacy curtain is not a new native-wallet session. No signing
    // is permitted while locked; preserve the verified public fingerprint
    // for the same open wallet so an Android activity transition cannot
    // demand another recovery. Closing/switching still revokes the proof.
    if (changedWallet) verifiedOwner.clear();
    address = value;
    privacyLocked = locked;
    if (changedWallet) {
        reset();
        emit walletSessionChanged();
        if (newWalletPending() && available()) emit newWalletOnboarding(false);
        return;
    }
    // A user may leave the app to copy the separate recovery code.
    // Preserve only the nonsecret file-selection/verification stage for
    // this same open wallet. The QML clears any entered code while locked.
    if (!pickerPending && currentStage!=VerifyFile && currentStage!=Verified) {
        reset();
        return;
    }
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
QString PqSetup::onboardingKey() const {
    return "security/pqNewWalletOnboarding/v1/" + QString::fromLatin1(QCryptographicHash::hash(address.toUtf8(),QCryptographicHash::Sha256).toHex());
}
bool PqSetup::newWalletPending() const {
    return unlocked() && settings.value(onboardingKey()).toBool() && backupState()!=Confirmed;
}
void PqSetup::registerNewWallet(const QString &value) {
    if (!unlocked() || value!=address) return;
    settings.sync();
    if (settings.status()!=QSettings::NoError) {fail("persist");return;}
    // New wallet can only receive the onboarding marker when it has no
    // pending/confirmed PQ identity. No recovery of existing keys is reset.
    if (backupState()!=Missing || settings.value(onboardingKey()).toBool()) return;
    settings.setValue(onboardingKey(),true);
    settings.sync();
    if (settings.status()!=QSettings::NoError || !settings.value(onboardingKey()).toBool()) {fail("persist");return;}
    emit changed();
    if (available()) emit newWalletOnboarding(true);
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
bool PqSetup::validRecoveryCode(const QString &entry) const {
    if (!unlocked() || sodium_init()<0) return false;
    auto decoded=cath_pq_envelope::decodeCode(entry);
    const bool valid=decoded.size()==32;
    erase(decoded);
    return valid;
}
bool PqSetup::restore(const QUrl &url, const QString &entry) {
    if (!unlocked() || !available() || currentStage != VerifyFile || backupState()==StorageError) return false;
#ifdef CATH_WALLET_PQ_SETUP_AVAILABLE
    if (!validRecoveryCode(entry)) return fail("code-format");
    QByteArray identity;
    const auto data = readEnvelope(url);
    if (data.isEmpty()) return fail("file-read");
    if (data.size()<=magic.size()+96 || data.size()>maximum || !data.startsWith(magic))
        return fail("file-format");
    const auto registeredOwner = owner().toLatin1();
    bool mismatch=false;
    const bool verified = cath_pq_envelope::authenticated(data, entry,
        [&](QByteArrayView der, QByteArrayView storedOwner, QByteArrayView hashed, QByteArrayView password) {
            identity = storedOwner.toByteArray();
            mismatch=(!expectedOwner.isEmpty() && identity!=expectedOwner) ||
                     (!registeredOwner.isEmpty() && identity.toHex()!=registeredOwner) ||
                     (!pendingOwner().isEmpty() && identity.toHex()!=pendingOwner().toLatin1());
            return !mismatch && cath_pq_setup::verifyIdentity(der, storedOwner, hashed, password);
        });
    if (!verified) return fail(mismatch ? "identity-mismatch" : "restore");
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
    // Matching pending and confirmed records are safe across crashes.
    settings.remove(pendingKey());
    settings.sync();
    if(backupState()!=Confirmed)return fail("persist");
    verifiedOwner = restored; // Only a live authenticated recovery can grant signing proof.

    clearTransient(); currentStage = Verified; emit changed(); return true;
#else
    return false;
#endif
}
