#pragma once
#include <QObject>
#include <QSettings>
class NativeWallet;
class WalletBooks;
class MobileTools final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool android READ android CONSTANT)
    Q_PROPERTY(bool alerts READ alerts WRITE setAlerts NOTIFY changed)
    Q_PROPERTY(bool sound READ sound WRITE setSound NOTIFY changed)
    Q_PROPERTY(bool customSound READ customSound NOTIFY changed)
    Q_PROPERTY(bool biometrics READ biometrics NOTIFY changed)
    Q_PROPERTY(bool enrolled READ enrolled NOTIFY changed)
    Q_PROPERTY(bool nfc READ nfc NOTIFY changed)
    Q_PROPERTY(bool locked READ locked NOTIFY changed)
    Q_PROPERTY(QString status MEMBER message NOTIFY changed)
public:
    MobileTools(NativeWallet &,WalletBooks &);
    ~MobileTools() override;
    bool android() const;
    bool alerts() const;
    bool sound() const;
    bool customSound() const;
    bool biometrics() const;
    bool enrolled() const;
    bool nfc() const;
    bool locked() const {return curtain;}
    void setAlerts(bool); void setSound(bool);
    Q_INVOKABLE void chooseSound(); Q_INVOKABLE void defaultSound();
    Q_INVOKABLE void showQr(const QString &address); Q_INVOKABLE void scan();
    Q_INVOKABLE void enableBio(const QString &password); Q_INVOKABLE void disableBio(const QString &password);
    Q_INVOKABLE void unlock(); Q_INVOKABLE void passwordUnlock(const QString &password);
    Q_INVOKABLE void writeCard(const QString &password,const QString &phrase);
    Q_INVOKABLE void readCard(const QString &password,const QString &phrase);
    void receive(const QString &kind,const QString &book,QString value);
signals:
    void changed(); void scanned(const QString &address); void downloadFinished(bool ok,const QString &version);
private:
    NativeWallet &wallet; WalletBooks &books; QString message,restorePassword;
    QSettings store; bool curtain=false; quint64 operation=0;
    void report(const QString &s); void history(); void clearRestore();
};
