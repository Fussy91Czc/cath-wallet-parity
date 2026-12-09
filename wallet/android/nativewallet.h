#pragma once
#include "nodebridge.h"
#include <QDir>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>
#include <QSet>
#include <QStringList>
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
    Q_PROPERTY(bool syncReady READ syncReady NOTIFY syncChanged)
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
    Q_PROPERTY(QVariantMap recipientValidation MEMBER m_recipientValidation NOTIFY changed)
    Q_PROPERTY(QString historyReceiptWarning MEMBER m_historyReceiptWarning NOTIFY changed)
    Q_PROPERTY(QVariantList contacts MEMBER m_contacts NOTIFY contactsChanged)
    Q_PROPERTY(QString contactsStatus MEMBER m_contactsStatus NOTIFY contactsChanged)
    Q_PROPERTY(bool contactsBusy MEMBER m_contactsBusy NOTIFY contactsChanged)
    Q_PROPERTY(bool contactsSavePending MEMBER m_contactsSavePending NOTIFY contactsChanged)
    Q_PROPERTY(QStringList voiceIds READ voiceIds NOTIFY changed)
    Q_PROPERTY(bool autoVoice READ autoVoice WRITE setAutoVoice NOTIFY changed)
public:
    explicit NativeWallet(const QString &home, QObject *parent = nullptr);
    ~NativeWallet();
    bool exists() const;
    bool isOpen() const { return !m_address.isEmpty(); }
    bool busy() const { return m_busy || m_genesisSigning; }
    qint64 scannedBlocks() const;
    bool syncReady() const;
    int stakingHeight() const;
    QString words() const { return m_words; }
    QVariantMap review() const;
    bool altarAvailable() const;
    void setLocalNodeEndpoint(const QString &endpoint);
    Q_INVOKABLE int altarPrice(const QString &offering) const;
    Q_INVOKABLE void prepareAltar(const QString &offering);
    static QVariantList transferHistory(const QJsonObject &transfers, const QJsonArray &outputs, qint64 scannedBlocks = -1, const QJsonObject &receipts = {});
    Q_INVOKABLE void access(const QString &password, const QString &restoreWords = {});
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void repairHistory();
    Q_INVOKABLE void recoverGenesisMigration();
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
    Q_INVOKABLE void prepare(const QString &recipient, const QString &amount, const QString &symbol = QString(), const QString &message = QString());
    Q_INVOKABLE void prepareWithVoice(const QString &recipient, const QString &amount, const QString &symbol,
                                      const QByteArray &data, const QString &format, const QString &message = QString());
    Q_INVOKABLE void loadContacts();
    Q_INVOKABLE void saveContact(const QString &name, const QString &address, int index = -1);
    Q_INVOKABLE void deleteContact(int index, const QString &expectedAddress);
    Q_INVOKABLE void retryContactsStore();
    Q_INVOKABLE void checkPendingPayment();
    Q_INVOKABLE void copyTransactionId(const QString &id);
    Q_INVOKABLE void copyHistoryAddress(const QString &address);
    Q_INVOKABLE void checkRecipient(const QString &address);
    Q_INVOKABLE void registerVoice();
    Q_INVOKABLE void receiveVoice(const QString &id);
    QStringList voiceIds() const { return m_voiceIds.values(); }
    bool autoVoice() const { return m_autoVoice; }
    void setAutoVoice(bool value);
    void setVoiceAudioBusy(bool value) { m_voiceAudioBusy=value; }
    Q_INVOKABLE void retryVoice();
    Q_INVOKABLE void prepareBatch(const QString &input);
    Q_INVOKABLE void prepareGenesisMigration();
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
    void localTransactionQueued();
    void newWalletCreated(const QString &address);
    void historyLoaded();
    void contactsChanged();
    void contactSaved();
    void paymentMessageReceived(const QString &id, const QString &text);
    void changed();
    void syncChanged();
    void wordsChanged();
    void closed();
    void voiceReceived(const QByteArray &data, const QString &format);
private:
    friend class PqMigration;
    friend class PqPayment;
    friend class PqStatusBadge;
#ifdef CATH_WALLET_PQ_STAKE_SUPPORT
    friend class PqStake;
    bool m_pqStakeOperation=false;
#endif
    bool pqStakeExclusive() const;
    friend class WalletBooks;
    friend class MobileTools;
    friend class NativeProof;
    void changeDirectory(const QString &home);
    bool matchesPassword(const QString &password) const;
    void showWords(const QString &password, bool personal);
    using Result = std::function<void(QJsonObject)>;
    using OnError = std::function<void()>;
    using RpcError = std::function<void(int)>;
    void call(const QString &, const QJsonObject &, Result, OnError onError = {}, RpcError rpcError = {});
    void start(std::function<void()> ready);
    void fail(const QString &text);
    void accessInternal(const QString &password,const QString &restoreWords,const QString &newlyCreatedAddress);
    void identity(bool created=false,const QString &newlyCreatedAddress={});
    void pollSync();
    void syncAtCount(qint64 count);
    void readSyncedHeight();
    void syncFailed(const QString &message);
    bool stakingSynchronized() const;
    void prepareStakingTransaction(const QString &method, const QJsonObject &params, QJsonObject details);
    void balances();
    void readHistoryReceipts(std::function<void()> next, OnError failed);
    void mergeHistoryReceipts(const QJsonObject &transfers, std::function<void()> next);
    void saveAcceptedHistory(std::function<void()> next);
    void finishSync(bool loaded);
    void validateBatch(const QJsonArray &destinations, const QJsonArray &recipients, qint64 total, qsizetype index);
    void prepareTransfer(const QJsonArray &destinations, qint64 total, QJsonObject details);
    void preparePayment(const QString &recipient, qint64 amount, const QString &symbol, const QString &offering,
                        const QJsonObject &voice = {});
    void voiceRequest(const QJsonObject &payload, Result success, OnError error);
    void voiceSign(const QString &message, std::function<void(QString)> next, OnError error);
    void voiceKey(std::function<void(QByteArray)> next, OnError error);
    void uploadAcceptedVoice(const QJsonObject &record);
    void attachVoice(const QString &target, const QString &displayAddress, const QString &standardAddress,
                     qint64 amount, const QString &symbol, const QJsonObject &voice);
    bool saveAcceptedVoice() const;
    void refreshVoiceIndex();
    void registerPaymentInbox(bool automatic);
    void maybeRetryAttachment();
    qint64 m_nextAttachmentRetry=0, m_nextVoiceRegistration=0;
    int m_attachmentRetryFailures=0;
    void updateVoiceIds(const QSet<QString> &remote);
    void playPaymentVoice(const QString &id,bool automatic);
    void openVoiceRecord(const QString &id,const QJsonObject &record,bool incoming,bool automatic,OnError failed);
    void decryptVoiceRecord(const QString &id,const QJsonObject &record,bool incoming,bool automatic,OnError failed);
    void maybeAutoVoice();
    qint64 voiceBaseline();
    bool m_autoVoice=true,m_voiceAudioBusy=false,m_voiceIndexPending=false;
    qint64 m_nextVoiceIndex=0;
    QSet<QString> m_voiceIds,m_remoteVoiceIds,m_voiceAttempted;
    void prepareTransfer(const QString &target, const QString &displayAddress, qint64 amount, const QString &symbol,
                         const QString &offering);
    QString m_invoiceAddress;
    quint64 invoiceRevision = 0;
    void manaBalances(const QJsonObject &transfers);
    void finish(const QString &message);
    void prepareSplitPayment(const QJsonArray &destinations, qint64 total, QJsonObject details);
    bool writeRelayJournal(const QJsonObject &record);
    void accepted();
    void finishAccepted();
    void recoverRelay(int code = 0, bool retryWhenMissing = false);
    void relayPendingPayment();
    void maybeRecoverPayment();
    static int verifiedPendingState(const QString &id, const QJsonObject &response);
    static bool hasOutgoingTransfer(const QString &id, const QJsonObject &response, bool confirmedOnly = false);
    qint64 m_nextPendingCheck = 0, m_nextRelayAttempt = 0;
    int m_relayFailures = 0;
    void readContacts(const QString &success = QString());
    void storeContacts(const QString &success);
    bool m_contactsBusy = false;
    bool m_contactsSavePending = false;
    QVariantList m_contacts;
    QString m_contactsStatus, m_contactsPendingSuccess;
    void publicRead(const QString &route, const QJsonObject &body, Result next);
    void checkGenesisInput(const QString &image, std::function<void(int)> next);
    void finishRecoveredGenesis(bool sameTransaction);
    void startHistoryRepair();
    void startSoftHistoryRepair();
    void repairFounderHistory();
    void scanFounderMigration(const QString &image);
    void historyRepairFailed(const QString &message);
    static bool matchesFounderMigration(const QJsonObject &tx,const QString &image,qint64 &amount);
    static bool verifiedFounderOutputs(const QJsonArray &outputs,const QString &image,qint64 amount);
    void sweepGenesis(const QString &genesisImage);
    // Test seam is private; production always uses the verified node bridge.
    std::function<void(const QString &,const QJsonObject &,Result)> m_testPublicRead;
    QString engine() const;
    QDir dir;
    NodeBridge bridge;
    QNetworkAccessManager local, voiceNetwork;
    QProcess process;
    QTimer secretTimer;
    QTimer syncTimer;
    qint64 m_walletBlocks = -1, m_networkBlocks = -1, m_balanceBlocks = -1;
    bool m_syncRequest = false, m_forceBalance = false, m_forceScan = false;
    bool m_syncOwnsBusy = false;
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
    QVariantMap m_recipientValidation;
    QJsonObject m_historyReceipts;
    QString m_historyReceiptWarning;
    bool m_stakingReady = false;
    bool m_busy = false, committed = false;
    quint64 epoch = 0, secretEpoch = 0;
};
