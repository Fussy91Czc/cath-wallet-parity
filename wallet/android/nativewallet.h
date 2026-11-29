#pragma once
#include "nodebridge.h"
#include <QDir>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <functional>
#include <memory>

class NativeWallet final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool exists READ exists NOTIFY changed)
    Q_PROPERTY(bool open READ isOpen NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString address MEMBER m_address NOTIFY changed)
    Q_PROPERTY(QString balance MEMBER m_balance NOTIFY changed)
    Q_PROPERTY(QString unlocked MEMBER m_unlocked NOTIFY changed)
    Q_PROPERTY(qint64 scannedBlocks READ scannedBlocks NOTIFY syncChanged)
    Q_PROPERTY(qint64 networkBlocks MEMBER m_networkBlocks NOTIFY syncChanged)
    Q_PROPERTY(int stakingHeight READ stakingHeight CONSTANT)
    Q_PROPERTY(bool stakingReady MEMBER m_stakingReady NOTIFY changed)
    Q_PROPERTY(QVariantList stakes MEMBER m_stakes NOTIFY changed)
    Q_PROPERTY(QString syncStatus MEMBER m_syncStatus NOTIFY syncChanged)
    Q_PROPERTY(QString status MEMBER m_status NOTIFY changed)
    Q_PROPERTY(QString words READ words NOTIFY wordsChanged)
    Q_PROPERTY(QString transferId MEMBER m_lastTx NOTIFY changed)
    Q_PROPERTY(QVariantMap review READ review NOTIFY changed)
    Q_PROPERTY(bool altarAvailable READ altarAvailable CONSTANT)
    Q_PROPERTY(QString altarReceipt MEMBER m_altarReceipt NOTIFY changed)
    Q_PROPERTY(QVariantMap parishStatus MEMBER m_parishStatus NOTIFY changed)
    Q_PROPERTY(QString manaAvailable MEMBER m_manaAvailable NOTIFY changed)
    Q_PROPERTY(QString manaConfirmed MEMBER m_manaConfirmed NOTIFY changed)
    Q_PROPERTY(QString genesisMessage READ genesisMessage NOTIFY changed)
    Q_PROPERTY(QString genesisProof MEMBER m_genesisProof NOTIFY changed)
    Q_PROPERTY(QString genesisError MEMBER m_genesisError NOTIFY changed)
    Q_PROPERTY(bool genesisSigning MEMBER m_genesisSigning NOTIFY changed)
    Q_PROPERTY(bool genesisFounder READ genesisFounder NOTIFY changed)
    Q_PROPERTY(QString manaSignature MEMBER m_manaSignature NOTIFY changed)
    Q_PROPERTY(QString invoiceAddress MEMBER m_invoiceAddress NOTIFY changed)
    Q_PROPERTY(QVariantList history MEMBER m_history NOTIFY changed)
public:
    explicit NativeWallet(const QString &home, QObject *parent = nullptr);
    ~NativeWallet();
    bool exists() const;
    bool isOpen() const { return !m_address.isEmpty(); }
    bool busy() const { return m_busy || m_genesisSigning; }
    qint64 scannedBlocks() const;
    int stakingHeight() const;
    QString words() const { return m_words; }
    QVariantMap review() const;
    bool altarAvailable() const;
    Q_INVOKABLE int altarPrice(const QString &offering) const;
    Q_INVOKABLE void prepareAltar(const QString &offering);
    static QVariantList transferHistory(const QJsonObject &transfers, const QJsonArray &outputs);
    Q_INVOKABLE void access(const QString &password, const QString &restoreWords = {});
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void loadStakes();
    Q_INVOKABLE void prepareStake(const QString &amount, int days);
    Q_INVOKABLE void prepareWithdrawal(const QString &deposit, int output);
    Q_INVOKABLE void importParish(const QUrl &source);
    QString genesisMessage() const;
    Q_INVOKABLE void signGenesisAddress(const QString &password);
    bool genesisFounder() const;
    Q_INVOKABLE bool copyGenesisProof();
    Q_INVOKABLE bool saveGenesisProof(const QUrl &destination) const;
    Q_INVOKABLE void signManaLogin(const QString &challenge);
    Q_INVOKABLE void prepare(const QString &recipient, const QString &amount, const QString &symbol = QString());
    Q_INVOKABLE void prepareBatch(const QString &input);
    Q_INVOKABLE void makeInvoice(const QString &symbol);
    Q_INVOKABLE void clearInvoice();
    Q_INVOKABLE void copyInvoice();
    Q_INVOKABLE void send();
    Q_INVOKABLE void cancelReview();
    Q_INVOKABLE void reveal(const QString &password);
    Q_INVOKABLE void revealPersonal(const QString &password);
    Q_INVOKABLE void hideWords();
    Q_INVOKABLE void lock();
    Q_INVOKABLE void copyAddress();
signals:
    void changed();
    void syncChanged();
    void wordsChanged();
private:
    friend class WalletBooks;
    friend class NativeProof;
    void changeDirectory(const QString &home);
    bool matchesPassword(const QString &password) const;
    void showWords(const QString &password, bool personal);
    using Result = std::function<void(QJsonObject)>;
    using OnError = std::function<void()>;
    void call(const QString &, const QJsonObject &, Result, OnError onError = {});
    void start(std::function<void()> ready);
    void fail(const QString &text);
    void identity();
    void pollSync();
    bool stakingSynchronized() const;
    void prepareStakingTransaction(const QString &method, const QJsonObject &params, QJsonObject details);
    void balances();
    void finishSync(bool loaded);
    void validateBatch(const QJsonArray &destinations, const QJsonArray &recipients, qint64 total, qsizetype index);
    void prepareTransfer(const QJsonArray &destinations, qint64 total, QJsonObject details);
    void preparePayment(const QString &recipient, qint64 amount, const QString &symbol, const QString &offering);
    void prepareTransfer(const QString &target, const QString &displayAddress, qint64 amount, const QString &symbol,
                         const QString &offering);
    QString m_invoiceAddress;
    quint64 invoiceRevision = 0;
    void manaBalances(const QJsonObject &transfers);
    void finish(const QString &message);
    void accepted();
    void recoverRelay();
    QString engine() const;
    QDir dir;
    NodeBridge bridge;
    QNetworkAccessManager local;
    QProcess process;
    QTimer secretTimer;
    QTimer syncTimer;
    qint64 m_walletBlocks = -1, m_networkBlocks = -1, m_balanceBlocks = -1;
    bool m_syncRequest = false, m_forceBalance = false;
    QString m_syncStatus;
    std::unique_ptr<QTemporaryDir> session;
    quint16 rpcPort = 0;
    QString loginUser, loginPassword;
    QByteArray sessionKey, verifier;
    QString m_address, m_balance, m_unlocked, m_status, m_words, m_lastTx;
    QString m_altarReceipt;
    QString m_genesisProof, m_genesisError;
    bool m_genesisSigning = false;
    QString m_manaAvailable, m_manaConfirmed, m_manaSignature;
    QVariantMap m_parishStatus;
    QJsonObject pending;
    QVariantList m_history, m_stakes;
    bool m_stakingReady = false;
    bool m_busy = false, committed = false;
    quint64 epoch = 0, secretEpoch = 0;
};
