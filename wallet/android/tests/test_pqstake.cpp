#include "pqstakejournal.h"
#include "pqsetup.h"
#include "cathnetwork.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <cstdio>
#include <stdexcept>
namespace st=cath_pq_stake_wallet;
namespace {
int count=0;
void check(bool good,const char *label){if(!good)throw std::runtime_error(label);++count;std::printf("PASS %s\n",label);}
QByteArray read(const QString &path){QFile f(path);return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();}
QByteArray id(QByteArrayView wire){
    auto h=[](QByteArrayView b){return QCryptographicHash::hash(b,QCryptographicHash::Keccak_256);};
    return h(h(wire.chopped(1))+h(wire.last(1))+QByteArray(32,0));
}
struct Backup{QByteArray env,owner;QString code;};
Backup create(QString address,QString path){
    PqSetup s;s.setSession(address,false);s.generate();auto code=s.recoveryCode();
    check(code.size()==78&&s.save(QUrl::fromLocalFile(path))&&s.restore(QUrl::fromLocalFile(path),code),"encrypted backup created and restored");
    return {read(path),QByteArray::fromHex(s.owner().toLatin1()),code};
}
void run(QString root){
    const QString address="isolated-owner";auto alice=create(address,root+"/a.cathpq"),bob=create("other-owner",root+"/b.cathpq");
    st::Review r;r.genesis=QByteArray::fromHex(cath_mainnet::genesis);r.stake=QByteArray(32,0x33);r.classicalOwner=QByteArray(32,0x12);
    r.owner=alice.owner;r.stakeIndex=1;r.days=30;r.principal=100000000000ULL;r.reward=1000000000;
    r.opened=1794539730;r.unlock=r.opened+30*86400;r.binding=true;r.feeTx=QByteArray(32,0x45);r.feeInput=59994792090ULL;
    r.fee=10000000;r.output=r.feeInput-r.fee;
    check(st::valid(r)&&st::decode(st::encode(r)).has_value(),"exact integer review roundtrip");
    auto bind=st::signDraft(alice.env,alice.code,r);
    check(bind&&st::verify(r,*bind,false)&&!st::verify(r,*bind,true)&&bind->wire[0]==7&&bind->wire.size()==qint64(st::weight(r)),"v7 PQ draft requires classical countersignature");
    check(!st::signDraft(alice.env,bob.code,r)&&!st::signDraft(bob.env,bob.code,r),"wrong code or owner refused");
    auto bad=alice.env;bad[50]^=1;check(!st::signDraft(bad,alice.code,r),"tampered encrypted backup refused");
    auto wrong=r;wrong.genesis[0]^=1;check(!st::valid(wrong)&&!st::signDraft(alice.env,alice.code,wrong),"foreign genesis refused");
    wrong=r;wrong.reward++;check(!st::valid(wrong),"wrong promised reward refused");
    wrong=r;wrong.unlock++;check(!st::valid(wrong),"changed maturity refused");
    wrong=r;wrong.output++;check(!st::valid(wrong),"fee change inflation refused");
    wrong=r;wrong.feeTx=wrong.stake;check(!st::valid(wrong),"stake cannot be its own fee output");
    wrong=r;wrong.fee=r.feeInput;wrong.output=0;check(!st::valid(wrong),"fee cannot consume whole output");
    wrong=r;wrong.fee++;wrong.output--;check(!st::verify(wrong,*bind,false),"changed conserved fee cannot reuse signature");
    wrong=r;wrong.stakeIndex++;check(!st::verify(wrong,*bind,false),"changed stake outpoint cannot reuse signature");
    wrong=r;wrong.feeIndex++;check(!st::verify(wrong,*bind,false),"changed fee outpoint cannot reuse signature");
    wrong=r;wrong.classicalOwner[0]^=1;check(!st::verify(wrong,*bind,false),"changed classical owner cannot reuse signature");
    // This is a structure-only test, NOT a valid native classical signature.
    // The full two-node GUI test authenticates the real native countersignature.
    auto structural=*bind;const auto first=structural.wire.indexOf(QByteArray(64,0));check(first>0,"zero classical witness located");
    structural.wire[first]=1;structural.txid=id(structural.wire);
    check(st::exactCountersign(r,*bind,structural),"adapter accepts only classical signature slot change");
    auto altered=structural;altered.wire[altered.wire.size()-5]^=1;altered.txid=id(altered.wire);
    check(!st::exactCountersign(r,*bind,altered),"altered output after countersign refused");
    st::Review claim=r;claim.binding=false;claim.mature=true;claim.feeTx.clear();claim.feeIndex=0;claim.feeInput=0;claim.output=claim.principal+claim.reward-claim.fee;
    auto paid=st::signDraft(alice.env,alice.code,claim);
    check(paid&&st::verify(claim,*paid,true)&&paid->wire[0]==8,"v8 claim verifies without legacy key");
    auto early=claim;early.mature=false;early.output=early.principal-early.fee;
    auto earlyTx=st::signDraft(alice.env,alice.code,early);
    check(earlyTx&&st::verify(early,*earlyTx,true)&&!st::verify(claim,*earlyTx,true),"early amount forfeits interest and differs from mature claim");
    wrong=claim;wrong.output++;check(!st::valid(wrong),"one atom payout inflation refused");
    for(qsizetype offset:{qsizetype(0),qsizetype(3),qsizetype(35),qsizetype(150),qsizetype(3200),paid->wire.size()-3}){
        auto badTx=*paid;badTx.wire[offset]^=1;badTx.txid=id(badTx.wire);check(!st::verify(claim,badTx,true),"altered signed claim refused even with recomputed id");
    }
    const auto dir=root+"/queue";check(QDir().mkpath(dir),"private queue directory");
    const auto owner=st::hex(alice.owner);
    st::Journal journal(dir,address,owner);st::Record record{claim,*paid};
    check(!journal.exists()&&journal.persist(record)&&journal.exists(),"signed bytes durably persisted");
    auto stored=journal.load();check(stored&&stored->tx.wire==paid->wire&&st::encode(stored->review)==st::encode(claim),"restart loads exact transaction and terms");
    check(journal.persist(record),"identical repeat persistence idempotent");
    check(!journal.persist({early,*earlyTx}),"different signed transaction cannot overwrite pending record");
    check(!st::Journal(dir,"different-address",owner).load()&&!st::Journal(dir,address,st::hex(bob.owner)).load(),"wrong wallet or PQ owner cannot resume");
    check(journal.archive(record)&&!journal.exists()&&QFile::exists(dir+"/pq-stake-"+st::hex(paid->txid)+".json"),"confirmed transaction archived");
    check(journal.persist(record),"new pending record fixture");
    const auto path=dir+"/pq-stake-pending.json";
    QFile f(path);check(f.open(QIODevice::WriteOnly|QIODevice::Truncate)&&f.write("{}")==2,"corrupted journal fixture");f.close();
    check(journal.exists()&&!journal.load()&&!journal.persist(record),"corrupted journal fails closed");
    check(QFile::remove(path)&&QFile::link(root+"/a.cathpq",path)&&journal.exists()&&!journal.load()&&!journal.persist(record),"symlink queue refused");
}
}
int main(int argc,char **argv){
    QCoreApplication a(argc,argv);a.setOrganizationName("CATH-stake-QA");a.setApplicationName("Stake-adapter");
    QTemporaryDir d;if(!d.isValid())return 1;
    QStandardPaths::setTestModeEnabled(true);QSettings::setDefaultFormat(QSettings::IniFormat);QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,d.path());
    try{run(d.path());std::printf("%d stake-adapter and journal checks passed.\n",count);return 0;}
    catch(const std::exception &e){std::fprintf(stderr,"FAIL %s\n",e.what());return 1;}
}
