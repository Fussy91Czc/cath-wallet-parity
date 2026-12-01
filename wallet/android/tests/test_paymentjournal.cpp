#include "../nativewallet.h"
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QDebug>

// Test the hand-off after an accepted monetary transaction without starting a
// wallet engine, connecting to a node, or sending any money or attachments.
class NativeProof {
public:
    static int run() {
        bool ok=true;
        auto check=[&](bool result,const char *label) {if(!result)qCritical()<<label;ok&=result;};
        auto read=[](const QString &path) {QFile f(path);return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();};
        const auto txid=QString(64,u'a');
        const auto cipher=QString::fromLatin1(QByteArray(180,'s').toBase64());
        const QJsonObject recipientCopy{{"to",QStringLiteral("C")+QString(94,u'A')},
            {"key",QString(64,u'b')},{"format","payment-v1"},{"ciphertext",cipher}};
        const QJsonObject senderCopy{{"format","payment-v1"},{"ciphertext",cipher}};
        const QJsonObject payment{{"id",txid},{"voice",recipientCopy},{"voiceLocal",senderCopy},
            {"owner","test-owner"},{"metadata","test-signed-bytes"}};
        QTemporaryDir directory;
        check(directory.isValid(),"temporary wallet directory");
        {
            NativeWallet wallet(directory.path());
            wallet.m_address="test-owner";
            wallet.pending=payment;
            wallet.committed=true;
            check(wallet.saveAcceptedVoice(),"accepted attachment journal persisted");
            const auto sentPath=wallet.dir.filePath("voice-sent/"+txid+".json");
            const auto outboxPath=wallet.dir.filePath("voice-outbox/"+txid+".json");
            const auto sent=read(sentPath),outbox=read(outboxPath);
            check(!sent.isEmpty()&&!outbox.isEmpty(),"both encrypted copies durable");
            check(!sent.contains("test-signed-bytes")&&!outbox.contains("test-signed-bytes"),"no transaction signing metadata in attachment journal");
            check(QJsonDocument::fromJson(sent).object().value("owner").toString()==wallet.m_address,
                  "sender copy is wallet-scoped");
            check(wallet.saveAcceptedVoice() && read(sentPath)==sent && read(outboxPath)==outbox,
                  "repeated acceptance preserves the same encrypted attachment and txid");
            check(wallet.pending==payment && wallet.committed,"attachment journaling does not mutate payment state");
        }
        check(QFileInfo::exists(directory.filePath("voice-outbox/"+txid+".json")),"outbox survives wallet shutdown");
        QTemporaryDir blocked;
        {
            NativeWallet wallet(blocked.path());
            wallet.m_address="test-owner";wallet.pending=payment;wallet.committed=true;
            QFile obstruction(blocked.filePath("voice-outbox"));
            check(obstruction.open(QIODevice::WriteOnly),"create deterministic filesystem failure");
            obstruction.close();
            QFile relay(blocked.filePath("relay.json"));
            check(relay.open(QIODevice::WriteOnly),"create already-committed relay journal");
            const auto journal=QJsonDocument(payment).toJson(QJsonDocument::Compact);
            check(relay.write(journal)==journal.size(),"relay journal write");relay.close();
            wallet.finishAccepted();
            check(wallet.pending==payment&&wallet.committed,"failed attachment hand-off retains accepted payment state");
            check(read(blocked.filePath("relay.json"))==journal,"failed attachment hand-off retains exact original signed journal");
            check(wallet.m_lastTx.isEmpty(),"no false completion after persistence failure");
        }
        if(ok)qInfo()<<"Durable encrypted sender/outbox journals, restart persistence and fail-closed acceptance hand-off passed";
        return ok?0:1;
    }
};
int main(int argc,char **argv) {QCoreApplication app(argc,argv);return NativeProof::run();}
