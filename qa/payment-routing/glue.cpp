#include <QtQuickTest/quicktest.h>
#include <QQmlEngine>
#include <QQmlContext>
#include <QVariantMap>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include "review_session.h"

class Fixture : public QObject {
    Q_OBJECT
public:
    explicit Fixture(QObject *parent=nullptr):QObject(parent) {
        timer.start();
        snapshot.network=genesis; snapshot.wallet="synthetic-wallet";
        snapshot.inputsRevision="synthetic-inputs-1"; snapshot.policyRevision="public-policy-1";
        snapshot.classicSpendable=100*unit; snapshot.pqInput=200*unit;
        snapshot.classicFee=100; snapshot.pqFee=200;
        snapshot.verified=true; snapshot.publicPqAllowed=true;
    }
    Q_INVOKABLE void setEnabled(bool value) { session.setEnabled(value); shown.clear(); }
    Q_INVOKABLE void cancel() { session.cancel(); shown.clear(); }
    Q_INVOKABLE void advanceClock(quint64 ms) { offset+=ms; }
    Q_INVOKABLE void replaceInputSnapshot() { snapshot.inputsRevision += "-next"; }
    Q_INVOKABLE QString address(const QString &kind) const {
        if(kind=="pq") return receiving(QByteArray(32,'\x01'));
        if(kind=="wrongPQ") {
            auto a=receiving(QByteArray(32,'\x01'));
            a[a.size()-1]=a.back()==u'0'?u'1':u'0'; return a;
        }
        return QString::fromStdString(nativeFixture(kind=="testnet"));
    }
    Q_INVOKABLE QVariantMap preview(const QString &to,const QString &requested) {
        const auto validator=[](const QString&s){return nativeValidate(s.toStdString());};
        const auto q=session.prepare(request(to,requested),snapshot,now(),validator);
        shown.clear();
        if(!q || q->pick.split) return {{"ok",false},{"reason","unsupported-or-insufficient"}};
        const auto &pick=q->pick;
        const auto show=[](quint64 n){return QString::number(n/unit)+u'.'+QString::number(n%unit).rightJustified(8,u'0');};
        const auto route=pick.rail==Rail::pq?"pq":"classic";
        const auto total=show(q->requested), fee=show(pick.feeC+pick.feeP);
        const QVariantMap leg{{"route",route},{"recipient",to},{"amount",total},{"fee",fee}};
        shown={{"ok",true},{"id",q->id},{"route",route},{"recipient",to},{"requested",requested},
               {"amount",total},{"fee",fee},{"legs",QVariantList{leg}}};
        return shown;
    }
    Q_INVOKABLE bool stillCurrent(const QString &id,const QString &to,const QString &requested) const {
        return session.current(id,request(to,requested),snapshot,now());
    }
    Q_INVOKABLE bool matchesPreview(const QVariantMap &candidate,const QString &to,const QString &requested) const {
        return stillCurrent(candidate.value("id").toString(),to,requested) &&
            QJsonDocument(QJsonObject::fromVariantMap(candidate)).toJson(QJsonDocument::Compact) ==
            QJsonDocument(QJsonObject::fromVariantMap(shown)).toJson(QJsonDocument::Compact);
    }
    Q_INVOKABLE bool acknowledge(const QString &id,const QString &to,const QString &requested) {
        return session.acknowledge(id,request(to,requested),snapshot,now());
    }
private:
    static Request request(const QString &to,const QString &amount) {return {to,amount,QString(64,'2')};}
    quint64 now() const {return quint64(timer.elapsed())+offset;}
    Snapshot snapshot;
    ReviewSession session;
    QElapsedTimer timer;
    quint64 offset=0;
    QVariantMap shown;
};
class Setup : public QObject {
    Q_OBJECT
public slots:
    void qmlEngineAvailable(QQmlEngine *engine) { engine->rootContext()->setContextProperty("cppFixture",&fixture); }
private:
    Fixture fixture;
};
QUICK_TEST_MAIN_WITH_SETUP(UnifiedSendNativeParserQA, Setup)
#include "glue.moc"


