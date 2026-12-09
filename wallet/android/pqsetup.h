#pragma once
#include <QObject>
#include <QUrl>
#include <QSettings>

class PqSetup final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool unlocked READ unlocked NOTIFY changed)
    Q_PROPERTY(bool waitingForPicker READ waitingForPicker NOTIFY changed)
    Q_PROPERTY(QString owner READ owner NOTIFY changed)
    Q_PROPERTY(int backupState READ backupState NOTIFY changed)
    Q_PROPERTY(bool verifiedThisSession READ hasCurrentProof NOTIFY changed)
    Q_PROPERTY(bool newWalletPending READ newWalletPending NOTIFY changed)
    Q_PROPERTY(QString recoveryCode READ recoveryCode NOTIFY changed)
    Q_PROPERTY(int stage READ stage NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    enum Stage { Choose, RecordCode, VerifyFile, Verified };
    enum BackupState { Hidden=-1, Missing=0, Saved=1, Confirmed=2, StorageError=3 };
    int backupState() const;
    bool available() const;
    bool newWalletPending() const;
    void registerNewWallet(const QString &value);
    bool hasCurrentProof() const { return unlocked() && !verifiedOwner.isEmpty() && verifiedOwner == owner(); }
    bool unlocked() const { return !address.isEmpty() && !privacyLocked; }
    bool waitingForPicker() const { return pickerPending; }
    QString owner() const;
    QString recoveryCode() const { return code; }
    int stage() const { return currentStage; }
    QString error() const { return issue; }
    ~PqSetup() override;
    void setSession(const QString &value, bool locked);
    Q_INVOKABLE bool beginPicker();
    Q_INVOKABLE void finishPicker();
    Q_INVOKABLE void reset();
    Q_INVOKABLE void generate();
    Q_INVOKABLE bool save(const QUrl &url);
    Q_INVOKABLE void beginRestore();
    Q_INVOKABLE bool restore(const QUrl &url, const QString &recoveryCode);
    Q_INVOKABLE bool validRecoveryCode(const QString &entry) const;
signals:
    void changed();
    void walletSessionChanged();
    void newWalletOnboarding(bool prepareKey);
private:
    void clearTransient();
    bool fail(const QString &reason);
    QString settingsKey() const;
    QString pendingKey() const;
    QString onboardingKey() const;
    QString pendingOwner() const;
    QSettings settings;
    bool privacyLocked = false, pickerPending = false;
    QString address, code, issue, verifiedOwner;
    QByteArray envelope, expectedOwner;
    Stage currentStage = Choose;
};
