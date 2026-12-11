#include "pqmigration.h"
#include "nativewallet.h"
#include "pqsetup.h"
#include "preferences.h"
#include "cathnetwork.h"
#include "pqpolicy.h"
#include "pqmigrationscan.h"
#include "pqapprovedplan.h"
#include "vendor/amount_format.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QCryptographicHash>
#include <QRegularExpression>
#include <limits>

namespace j = cath_pq_journal;
namespace {
const QString genesis = QString::fromLatin1(cath_mainnet::genesis);
constexpr quint64 scale = 100000000;
bool hex(const QString &value, qsizetype n)
{
    if (value.size() != n || n == 0) return false;
    return std::all_of(value.cbegin(),value.cend(),[](QChar c) {
        return (c >= u'0' && c <= u'9') || (c >= u'a' && c <= u'f');
    });
}
bool atoms(const QJsonValue &v, quint64 &result)
{
    const auto s = v.toString();
    bool ok = false;
    result = s.toULongLong(&ok);
    return ok && QString::number(result) == s;
}
std::optional<quint64> coins(const QString &text)
{
    static const QRegularExpression format(QStringLiteral("^(0|[1-9][0-9]{0,11})(?:[.,]([0-9]{1,8}))?$"));
    bool valid=false;
    const auto canonical=LkctAmount::normalizeInput(text,&valid);
    if(!valid)return {};
    const auto m=format.match(canonical);
    if (!m.hasMatch()) return {};
    const auto ip=m.captured(1).toULongLong(), fp=m.captured(2).leftJustified(8,u'0').toULongLong();
    if (ip > (std::numeric_limits<quint64>::max()-fp)/scale) return {};
    return ip*scale+fp;
}
QString printAmount(quint64 a)
{
    return QString::number(a/scale)+u'.'+QString::number(a%scale).rightJustified(8,u'0');
}
bool goodNode(const QJsonObject &data)
{
    return !data.isEmpty() && data.value("status").toString()=="OK" && !data.value("untrusted").toBool();
}
bool same(const j::SignedTx &a,const j::SignedTx &b)
{
    return a.txid==b.txid && a.principal==b.principal && a.fee==b.fee && a.source==b.source && a.change==b.change;
}
}

PqMigration::PqMigration(NativeWallet &w,PqSetup &s,Preferences &p) : wallet(w),setup(s),preferences(p)
{
    for (auto signal : {&NativeWallet::changed, &NativeWallet::syncChanged})
        connect(&wallet,signal,this,&PqMigration::syncSession);
    connect(&setup,&PqSetup::changed,this,&PqMigration::syncSession);
    connect(&preferences,&Preferences::amountVisibilityChanged,this,&PqMigration::syncSession);
    connect(&wallet.bridge,&NodeBridge::routeChanged,this,&PqMigration::syncSession);
    timer.setInterval(15000);
    connect(&timer,&QTimer::timeout,this,[this]{
        if(planRunning){advancePlan();return;}
        if (hasApproval && !busy && !offer && !newBatch && state!="owner_proof") refreshStatus();
    });
    timer.start();
    syncSession();
}
void PqMigration::syncSession()
{
    const auto a=setup.unlocked() && wallet.isOpen() ? wallet.m_address : QString();
    const auto o=a.isEmpty()?QString():setup.owner();
    const auto v=a.isEmpty()?QString():preferences.readAmountVisibility(a);
    const auto e=wallet.bridge.verifiedLocalEndpoint().toString();
    const bool verified=setup.hasCurrentProof();
    const bool changedIdentity=address!=a || owner!=o || endpoint!=e;
    // This panel is a separate, manually requested scan. A newer wallet tip
    // must not leave the old amount looking current beside confirmed history.
    if (!scanTip.isEmpty() && scanCount!=wallet.m_networkBlocks) clearScan();
    if (!changedIdentity && visibility==v && verified==currentFresh) { emit changed();return; }
    // Revoking a public preference pauses this consent on disk before it can be used again.
    if (!changedIdentity && visibility=="public" && v!="public" && hasApproval && !stopped) {
        const auto pausedResult=journal().pause();
        if(pausedResult!=j::Result::Ok && pausedResult!=j::Result::Stopped) {
            ++serial;busy=false;offer.reset();visibility=v;setState("journal");return;
        }
    }
    clearPlan();
    ++serial; busy=false; statusOnly=false; previousConfirmed=false; newBatch=false; offer.reset();
    if (changedIdentity) { checkedBlocks.clear();pinnedTip.clear();clearScan();confirmedProgress.clear();lastTxid.clear(); }
    address=a;owner=o;visibility=v;endpoint=e;currentFresh=verified;
    refreshSavedPlanFlag();
    Snapshot disk;
    const auto result=(a.isEmpty() || o.isEmpty()) ? j::Result::Empty : journal().read(disk);
    hasApproval=result==j::Result::Ok;
    stopped=stopFailed || (hasApproval && disk.control==j::Control::Stopped);
    paused=hasApproval && disk.control==j::Control::Paused;
    if (result!=j::Result::Ok && result!=j::Result::Empty) { setState("journal"); return; }
    if (hasApproval) lastTxid=disk.entries.last().tx.txid;
    setState(eligible()?(hasApproval?(stopped?"stopped":paused?"paused":"waiting"):"ready"):"blocked");
    if (hasApproval && canReadStatus()) QTimer::singleShot(0,this,&PqMigration::refreshStatus);
}
bool PqMigration::eligible() const
{
    return cath_mainnet::pq_migration_height>0 && cath_mainnet::pq_change_height>0 &&
           !address.isEmpty() && hex(owner,64) && visibility=="public" && !endpoint.isEmpty() &&
           setup.unlocked() && wallet.isOpen() && wallet.m_address==address &&
           wallet.bridge.verifiedLocalEndpoint().toString()==endpoint &&
           preferences.readAmountVisibility(address)=="public" && setup.owner()==owner;
}
bool PqMigration::canReadStatus() const
{
    return !address.isEmpty() && hex(owner,64) && !endpoint.isEmpty() &&
           setup.unlocked() && wallet.isOpen() && wallet.m_address==address && setup.owner()==owner &&
           wallet.bridge.verifiedLocalEndpoint().toString()==endpoint;
}
QString PqMigration::readiness() const
{
    if (!setup.unlocked() || !wallet.isOpen()) return "locked";
    if (cath_mainnet::pq_migration_height==0 || cath_mainnet::pq_change_height==0) return "inactive";
    if (setup.backupState()==PqSetup::StorageError) return "backup_error";
    if (setup.backupState()!=PqSetup::Confirmed || !hex(owner,64)) return "backup";
    if (visibility!="public") return "visibility";
    if (endpoint.isEmpty() || wallet.bridge.verifiedLocalEndpoint().toString()!=endpoint) return "node";
    if (!wallet.syncReady()) return "sync";
    if (!currentFresh) {
        // A confirmed earlier migration may supply an authenticated owner binding.
        // The signed original-wallet consent is verified again before preview AND approval.
        if (state=="owner_proof" || !hasApproval) return "verify";
        if (!previousConfirmed) return "history";
    }
    if (!wallet.pending.isEmpty() || wallet.pqStakeExclusive()) return "other_payment";
    if (wallet.busy() || busy) return "busy";
    if ((!hasApproval || previousConfirmed || newBatch) && !offer) {
        const auto available=coins(wallet.m_unlocked);
        if (!available || !*available) return "no_funds";
    }
    return "";
}
bool PqMigration::fresh(quint64 id) const { return id==serial && (statusOnly ? canReadStatus() : eligible()); }
j::Journal PqMigration::journal() const {return j::Journal(wallet.dir.absolutePath(),{address,genesis,owner});}
void PqMigration::setState(QString value)
{
    // A failed plan never silently retries an unconfirmed or changed transaction.
    if(activePlan() && (value=="limits"||value=="consent"||value=="owner_proof"||value=="inspect"||
       value=="journal"||value=="inactive"||value=="unavailable"||value=="missing"||
       value=="uncertain"||value=="waiting"||value=="plan_error")) {
        clearPlan();++serial;busy=false;statusOnly=false;newBatch=false;offer.reset();
    }
    if(!busy && statusOnly){++serial;statusOnly=false;}
    state=std::move(value);emit changed();
}
QVariantMap PqMigration::view() const
{
    QVariantMap v{{"networkLab",cath_mainnet::pq_lab},{"activationHeight",qint64(cath_mainnet::pq_change_height)},{"state",state},{"publicChoice",visibility=="public"},{"owner",owner},{"busy",busy},
        {"eligible",eligible()},{"canReadStatus",canReadStatus()},{"hasDraft",offer.has_value()},{"checkingStatus",statusOnly},{"lastTxid",lastTxid},{"stopFailed",stopFailed},{"verifiedNow",currentFresh},
        {"newBatch",newBatch},{"canStartNewBatch",!savedPlanAvailable && !savedPlanCorrupt && !activePlan() && readiness().isEmpty() && hasApproval && previousConfirmed && !offer && !newBatch && !stopFailed},
        {"readiness",readiness()},{"canPreview",!savedPlanAvailable && !savedPlanCorrupt && !activePlan() && readiness().isEmpty() && !stopFailed && !offer &&
            ((!hasApproval && !stopped && !paused) || (hasApproval && newBatch && previousConfirmed))},
        {"canApprove",!planRunning && !planning && readiness().isEmpty() && !stopFailed && (!hasApproval || newBatch) &&
            ((!stopped && !paused) || newBatch) && offer.has_value()},{"approved",hasApproval},{"stopped",stopped},{"paused",paused},
        {"legacy",setup.unlocked() && wallet.syncReady()?wallet.m_unlocked:QString()},
        {"entrySession",address+u'\n'+owner+u'\n'+endpoint},
        {"pqTotal",chainTotal},{"pqAvailable",chainAvailable},{"scanTip",scanTip},{"completed",confirmedProgress},
        {"maxSource",printAmount(budget.maxSource)},{"maxFee",printAmount(budget.maxFee)}};
    v.insert("savedPlanAvailable",savedPlanAvailable);
    v.insert("savedPlanCorrupt",savedPlanCorrupt);
    v.insert("savedPlanCount",savedPlanCount);
    v.insert("canResumePlan",savedPlanAvailable && !activePlan() && !busy &&
        !stopped && !paused && eligible() && wallet.syncReady() && !wallet.busy() &&
        wallet.pending.isEmpty() && !wallet.pqStakeExclusive());
    v.insert("planActive",activePlan());v.insert("planReview",planReview);v.insert("planRunning",planRunning);v.insert("planning",planning);
    // Progress is derived only from individually observed canonical confirmations.
    v.insert("planPending",qint64(planPending));
    v.insert("planChecking",planRunning && state=="checking");
    v.insert("planProgressKnown",planRunning && state!="checking" &&
        state!="plan_waiting" && state!="plan_resumed");
    if(activePlan()) {
        v.insert("planCount",qint64(plan.batches.size()));v.insert("planQueued",qint64(planNext));
        v.insert("planConfirmed",qint64(planConfirmed));
        v.insert("planRequested",printAmount(plan.cap.maxSource));v.insert("planCapFee",printAmount(plan.cap.maxFee));
        v.insert("planPrincipal",printAmount(plan.principal));v.insert("planFee",printAmount(plan.fee));
        v.insert("planDebit",printAmount(plan.source));v.insert("planUnused",printAmount(plan.cap.maxSource-plan.source));
        QVariantList parts;
        for(const auto &b:plan.batches)parts.append(QVariantMap{{"txid",b.tx.txid},
            {"principal",printAmount(b.tx.principal)},{"fee",printAmount(b.tx.fee)},{"inputs",qint64(b.images.size())}});
        v.insert("planParts",parts);

    }
    if (offer) {
        // All arithmetic stays in checked atomic units. Source includes change,
        // but the user-facing debit is exactly principal plus the actual fee.
        const auto debit=offer->source-offer->change;
        v.insert("principal",printAmount(offer->principal));v.insert("fee",printAmount(offer->fee));
        v.insert("source",printAmount(offer->source));v.insert("change",printAmount(offer->change));v.insert("txid",offer->txid);
        v.insert("debit",printAmount(debit));v.insert("partialBatch",debit<budget.maxSource);
        v.insert("unusedAmount",printAmount(budget.maxSource-debit));
    }
    return v;
}
void PqMigration::localNode(quint64 id,const QString &route,QJsonObject body,Answer next)
{
    if (!fresh(id)) return;
    if (statusOnly) {
        const auto method=body.value("method").toString();
        if(route!="get_transactions" && !(route=="json_rpc" &&
           (method=="get_cath_pq_policy" || method=="get_block_header_by_height" ||
            method=="get_last_block_header" || method=="get_block"))) {
            busy=false;setState("unavailable");return;
        }
    }
    wallet.bridge.pqLocalPost(route,body,[this,id,next=std::move(next)](QJsonObject r) {
        if (fresh(id)) next(std::move(r));
    });
}
void PqMigration::nodeRpc(quint64 id,const QString &method,QJsonObject params,Answer next)
{
    localNode(id,"json_rpc",{{"jsonrpc","2.0"},{"id","pq"},{"method",method},{"params",params}},
        [next=std::move(next)](QJsonObject d){next(d.contains("error")?QJsonObject{}:d.value("result").toObject());});
}
void PqMigration::walletRpc(quint64 id,const QString &method,QJsonObject params,Answer next)
{
    if (!fresh(id) || statusOnly) return;
    wallet.call(method,params,[this,id,next](QJsonObject o){if(fresh(id))next(std::move(o));},
                [this,id,next]{if(fresh(id))next({});});
}
QString PqMigration::consentMessage(const Budget &approved,const QString &firstId) const
{
    // Newlines cannot occur in a native address, lowercase hash, or canonical decimal field.
    // Any change of network, scope, recipient, disclosure, limit, or first signed transaction
    // requires a distinct approval from the holder of the source wallet.
    return QStringList{QString::fromLatin1(cath_mainnet::pq_consent_domain), genesis, address, owner, "public", "account=0",
        QString::number(approved.maxSource), QString::number(approved.maxFee), firstId}.join(u'\n');
}
namespace {
QString consentKey(const QString &message)
{
    const auto digest=QCryptographicHash::hash(message.toUtf8(),QCryptographicHash::Sha256).toHex();
    return QStringLiteral("cath/pq/sweep-consent/v1/")+QString::fromLatin1(digest);
}
}
void PqMigration::checkConsent(quint64 id,const QString &message,const QString &signature,std::function<void()> next)
{
    if(signature.size()<10 || signature.size()>256) {busy=false;setState("consent");return;}
    walletRpc(id,"verify",{{"data",message},{"address",address},{"signature",signature}},
        [this,next=std::move(next)](QJsonObject r) {
            if(!r.value("good").toBool() || r.value("version").toInteger()!=2 || r.value("signature_type").toString()!="spend") {
                busy=false;setState("consent");return;
            }
            next();
        });
}
void PqMigration::authenticateContinuation(quint64 id,const Snapshot &snap,std::function<void()> next)
{
    if (!fresh(id) || statusOnly || !busy || !newBatch || !previousConfirmed) return;
    if (currentFresh) {next();return;}
    // A settings flag alone must never authorize migration. The old first
    // consent is signed by the native spend key and binds the network, wallet,
    // PQ owner, public scope, original budget and first confirmed transaction.
    // It authenticates only the recipient identity, NOT a new spend budget.
    // No PQ private key operation uses this proof.
    const auto reject=[this]{busy=false;newBatch=false;offer.reset();setState("owner_proof");};
    if (setup.backupState()!=PqSetup::Confirmed || snap.entries.isEmpty()) {reject();return;}
    const auto message=consentMessage(snap.budget,snap.entries.first().tx.txid);
    walletRpc(id,"get_attribute",{{"key",consentKey(message)}},
        [this,id,message,next=std::move(next),reject](QJsonObject result){
            const auto signature=result.value("value").toString();
            if(signature.size()<10 || signature.size()>256){reject();return;}
            walletRpc(id,"verify",{{"data",message},{"address",address},{"signature",signature}},
                [next=std::move(next),reject](QJsonObject verified){
                    if(!verified.value("good").toBool() || verified.value("version").toInteger()!=2 ||
                       verified.value("signature_type").toString()!="spend"){reject();return;}
                    next();
                });
        });
}
void PqMigration::registerConsent(quint64 id,const Budget &approved,const QString &firstId,std::function<void()> next)
{
    const auto message=consentMessage(approved,firstId);
    walletRpc(id,"sign",{{"data",message},{"signature_type","spend"}},
        [this,id,message,next=std::move(next)](QJsonObject signedMessage) {
            const auto sig=signedMessage.value("signature").toString();
            checkConsent(id,message,sig,[this,id,message,sig,next]{
                // set_attribute and store return an empty *successful* result, so their
                // failure callbacks must stay distinct from a successful empty object.
                const auto failed=[this,id]{if(fresh(id)){busy=false;setState("consent");}};
                wallet.call("set_attribute",{{"key",consentKey(message)},{"value",sig}},
                    [this,id,failed,next](QJsonObject){
                        if(!fresh(id))return;
                        wallet.call("store",{},[this,id,next](QJsonObject){if(fresh(id))next();},failed);
                    },failed);
            });
        });
}
void PqMigration::checkPolicy(quint64 id,std::function<void()> next)
{
    nodeRpc(id,"get_cath_pq_policy",{},[this,id,next=std::move(next)](QJsonObject policy){
        if (!cath_pq_policy::active(policy)) {busy=false;offer.reset();setState("inactive");return;}
        nodeRpc(id,"get_block_header_by_height",{{"height",0}},[this,next](QJsonObject b) {
            const auto header=b.value("block_header").toObject();
            if(!goodNode(b)||header.value("height").toInteger(-1)!=0||header.value("hash").toString()!=genesis||
               !header.value("orphan_status").isBool()||header.value("orphan_status").toBool()) {
                busy=false;offer.reset();setState("inactive");return;
            }
            next();
        });
    });
}
bool PqMigration::canonicalTx(const QJsonObject &r,Signed &tx,bool needBlob) const
{
    if (r.value("genesis").toString()!=genesis || r.value("owner").toString()!=owner ||
        !hex(r.value("tx_hash").toString(),64) || !atoms(r.value("principal_atoms"),tx.principal) ||
        !atoms(r.value("source_atoms"),tx.source) || !atoms(r.value("change_atoms"),tx.change) ||
        !atoms(r.value("fee_atoms"),tx.fee) || !tx.principal || !tx.fee || tx.principal>tx.source ||
        tx.fee>tx.source-tx.principal || tx.change!=tx.source-tx.principal-tx.fee) return false;
    tx.txid=r.value("tx_hash").toString();
    if (needBlob) {
        const auto blob=r.value("tx_blob").toString();
        if (blob.size()<16 || blob.size()>2*1024*1024 || blob.size()%2 || !hex(blob,blob.size()))return false;
        tx.blob=QByteArray::fromHex(blob.toLatin1());
        if (tx.blob.at(0)!=5)return false;
    }
    return true;
}
void PqMigration::inspect(quint64 id,const Signed &tx,std::function<void()> next)
{
    walletRpc(id,"cath_inspect_pq_migration",{{"tx_blob",QString::fromLatin1(tx.blob.toHex())}},
        [this,tx,next](QJsonObject result){
            Signed decoded;
            if (!canonicalTx(result,decoded,false) || !same(tx,decoded)) {
                busy=false;offer.reset();setState("inspect");return;
            }
            next();
        });
}
void PqMigration::startNewBatch()
{
    if (savedPlanAvailable || activePlan() || busy || offer || !hasApproval || !previousConfirmed || newBatch || stopFailed) return;
    if (!readiness().isEmpty() || !eligible()) {emit changed();return;}
    Snapshot disk;
    if (journal().read(disk)!=j::Result::Ok || disk.entries.isEmpty()) {setState("journal");return;}
    // This action grants no spend authority and writes no journal. The historical
    // stop/pause remains durable until a separate reviewed transaction is approved.
    newBatchControl=disk.control;
    statusOnly=true;busy=true;const auto id=++serial;setState("checking");
    checkPolicy(id,[this,id,disk]{beginObservation(id,disk,Intent::NewBatch);});
}
void PqMigration::preview(const QString &sourceLimit,const QString &feeLimit, bool acknowledged)
{
    previewInternal(sourceLimit,feeLimit,acknowledged,false);
}
void PqMigration::previewPlan(const QString &sourceLimit,const QString &feeLimit,bool acknowledged)
{
    previewInternal(sourceLimit,feeLimit,acknowledged,true);
}
void PqMigration::previewInternal(const QString &sourceLimit,const QString &feeLimit,bool acknowledged,bool wholePlan)
{
    if (savedPlanAvailable || activePlan() || busy || stopFailed || offer || !acknowledged ||
        (hasApproval ? (!newBatch || !previousConfirmed) : (stopped || paused))) return;
    if (!readiness().isEmpty() || !eligible()) {emit changed();return;}
    const auto a=coins(sourceLimit), f=coins(feeLimit);
    if(!a || !f || *a<=*f || *f==0) {setState("limits");return;}
    Snapshot disk;
    const auto result=journal().read(disk);
    if ((!hasApproval && result!=j::Result::Empty) ||
        (hasApproval && (result!=j::Result::Ok || disk.control!=newBatchControl))) {
        setState("journal");return;
    }
    budget={*a,*f};
    if(wholePlan){plan={};plan.cap=budget;planning=true;}
    statusOnly=false;busy=true;const auto id=++serial;setState("preparing");
    checkPolicy(id,[this,id,disk]{
        if(hasApproval)beginObservation(id,disk,Intent::Preview);
        else prepare(id,budget);
    });
}
void PqMigration::prepare(quint64 id,Budget requested,bool historicalProof)
{
    if(!fresh(id) || !busy || statusOnly || ((!newBatch) && (stopped || paused)) || stopFailed || (!currentFresh && !historicalProof)) return;
    if(!wallet.syncReady() || wallet.busy() || !wallet.pending.isEmpty() || wallet.pqStakeExclusive()) {
        busy=false;setState("waiting");return;
    }
    if(planning){preparePlanStep(id,historicalProof);return;}
    walletRpc(id,"cath_prepare_pq_sweep",{{"genesis",genesis},{"owner",owner},{"account_index",0},
        {"max_source_atoms",QString::number(requested.maxSource)},{"max_fee_atoms",QString::number(requested.maxFee)}},
        [this,id,requested](QJsonObject r){
            if(r.isEmpty()){busy=false;setState("waiting");return;}
            Signed tx;
            if(!canonicalTx(r,tx,true)||tx.source>requested.maxSource||tx.fee>requested.maxFee) {
                busy=false;setState("inspect");return;
            }
            inspect(id,tx,[this,tx]{offer=tx;busy=false;setState("review");});
        });
}
cath_pq_journal::Scope PqMigration::planScope()const
{
    return {address,genesis,owner};
}
void PqMigration::refreshSavedPlanFlag()
{
    cath_pq_approved::Saved saved;
    const auto code = cath_pq_approved::read(wallet.dir,planScope(),saved);
    savedPlanAvailable = code==cath_pq_approved::Result::Ok;
    savedPlanCorrupt = !address.isEmpty() && code!=cath_pq_approved::Result::Missing &&
        code!=cath_pq_approved::Result::Ok;
    savedPlanCount = savedPlanAvailable ? int(saved.plan.batches.size()) : 0;
    if(savedPlanCorrupt)state="plan_corrupt";
}
bool PqMigration::discardSavedPlan()
{
    if(!savedPlanAvailable)return true;
    const auto code=cath_pq_approved::discard(wallet.dir,planScope());
    if(code!=cath_pq_approved::Result::Ok)return false;
    savedPlanAvailable=false;savedPlanCorrupt=false;savedPlanCount=0;
    return true;
}
void PqMigration::clearPlan()
{
    // Do not discard signed consent or unsent pre-approved transactions when
    // Android removes the activity, privacy-locks, or kills this Qt process.
    planning=planReview=planRunning=false;planNext=planBaseCount=planConfirmed=planPending=0;
    planSyncWaits=0;planBaseIds.clear();plan={};
}
void PqMigration::cancelPlan()
{
    if(!activePlan()&&!savedPlanAvailable)return;
    const bool running=planRunning;
    clearPlan();++serial;busy=false;statusOnly=false;newBatch=false;offer.reset();
    if(running||savedPlanAvailable) {
        const auto result=journal().stop();
        if(result!=j::Result::Ok && result!=j::Result::Stopped && result!=j::Result::Empty) {
            stopFailed=true;stopped=true;setState("stop_error");return;
        }
        stopped=true;
    }
    if(!discardSavedPlan()){setState("plan_corrupt");return;}
    setState("plan_cancelled");
}
void PqMigration::applicationReturned()
{
    // An activity transition is not permission to erase a user's already
    // signed plan. Re-evaluate the chain only when we are actively running it.
    if(planRunning&&!busy)
        QTimer::singleShot(0,this,&PqMigration::advancePlan);
}
void PqMigration::resumeApprovedPlan()
{
    if(activePlan()||busy||stopped||paused||!eligible()||
       !wallet.syncReady()||wallet.busy()||!wallet.pending.isEmpty()||
       wallet.pqStakeExclusive()||!savedPlanAvailable)return;
    cath_pq_approved::Saved saved;
    if(cath_pq_approved::read(wallet.dir,planScope(),saved)!=cath_pq_approved::Result::Ok){
        setState("plan_corrupt");return;
    }
    Snapshot disk;
    const auto jr=journal().read(disk);
    if(jr!=j::Result::Ok&&jr!=j::Result::Empty){setState("journal");return;}
    const bool first=jr==j::Result::Empty;
    if((first&&!saved.baseIds.isEmpty()) ||
       (!first&&(disk.control!=j::Control::Active ||
        disk.entries.size()<saved.baseIds.size() ||
        disk.entries.size()>saved.baseIds.size()+saved.plan.batches.size()))){
        setState("plan_error");return;
    }
    for(qsizetype i=0;i<saved.baseIds.size();++i)
        if(disk.entries[i].tx.txid!=saved.baseIds[i]){setState("plan_error");return;}
    const qsizetype next=disk.entries.size()-saved.baseIds.size();
    for(qsizetype i=0;i<next;++i){
        const auto &onChain=disk.entries[saved.baseIds.size()+i].tx;
        const auto &expected=saved.plan.batches[i].tx;
        if(!same(onChain,expected)||onChain.blob!=expected.blob) {
            setState("plan_error");return;
        }
    }
    // A restart never relies on a stale settings flag or a bare JSON file.
    // Reverify the original native spend signature and transaction scope.
    statusOnly=false;busy=true;const auto id=++serial;setState("checking");
    const auto signature=saved.signature;
    const auto signedMessage=cath_pq_approved::planMessage(planScope(),saved);
    checkPolicy(id,[this,id,saved,disk,next,first,signature,signedMessage]{
        checkConsent(id,signedMessage,signature,[this,id,saved,disk,next,first]{
            if(!fresh(id)||!busy||!wallet.syncReady()||wallet.busy()||
               !wallet.pending.isEmpty()||wallet.pqStakeExclusive()){
                busy=false;setState("waiting");return;
            }
            // No new RPC relay is authorized by loading the file. The
            // confirmed journal prefix is independently re-read below.
            Snapshot current;
            const auto code=journal().read(current);
            if(code!=(first?j::Result::Empty:j::Result::Ok)||
               (!first && (current.control!=j::Control::Active||
                  current.entries.size()!=disk.entries.size()))){
                busy=false;setState("journal");return;
            }
            plan=saved.plan;planBaseIds=saved.baseIds;
            planBaseCount=planBaseIds.size();planNext=next;planConfirmed=planPending=0;
            newBatch=false;offer.reset();planReview=planning=false;planRunning=true;
            previousConfirmed=false;
            if(first){
                if(!currentFresh){busy=false;setState("owner_proof");return;}
                const auto initial=plan.batches.first().tx;
                budget={initial.source,initial.fee};offer=initial;
                finishApproved(id,initial,false,{});
                return;
            }
            busy=false;setState("plan_resumed");
            QTimer::singleShot(0,this,&PqMigration::advancePlan);
        });
    });
}
void PqMigration::preparePlanStep(quint64 id,bool historicalProof)
{
    if(!fresh(id)||!busy||!planning||statusOnly||(!currentFresh&&!historicalProof))return;
    if(!wallet.pending.isEmpty()||wallet.pqStakeExclusive()){
        busy=false;setState("waiting");return;
    }
    // A read-only native synchronization can briefly make a large preview
    // unavailable. Wait for it, within the same cancellable session.
    if(!wallet.syncReady()||wallet.busy()){
        if(++planSyncWaits>60){busy=false;setState("waiting");return;}
        QTimer::singleShot(1000,this,[this,id,historicalProof]{preparePlanStep(id,historicalProof);});
        return;
    }
    planSyncWaits=0;
    if(plan.full() || plan.cap.maxSource-plan.source<2){finishPlanPreview();return;}
    walletRpc(id,"cath_prepare_pq_plan_step",{{"genesis",genesis},{"owner",owner},{"account_index",0},
       {"max_source_atoms",QString::number(plan.cap.maxSource-plan.source)},
       {"max_fee_atoms",QString::number(plan.cap.maxFee-plan.fee)},
       {"excluded_key_images",QJsonArray::fromStringList(plan.exclusions())}},
       [this,id,historicalProof](QJsonObject result){
          if(!planning||result.value("plan_version").toInteger()!=1||!result.value("done").isBool()){
              busy=false;setState("plan_error");return;
          }
          const auto r=result.value("batch").toObject();
          if(result.value("done").toBool()){
              if(!r.value("tx_hash").toString().isEmpty()){busy=false;setState("plan_error");return;}
              finishPlanPreview();return;
          }
          Signed tx;const auto images=cath_pq_plan::images(r.value("input_key_images"));
          if(!canonicalTx(r,tx,true)||images.isEmpty()){busy=false;setState("plan_error");return;}
          walletRpc(id,"cath_inspect_pq_migration",{{"tx_blob",QString::fromLatin1(tx.blob.toHex())}},
             [this,id,historicalProof,tx,images](QJsonObject inspected){
                 Signed decoded;
                 if(!canonicalTx(inspected,decoded,false)||!same(tx,decoded)||
                     cath_pq_plan::images(inspected.value("input_key_images"))!=images||!plan.add(tx,images)){
                     busy=false;setState("plan_error");return;
                 }
                 emit changed();
                 QTimer::singleShot(0,this,[this,id,historicalProof]{preparePlanStep(id,historicalProof);});
             });
       });
}
void PqMigration::finishPlanPreview()
{
    if(!planning||plan.batches.isEmpty()){busy=false;setState("plan_error");return;}
    Snapshot history;
    const auto result=journal().read(history);
    if((hasApproval&&result!=j::Result::Ok)||(!hasApproval&&result!=j::Result::Empty)){
        busy=false;setState("journal");return;
    }
    qsizetype bytes=plan.bytes;
    for(const auto &entry:history.entries) {
        if(entry.tx.blob.size()>30*1024*1024-bytes){busy=false;setState("journal");return;}
        bytes+=entry.tx.blob.size();
        if(plan.usedIds.contains(entry.tx.txid)){busy=false;setState("plan_error");return;}
    }
    if(history.entries.size()+plan.batches.size()>1024){busy=false;setState("journal");return;}
    planning=false;planReview=true;offer=plan.batches.first().tx;busy=false;setState("review");
}
bool PqMigration::matchesPlanHistory(const Snapshot &history) const
{
    if(history.entries.size()!=planBaseCount+planNext||planNext>plan.batches.size()||planBaseIds.size()!=planBaseCount)return false;
    for(qsizetype i=0;i<planBaseCount;++i)if(history.entries[i].tx.txid!=planBaseIds[i])return false;
    for(qsizetype i=0;i<planNext;++i){
        const auto &a=history.entries[planBaseCount+i].tx,&b=plan.batches[i].tx;
        if(!same(a,b)||a.blob!=b.blob)return false;
    }
    return true;
}
void PqMigration::checkPlanInputs(quint64 id,const QStringList &images,std::function<void()> next)
{
    if(!fresh(id)||statusOnly||images.isEmpty()){busy=false;setState("plan_error");return;}
    localNode(id,"is_key_image_spent",{{"key_images",QJsonArray::fromStringList(images)}},
        [this,images,next=std::move(next)](QJsonObject r){
            const auto spent=r.value("spent_status").toArray();
            if(!goodNode(r)||spent.size()!=images.size()){busy=false;setState("plan_error");return;}
            for(const auto &s:spent)if(s.toInteger(-1)!=0){busy=false;setState("plan_error");return;}
            next();
        });
}
void PqMigration::authorizePlan(quint64 id,const Snapshot &history,bool historicalProof)
{
    if(!fresh(id)||!busy||!planReview||plan.batches.isEmpty())return;
    checkPlanInputs(id,plan.exclusions(),[this,id,history,historicalProof]{
        // A separate signed consent binds the complete reviewed set. It is
        // session-only; durable per-transaction journal consents are retained.
        cath_pq_approved::Saved stored;
        stored.plan=plan;
        for(const auto &entry:history.entries)stored.baseIds.append(entry.tx.txid);
        const auto message=cath_pq_approved::planMessage(planScope(),stored);
        walletRpc(id,"sign",{{"data",message},{"signature_type","spend"}},[this,id,history,historicalProof,message,stored](QJsonObject r){
            const auto signature=r.value("signature").toString();
            checkConsent(id,message,signature,[this,id,history,historicalProof,stored,signature]{
                if(!planReview||!wallet.syncReady()||wallet.busy()||!wallet.pending.isEmpty()||wallet.pqStakeExclusive()){
                    busy=false;setState("waiting");return;
                }
                auto signedPlan=stored;signedPlan.signature=signature;
                if(cath_pq_approved::save(wallet.dir,planScope(),signedPlan)!=cath_pq_approved::Result::Ok){
                    busy=false;setState("plan_error");return;
                }
                // Crash recovery is possible BEFORE the first ever network send.
                savedPlanAvailable=true;savedPlanCount=plan.batches.size();
                planReview=false;planRunning=true;planBaseCount=history.entries.size();planNext=planConfirmed=planPending=0;
                planBaseIds=signedPlan.baseIds;
                const auto first=plan.batches.first().tx;budget={first.source,first.fee};
                finishApproved(id,first,historicalProof,history);
            });
        });
    });
}
void PqMigration::advancePlan()
{
    if(!planRunning||busy||offer)return;
    if(!eligible()||stopFailed||stopped||paused||!wallet.pending.isEmpty()||wallet.pqStakeExclusive()){
        // An unrelated wallet operation, transient privacy curtain or a route
        // change MUST NOT invoke the explicit user "cancel" path. In 1.0.39
        // this deleted the entire durable signed plan without the user's
        // approval, making long 30+ batch migrations impossible to finish.
        // Leave the signed exact-wire file and the per-TX journal intact.
        // No further transaction is sent until the user can safely resume.
        clearPlan();++serial;busy=false;statusOnly=false;newBatch=false;offer.reset();
        setState("plan_paused");
        return;
    }
    if(!wallet.syncReady()||wallet.busy())return;
    Snapshot history;
    if(journal().read(history)!=j::Result::Ok||history.control!=j::Control::Active||!matchesPlanHistory(history)){
        busy=false;setState("plan_error");return;
    }
    statusOnly=false;busy=true;const auto id=++serial;setState("checking");
    checkPolicy(id,[this,id,history]{beginObservation(id,history,Intent::PlanNext);});
}
void PqMigration::discardPreview()
{
    if(activePlan()){cancelPlan();return;}
    if(!offer && !newBatch)return;
    ++serial;offer.reset();newBatch=false;statusOnly=false;busy=false;
    setState(hasApproval?(stopped?"stopped":paused?"paused":previousConfirmed?"confirmed":"waiting"):eligible()?"ready":"blocked");
}
void PqMigration::approve()
{
    if(planRunning||planning||busy||stopFailed||(!newBatch&&(stopped||paused))||(hasApproval&&!newBatch)||!offer||(!currentFresh&&!(hasApproval&&previousConfirmed)))return;
    if(!readiness().isEmpty()||!eligible()){emit changed();return;}
    Snapshot disk;
    const auto result=journal().read(disk);
    if ((!hasApproval && result!=j::Result::Empty) ||
        (hasApproval && (result!=j::Result::Ok || disk.control!=newBatchControl))) {
        setState("journal");return;
    }
    statusOnly=false;busy=true;
    const auto id=++serial;const auto tx=*offer;
    setState("checking");
    checkPolicy(id,[this,id,disk,tx]{
        if(hasApproval)beginObservation(id,disk,Intent::Approve);
        else finishApproved(id,tx);
    });
}
void PqMigration::finishApproved(quint64 id,const Signed &tx,bool historicalProof,Snapshot history)
{
    if(!fresh(id) || !busy || statusOnly || (!newBatch&&(stopped||paused)) || stopFailed || (!currentFresh && !historicalProof) ||
       !offer || !same(*offer,tx) || offer->blob!=tx.blob) return;
    if(!wallet.syncReady() || wallet.busy() || !wallet.pending.isEmpty() || wallet.pqStakeExclusive()){
        busy=false;setState("waiting");return;
    }
    if(planReview){authorizePlan(id,history,historicalProof);return;}
    if(planRunning && (!matchesPlanHistory(history)||planNext>=plan.batches.size()||
        !same(tx,plan.batches[planNext].tx)||tx.blob!=plan.batches[planNext].tx.blob||
        budget.maxSource!=tx.source||budget.maxFee!=tx.fee)) {busy=false;setState("plan_error");return;}
    inspect(id,tx,[this,id,tx,history]{registerConsent(id,budget,tx.txid,[this,id,tx,history]{
        const auto commit=[this,id,tx,history]{
            if(!fresh(id)||(!newBatch&&(stopped||paused))||stopFailed||statusOnly)return;
            // Signing and storing consent are asynchronous. A synchronization
            // or another payment may have started since the initial check;
            // do not persist a batch that cannot currently reach relay.
            if(!wallet.syncReady() || wallet.busy() || !wallet.pending.isEmpty() || wallet.pqStakeExclusive()) {
                busy=false;offer.reset();setState("waiting");return;
            }
            if(hasApproval) {
                // Observation stays read-only until the owner proof, fresh consent,
                // inspected transaction and final canonical tip have all passed.
                // Reject a journal replaced while those asynchronous checks ran.
                Snapshot disk;
                if(history.entries.isEmpty() || history.entries.size()!=checkedBlocks.size() ||
                   journal().read(disk)!=j::Result::Ok || disk.control!=newBatchControl ||
                   disk.control!=history.control || disk.budget.maxSource!=history.budget.maxSource ||
                   disk.budget.maxFee!=history.budget.maxFee || disk.consents.size()!=history.consents.size() ||
                   disk.entries.size()!=history.entries.size()) {
                    busy=false;offer.reset();setState("journal");return;
                }
                for(qsizetype i=0;i<history.consents.size();++i) {
                    const auto &expected=history.consents[i];
                    const auto &actual=disk.consents[i];
                    if(actual.firstEntry!=expected.firstEntry || actual.budget.maxSource!=expected.budget.maxSource ||
                       actual.budget.maxFee!=expected.budget.maxFee) {
                        busy=false;offer.reset();setState("journal");return;
                    }
                }
                for(qsizetype i=0;i<history.entries.size();++i) {
                    const auto &expected=history.entries[i].tx;
                    const auto &actual=disk.entries[i].tx;
                    if(!same(actual,expected) || actual.blob!=expected.blob) {
                        busy=false;offer.reset();setState("journal");return;
                    }
                }
                for(qsizetype i=0;i<history.entries.size();++i) {
                    if(journal().observe(history.entries[i].tx.txid,j::Observation::Confirmed,checkedBlocks[i])!=j::Result::Ok) {
                        busy=false;offer.reset();setState("journal");return;
                    }
                }
            }
            const auto code=hasApproval?journal().approveNextBatch(budget,tx,checkedBlocks,newBatchControl):journal().approve(budget,tx);
            if(code!=j::Result::Ok){busy=false;offer.reset();setState("journal");return;}
            previousConfirmed=false;
            if(planRunning)++planNext;
            hasApproval=true;newBatch=false;stopped=false;paused=false;lastTxid=tx.txid;offer.reset();setState("saved");
            relay(id,tx);
        };
        if(!hasApproval){commit();return;}
        nodeRpc(id,"get_last_block_header",{},[this,commit](QJsonObject h){
            if(!goodNode(h)||h.value("block_header").toObject().value("hash").toString()!=pinnedTip){
                busy=false;offer.reset();setState("waiting");return;
            }
            commit();
        });
    });});
}
void PqMigration::refreshStatus()
{
    if(planRunning||planning||busy||offer||!canReadStatus()||!hasApproval)return;
    Snapshot disk;
    if(journal().read(disk)!=j::Result::Ok||disk.entries.isEmpty()){setState("journal");return;}
    lastTxid=disk.entries.last().tx.txid;
    paused=disk.control==j::Control::Paused;stopped=stopFailed || disk.control==j::Control::Stopped;
    statusOnly=true;busy=true;const auto id=++serial;setState("checking");
    checkPolicy(id,[this,id,disk]{beginObservation(id,disk,Intent::Status);});
}
void PqMigration::beginObservation(quint64 id,const Snapshot &disk,Intent intent)
{
    nodeRpc(id,"get_last_block_header",{},[this,id,disk,intent](QJsonObject head){
        pinnedTip=head.value("block_header").toObject().value("hash").toString();checkedBlocks.clear();
        confirmedProgress.clear();previousConfirmed=false;
        if(intent==Intent::PlanNext)planPending=0;
        if(!goodNode(head)||!hex(pinnedTip,64)){busy=false;setState("unavailable");return;}
        if(!scanTip.isEmpty() && scanTip!=pinnedTip){clearScan();emit changed();}
        observe(id,disk,0,intent);
    });
}
void PqMigration::observe(quint64 id,const Snapshot &snap,qsizetype index,Intent intent)
{
    if(index==snap.entries.size()) {
        nodeRpc(id,"get_last_block_header",{},[this,id,snap,intent](QJsonObject head){
            if(!goodNode(head)||head.value("block_header").toObject().value("hash").toString()!=pinnedTip){
                // No new journal record or network send has been made by
                // this read-only observation. Only this phase may retry.
                if(intent==Intent::PlanNext&&planRunning&&goodNode(head)){
                    ++serial;busy=false;newBatch=false;offer.reset();setState("plan_waiting");return;
                }
                busy=false;setState("waiting");return;
            }
            quint64 used=0,fees=0,principal=0;
            const auto planStart=snap.consents.isEmpty()?0:snap.consents.last().firstEntry;
            const auto historicalBudget=snap.consents.isEmpty()?snap.budget:snap.consents.last().budget;
            for(qsizetype i=0;i<snap.entries.size();++i) {
                const auto &e=snap.entries[i];principal+=e.tx.principal;
                if(i>=planStart){used+=e.tx.source;fees+=e.tx.fee;}
            }
            confirmedProgress=printAmount(principal);previousConfirmed=true;
            const auto availableSource=historicalBudget.maxSource-used,availableFee=historicalBudget.maxFee-fees;
            if(intent==Intent::Status || intent==Intent::NewBatch) {
                if(intent==Intent::NewBatch){newBatch=true;budget={};}
                busy=false;setState(newBatch?"new_batch":availableSource<2||!availableFee?"done":"confirmed");return;
            }
            if(intent==Intent::PlanNext){
                if(!planRunning||!matchesPlanHistory(snap)){busy=false;setState("plan_error");return;}
                planConfirmed=planNext;planPending=0;
                if(planNext==plan.batches.size()){
                    const auto remainder=plan.cap.maxSource-plan.source;
                    if(!discardSavedPlan()){busy=false;setState("plan_corrupt");return;}
                    clearPlan();busy=false;
                    setState(remainder ? "plan_partial" : "plan_done");
                    return;
                }
                const auto batch=plan.batches.at(planNext);
                newBatch=true;newBatchControl=snap.control;offer=batch.tx;budget={batch.tx.source,batch.tx.fee};
                authenticateContinuation(id,snap,[this,id,snap,batch]{
                    checkPlanInputs(id,batch.images,[this,id,snap,batch]{finishApproved(id,batch.tx,true,snap);});
                });
                return;
            }
            // Each subsequent transaction has its own new explicit budget; the
            // unused allowance of a stopped/exhausted historical plan is not reused.
            if(!newBatch) {
                busy=false;offer.reset();setState("limits");return;
            }
            authenticateContinuation(id,snap,[this,id,snap,intent]{
                if(intent==Intent::Preview)prepare(id,budget,true);
                else if(offer)finishApproved(id,*offer,true,snap);
            });
        });
        return;
    }
    const auto tx=snap.entries.at(index).tx;
    localNode(id,"get_transactions",{{"txs_hashes",QJsonArray{tx.txid}},{"decode_as_json",false},{"prune",false}},
        [this,id,snap,index,intent,tx](QJsonObject r){
            if(!goodNode(r)){busy=false;setState("unavailable");return;}
            const auto rows=r.value("txs").toArray();
            if(rows.isEmpty() && r.value("missed_tx").toArray()==QJsonArray{tx.txid}) {
                busy=false;setState("missing");return;
            }
            const auto row=rows.size()==1?rows.first().toObject():QJsonObject{};
            auto wire=row.value("as_hex").toString();
            if(wire.isEmpty())wire=row.value("pruned_as_hex").toString()+row.value("prunable_as_hex").toString();
            if(row.value("tx_hash").toString()!=tx.txid || !row.value("in_pool").isBool() ||
               wire!=QString::fromLatin1(tx.blob.toHex())) {busy=false;setState("unavailable");return;}
            if(row.value("in_pool").toBool()) {
                if(intent==Intent::PlanNext && planRunning){
                    // The journal includes the last not-yet-confirmed entry.
                    // Validate the already scanned confirmed prefix against
                    // the still pinned canonical tip before showing progress.
                    nodeRpc(id,"get_last_block_header",{},[this,index](QJsonObject head){
                        if(!goodNode(head)||
                           head.value("block_header").toObject().value("hash").toString()!=pinnedTip){
                            busy=false;setState("plan_waiting");return;
                        }
                        if(index<planBaseCount){
                            busy=false;setState("plan_error");return;
                        }
                        const auto confirmed=index-planBaseCount;
                        if(confirmed>=planNext||confirmed>=plan.batches.size()){
                            busy=false;setState("plan_error");return;
                        }
                        planConfirmed=confirmed;
                        planPending=confirmed+1;
                        busy=false;setState("pool");
                    });
                    return;
                }
                busy=false;setState("pool");return;
            }
            const auto h=row.value("block_height").toInteger(-1);
            if(h<1){busy=false;setState("unavailable");return;}
            nodeRpc(id,"get_block",{{"height",h}},[this,id,snap,index,intent,tx,h](QJsonObject b){
                auto header=b.value("block_header").toObject();auto hash=header.value("hash").toString();
                if(!goodNode(b)||header.value("height").toInteger(-1)!=h||!hex(hash,64)||
                   !header.value("orphan_status").isBool()||header.value("orphan_status").toBool()||
                   !b.value("tx_hashes").toArray().contains(tx.txid)){busy=false;setState("unavailable");return;}
                // Every history check is read-only. Successful approval records
                // these confirmations only after authentication and its final tip check.
                checkedBlocks.push_back(hash);observe(id,snap,index+1,intent);
            });
        });
}
void PqMigration::relay(quint64 id,const Signed &tx)
{
    if(!fresh(id)||statusOnly||stopped||paused||!busy)return;
    checkPolicy(id,[this,id,tx]{inspect(id,tx,[this,id,tx]{
        Snapshot disk;
        if(journal().read(disk)!=j::Result::Ok || disk.control!=j::Control::Active || !eligible() || !wallet.syncReady() ||
           wallet.busy() || !wallet.pending.isEmpty() || wallet.pqStakeExclusive()) {busy=false;setState("waiting");return;}
        localNode(id,"get_transactions",{{"txs_hashes",QJsonArray{tx.txid}},{"prune",false}},
            [this,id,tx](QJsonObject current) {
                if(!goodNode(current)||!current.value("txs").toArray().isEmpty()||
                   current.value("missed_tx").toArray()!=QJsonArray{tx.txid}){
                    busy=false;setState("waiting");return;
                }
                const auto dispatch=[this,id,tx] {
                    const auto queued=journal().dispatchIfMissing(tx.txid,j::Observation::Missing,checkedBlocks,
                        [this,id,&tx](const Signed &saved) {
                            if(saved.blob!=tx.blob || !same(saved,tx) || !fresh(id) || statusOnly || stopped || paused) return false;
                            localNode(id,"send_raw_transaction",{{"tx_as_hex",QString::fromLatin1(saved.blob.toHex())},{"do_not_relay",false}},
                                [this](QJsonObject r){
                                    if(goodNode(r) && planRunning)planPending=planNext;
                                    busy=false;setState(goodNode(r)?"submitted":"uncertain");
                                });
                            return true;
                        });
                    if(queued!=j::Result::Ok){busy=false;setState("waiting");}
                };
                if(checkedBlocks.isEmpty()){dispatch();return;}
                nodeRpc(id,"get_last_block_header",{},[this,dispatch](QJsonObject h){
                    if(!goodNode(h)||h.value("block_header").toObject().value("hash").toString()!=pinnedTip){
                        busy=false;setState("waiting");return;
                    }
                    dispatch();
                });
            });

    });});
}
void PqMigration::stop()
{
    if (address.isEmpty() || owner.isEmpty()) return;
    // Invalidate queued continuations before disk I/O, even if a stop write fails.
    clearPlan();++serial;stopped=true;newBatch=false;statusOnly=false;busy=false;offer.reset();
    stopFailed=hasApproval && journal().stop()!=j::Result::Ok;
    if(savedPlanAvailable && !discardSavedPlan())stopFailed=true;
    setState(stopFailed?"stop_error":"stopped");
}
void PqMigration::clearScan()
{
    chainTotal.clear();chainAvailable.clear();scanTip.clear();scanCount=-1;
}
void PqMigration::scan()
{
    if(activePlan()||busy||address.isEmpty()||owner.isEmpty()||endpoint.isEmpty())return;
    const auto expectedCount=wallet.m_networkBlocks;
    const auto id=++serial;statusOnly=false;busy=true;clearScan();setState("scanning");
    auto post=[this,id](const QString &route,const QJsonObject &data,Answer next) {
        if(id!=serial)return;
        wallet.bridge.pqLocalPost(route,data,[this,id,next](QJsonObject r){if(id==serial)next(std::move(r));});
    };
    cath_pq_scan::run(owner,genesis,post,[this,id,expectedCount](bool ok,quint64 total,quint64 available,QString tip) {
        if(id!=serial)return;
        ok=ok && wallet.m_networkBlocks==expectedCount;
        busy=false;if(ok){chainTotal=printAmount(total);chainAvailable=printAmount(available);scanTip=tip;scanCount=expectedCount;}
        setState(ok?"scanned":"unavailable");
    },cath_mainnet::pq_lab?0:cath_mainnet::pq_migration_height);
}
