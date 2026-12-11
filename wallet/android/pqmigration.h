#pragma once
#include "pqjournal.h"
#include "pqplan.h"
#include "pqapprovedplan.h"
#include <QObject>
#include <QJsonObject>
#include <QTimer>
#include <functional>
#include <optional>

class NativeWallet;
class PqSetup;
class Preferences;
class PqMigration final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap view READ view NOTIFY changed)
public:
    PqMigration(NativeWallet &wallet, PqSetup &setup, Preferences &preferences);
    QVariantMap view() const;
    Q_INVOKABLE void startNewBatch();
    Q_INVOKABLE void preview(const QString &sourceLimit, const QString &feeLimit, bool acknowledged = false);
    Q_INVOKABLE void previewPlan(const QString &sourceLimit,const QString &feeLimit,bool acknowledged = false);
    Q_INVOKABLE void cancelPlan();
    Q_INVOKABLE void resumeApprovedPlan();
    void applicationReturned();
    Q_INVOKABLE void approve();
    Q_INVOKABLE void discardPreview();
    Q_INVOKABLE void refreshStatus();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void scan();
signals:
    void changed();
private slots:
    void advancePlan();
private:
    using Answer = std::function<void(QJsonObject)>;
    using Signed = cath_pq_journal::SignedTx;
    using Budget = cath_pq_journal::Budget;
    using Snapshot = cath_pq_journal::Snapshot;
    void syncSession();
    void clearScan();
    bool eligible() const;
    bool canReadStatus() const;
    enum class Intent { Status, NewBatch, Preview, Approve, PlanNext };
    QString readiness() const;
    bool fresh(quint64 id) const;
    void setState(QString value);
    QString consentMessage(const Budget &approved, const QString &firstId) const;
    void checkConsent(quint64 id,const QString &message,const QString &signature,std::function<void()> next);
    void registerConsent(quint64 id,const Budget &approved,const QString &firstId,std::function<void()> next);
    void checkPolicy(quint64 id, std::function<void()> next);
    void localNode(quint64 id, const QString &route, QJsonObject body, Answer next);
    void nodeRpc(quint64 id, const QString &method, QJsonObject params, Answer next);
    void walletRpc(quint64 id, const QString &method,QJsonObject params, Answer next);
    void authenticateContinuation(quint64 id, const Snapshot &state, std::function<void()> next);
    void previewInternal(const QString &,const QString &,bool,bool);
    void preparePlanStep(quint64 id,bool historicalProof);
    void finishPlanPreview();
    void authorizePlan(quint64 id,const Snapshot &history,bool historicalProof);
    void checkPlanInputs(quint64 id,const QStringList &images,std::function<void()> next);
    void clearPlan();
    cath_pq_journal::Scope planScope()const;
    bool discardSavedPlan();
    void refreshSavedPlanFlag();
    bool matchesPlanHistory(const Snapshot &history) const;
    bool activePlan() const {return planning||planReview||planRunning;}
    void prepare(quint64 id, Budget requested, bool historicalProof = false);
    void finishApproved(quint64 id, const Signed &tx, bool historicalProof = false, Snapshot history = {});
    void inspect(quint64 id, const Signed &tx, std::function<void()> next);
    void observe(quint64 id, const Snapshot &state, qsizetype index, Intent intent);
    void beginObservation(quint64 id, const Snapshot &state, Intent intent);
    void relay(quint64 id, const Signed &tx);
    bool canonicalTx(const QJsonObject &data, Signed &tx, bool blob) const;
    cath_pq_journal::Journal journal() const;
    NativeWallet &wallet;
    PqSetup &setup;
    Preferences &preferences;
    QTimer timer;
    quint64 serial = 0;
    QString address, owner, visibility, endpoint, state, chainTotal, chainAvailable, scanTip;
    QString confirmedProgress, pinnedTip, lastTxid;
    qint64 scanCount = -1;
    QStringList checkedBlocks;
    bool busy = false, hasApproval = false, stopped = false, paused = false, currentFresh = false;
    bool statusOnly = false, previousConfirmed = false, stopFailed = false;
    bool newBatch = false;
    cath_pq_journal::Control newBatchControl = cath_pq_journal::Control::Active;
    Budget budget{};
    std::optional<Signed> offer;
    cath_pq_plan::Plan plan;
    bool planning=false,planReview=false,planRunning=false;
    bool savedPlanAvailable=false,savedPlanCorrupt=false;
    int savedPlanCount=0;
    qsizetype planNext=0,planBaseCount=0,planConfirmed=0,planPending=0;
    int planSyncWaits=0;
    QStringList planBaseIds;
};
