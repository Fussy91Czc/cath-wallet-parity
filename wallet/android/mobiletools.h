#pragma once
#include <QObject>
#include <QSettings>
#include <QUrl>
#include <QTimer>
#include "backgroundprivacy.h"
class QMediaPlayer;
class QAudioOutput;
class NativeWallet;
class WalletBooks;
class MobileTools final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool android READ android CONSTANT)
    Q_PROPERTY(bool alerts READ alerts WRITE setAlerts NOTIFY changed)
    Q_PROPERTY(bool sound READ sound WRITE setSound NOTIFY changed)
    Q_PROPERTY(bool customSound READ customSound NOTIFY changed)
    Q_PROPERTY(bool bundledSound READ bundledSound NOTIFY changed)
    Q_PROPERTY(bool notificationsAllowed READ notificationsAllowed NOTIFY changed)
    Q_PROPERTY(int biometricState READ biometricState NOTIFY changed)
    Q_PROPERTY(bool enrolled READ enrolled NOTIFY changed)
    Q_PROPERTY(bool nfc READ nfc NOTIFY changed)
    Q_PROPERTY(bool locked READ locked NOTIFY changed)
    Q_PROPERTY(bool screenRedacted READ screenRedacted NOTIFY changed)
    Q_PROPERTY(bool backgroundSyncEnabled READ backgroundSyncEnabled WRITE setBackgroundSyncEnabled NOTIFY backgroundSyncChanged)
    Q_PROPERTY(bool backgroundSyncRunning READ backgroundSyncRunning NOTIFY backgroundSyncChanged)
    Q_PROPERTY(bool backgroundSyncUnavailable READ backgroundSyncUnavailable NOTIFY backgroundSyncChanged)
    Q_PROPERTY(QString status MEMBER message NOTIFY changed)
public:
    MobileTools(NativeWallet &,WalletBooks &);
    ~MobileTools() override;
    bool android() const;
    bool alerts() const;
    bool sound() const;
    bool customSound() const;
    bool bundledSound() const;
    bool notificationsAllowed() const;
    int biometricState() const;
    bool enrolled() const;
    bool nfc() const;
    bool locked() const {return curtain;}
    bool screenRedacted() const {return redacted;}
    bool backgroundSyncEnabled() const;
    bool backgroundSyncRunning() const;
    bool backgroundSyncUnavailable() const;
    void setBackgroundSyncEnabled(bool);
    void setAlerts(bool); void setSound(bool);
    Q_INVOKABLE void chooseSound(); Q_INVOKABLE void useBuiltInSound(bool cath);
    Q_INVOKABLE void testNotification(); Q_INVOKABLE void notificationSettings();
    Q_INVOKABLE void openBioSettings(); Q_INVOKABLE void cancelBioSetup();
    Q_INVOKABLE QString qrImage(const QString &address) const;
    Q_INVOKABLE void showQr(const QString &address); Q_INVOKABLE void scan();
    Q_INVOKABLE void scanFile(const QUrl &file);
    Q_INVOKABLE void setDesktopSound(const QUrl &file);
    Q_INVOKABLE void enableBio(const QString &password); Q_INVOKABLE void disableBio(const QString &password);
    Q_INVOKABLE void unlock(); Q_INVOKABLE void passwordUnlock(const QString &password);
    Q_INVOKABLE void writeCard(const QString &password,const QString &phrase);
    Q_INVOKABLE void readCard(const QString &password,const QString &phrase);
    void receive(const QString &kind,const QString &book,QString value);
signals:
    void changed(); void scanned(const QString &address); void downloadFinished(bool ok,const QString &version);
    void paymentNotice(const QString &message);
    void backgroundSyncChanged();
    void backgroundSyncStopped();
private:
    NativeWallet &wallet; WalletBooks &books; QString message,restorePassword;
    QSettings store; bool curtain=false, redacted=false; quint64 operation=0;
#ifdef Q_OS_ANDROID
    cath_android::BackgroundPrivacy backgroundPrivacy;
    QTimer privacyTimer;
#endif
    QString pendingBioBook, pendingBioPassword;
    bool pendingBioEnable = false;
    void changeBio(const QString &password, bool enable);
    void completeBioSetup();
    void report(const QString &s); void history(); void clearRestore();
#ifndef Q_OS_ANDROID
    QMediaPlayer *desktopPlayer=nullptr;
    QAudioOutput *desktopAudio=nullptr;
    void desktopNotice(const QString &message);
#endif
};
