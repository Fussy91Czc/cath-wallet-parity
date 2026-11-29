#pragma once
#include "nativewallet.h"
#include <QJsonArray>
#include <QUrl>

class WalletBooks final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QString activeId READ activeId NOTIFY changed)
    Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)
public:
    WalletBooks(const QString &home, NativeWallet &wallet, QObject *parent = nullptr);
    ~WalletBooks() override;
    bool busy() const { return bool(job); }
    QString status() const { return notice; }
    QString activeId() const { return active; }
    QVariantList entries() const { return books.toVariantList(); }
    Q_INVOKABLE void add(const QString &mode, const QString &password, const QString &words, const QUrl &backup);
    Q_INVOKABLE void select(const QString &id);
signals:
    void changed();
    void switching();
    void added();
private:
    struct Job;
    QDir root;
    NativeWallet &wallet;
    QString active = "original", notice;
    QJsonArray books;
    QByteArray indexBytes;
    bool indexValid = true;
    std::unique_ptr<Job> job;
    QString folder(const QString &id) const;
    bool saveIndex(const QJsonArray &list,const QString &id);
    void run();
    void readAddress();
    void personalise();
    void verifyKey();
    void commit();
    void reject(const QString &message);
    void statusOnly(const QString &message);
    using Result = std::function<void(QJsonObject)>;
    void rpc(const QString &method,const QJsonObject &args,Result next);
};
