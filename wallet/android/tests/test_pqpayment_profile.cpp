#include "pqpaymentv6.h"
#include "cathnetwork.h"
#include "pqsetup.h"
#include "pqenvelope.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <cstdio>
#include <limits>
#include <stdexcept>

using namespace cath_pq_payment;
namespace {
void check(bool ok, const char *message) { if (!ok) throw std::runtime_error(message); }
const QByteArray genesis = QByteArray::fromHex(cath_mainnet::genesis);
struct Material { QByteArray envelope, owner; QString code; };

Material create(const QString &address, const QString &destination)
{
    PqSetup wizard;
    wizard.setSession(address,false);
    wizard.generate();
    const auto code=wizard.recoveryCode();
    const auto url=QUrl::fromLocalFile(destination);
    check(code.size()==78 && wizard.save(url) && wizard.restore(url,code),"wallet setup or restore failed");
    QFile f(destination);
    check(f.open(QIODevice::ReadOnly),"cannot read ordinary recovery file");
    auto data=f.readAll();
    check(data.startsWith("CATH-PQB\x01"),"not an authenticated CATH-PQB file");
    return {data,QByteArray::fromHex(wizard.owner().toLatin1()),code};
}

int checks=0;
void negative(bool rejected,const char* name) { check(rejected,name); ++checks; }
QByteArray idFor(QByteArrayView w)
{
    auto keccak=[](QByteArrayView v){return QCryptographicHash::hash(v,QCryptographicHash::Keccak_256);};
    return keccak(keccak(w.chopped(1))+keccak(w.last(1))+QByteArray(32,0));
}

void selfTest(const QString &root,const QString &output = {})
{
    const auto alice=create("first",root+"/alice.cathpq"), bob=create("second",root+"/bob.cathpq");
    const Review r{genesis,QByteArray(32,0x35),alice.owner,bob.owner,513,1851543210,400000001,1447777777,3765432};
    const auto good=signEnvelope(alice.envelope,alice.code,r);
    check(good && verify(r,*good) && good->wire[0]==6 && good->txid==idFor(good->wire),"valid v6 failed");
    negative(!signEnvelope(bob.envelope,bob.code,r),"different authenticated owner accepted");
    negative(!signEnvelope(alice.envelope,bob.code,r),"wrong recovery accepted");
    negative(!signEnvelope(alice.envelope,alice.code.left(70),r),"truncated code accepted");
    for(int where : {0,10,50,148,int(alice.envelope.size()-1)}) {
        auto bytes=alice.envelope;
        bytes[where]^=1;
        negative(!signEnvelope(bytes,alice.code,r),"modified envelope accepted");
    }
    auto derChanged=alice.envelope;
    derChanged[100]^=1;
    auto master=cath_pq_envelope::decodeCode(alice.code);
    derChanged.chop(32);derChanged+=cath_pq_envelope::tag(master,derChanged);
    cath_pq_envelope::erase(master);
    negative(!signEnvelope(derChanged,alice.code,r),"tampered DER accepted after outer MAC recomputation");
    for(int which=0;which<8;++which) {
        Review changed=r;
        switch(which) {
            case 0:changed.genesis[0]^=1;break;
            case 1:changed.prevTx=QByteArray(32,0);break;
            case 2:changed.recipient=changed.owner;break;
            case 3:changed.recipientAmount=std::numeric_limits<quint64>::max();break;
            case 4:changed.changeAmount=std::numeric_limits<quint64>::max();break;
            case 5:changed.recipientAmount=0;break;
            case 6:changed.fee=0;break;
            default:changed.changeAmount=0;break;
        }
        negative(!signEnvelope(alice.envelope,alice.code,changed) && !verify(changed,*good),"invalid amount/network accepted");
    }
    for (int where : {0,3,15,170,3200,int(good->wire.size()-40),int(good->wire.size()-3)}) {
        Signed altered=*good;
        altered.wire[where]^=1;
        altered.txid=idFor(altered.wire);
        negative(!verify(r,altered),"changed wire accepted after recomputing its ID");
    }
    Signed idChanged=*good;idChanged.txid[31]^=1;
    negative(!verify(r,idChanged),"wrong txid accepted");
    Review falseReview=r;
    falseReview.recipientAmount++; falseReview.changeAmount--;
    negative(!verify(falseReview,*good),"different conserved review accepted");
    falseReview=r;falseReview.prevIndex++;
    negative(!verify(falseReview,*good),"different input index accepted");
    if(!output.isEmpty()) {
        QFile f(output);
        check(f.open(QIODevice::WriteOnly|QIODevice::NewOnly),"cannot create fixture");
        QJsonObject data{{"genesis",QString::fromLatin1(r.genesis.toHex())},
            {"owner",QString::fromLatin1(r.owner.toHex())},{"recipient",QString::fromLatin1(r.recipient.toHex())},
            {"input",QString::number(r.inputAmount)},{"amount",QString::number(r.recipientAmount)},
            {"change",QString::number(r.changeAmount)},{"fee",QString::number(r.fee)},
            {"index",qint64(r.prevIndex)},{"previous",QString::fromLatin1(r.prevTx.toHex())},
            {"txid",QString::fromLatin1(good->txid.toHex())},{"wire",QString::fromLatin1(good->wire.toHex())}};
        auto bytes=QJsonDocument(data).toJson();
        check(f.write(bytes)==bytes.size(),"cannot write public fixture");
    }
    std::printf("Product CATH-PQB v6 sign/verify succeeded; %d negative cases rejected.\n",checks);
}

void emitJson(const QJsonObject& value)
{
    const auto raw=QJsonDocument(value).toJson(QJsonDocument::Compact);
    check(std::fwrite(raw.constData(),1,size_t(raw.size()),stdout)==size_t(raw.size()),"private harness output failed");
}
}

int main(int argc,char **argv)
{
    QCoreApplication app(argc,argv);
    app.setOrganizationName("CATH-isolated-QA");
    app.setApplicationName("V6-backup-adapter");
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 1;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,tmp.path());
    try {
        const auto args=app.arguments();
        if (args.size()==1) { selfTest(tmp.path()); return 0; }
        if (args.size()==3 && args[1]=="public-vector") { selfTest(tmp.path(),args[2]); return 0; }
        return 2;
    } catch (const std::exception& error) {
        std::fprintf(stderr,"%s\n",error.what());
        return 1;
    }
}
