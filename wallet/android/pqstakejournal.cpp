#include "pqstakejournal.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLockFile>
#include <QSaveFile>
#include <QUuid>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#endif
namespace cath_pq_stake_wallet {
namespace {
constexpr auto name="pq-stake-pending.json";
#ifdef Q_OS_WIN
bool flushDir(const QString &){return true;} // writes and renames use MOVEFILE_WRITE_THROUGH
bool writeDurable(const QString &dir,const QString &path,const QByteArray &raw){
    const auto temp=QDir::toNativeSeparators(QDir(dir).filePath(".pq-stake-"+QUuid::createUuid().toString(QUuid::WithoutBraces)));
    const auto dest=QDir::toNativeSeparators(path);
    auto t=reinterpret_cast<LPCWSTR>(temp.utf16()),d=reinterpret_cast<LPCWSTR>(dest.utf16());
    HANDLE fd=CreateFileW(t,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_WRITE_THROUGH,nullptr);
    if(fd==INVALID_HANDLE_VALUE)return false;
    DWORD written=0;
    const bool saved=WriteFile(fd,raw.constData(),DWORD(raw.size()),&written,nullptr)&&
        written==DWORD(raw.size())&&FlushFileBuffers(fd);
    const bool closed=CloseHandle(fd);
    if(!saved||!closed||!MoveFileExW(t,d,MOVEFILE_WRITE_THROUGH)){DeleteFileW(t);return false;}
    return true;
}
bool renameDurable(const QString &,const QString &from,const QString &to){
    const auto a=QDir::toNativeSeparators(from),b=QDir::toNativeSeparators(to);
    return MoveFileExW(reinterpret_cast<LPCWSTR>(a.utf16()),reinterpret_cast<LPCWSTR>(b.utf16()),MOVEFILE_WRITE_THROUGH)!=0;
}
#else
bool flushFd(int fd){int n;do{n=::fsync(fd);}while(n<0&&errno==EINTR);return n==0;}
bool flushDir(const QString &dir){
    int fd=::open(QFile::encodeName(dir).constData(),O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
    if(fd<0)return false;const bool ok=flushFd(fd);::close(fd);return ok;
}
bool writeDurable(const QString &dir,const QString &path,const QByteArray &raw){
    QSaveFile f(path);f.setDirectWriteFallback(false);
    return f.open(QIODevice::WriteOnly)&&f.setPermissions(QFileDevice::ReadOwner|QFileDevice::WriteOwner)&&
        f.write(raw)==raw.size()&&f.flush()&&flushFd(f.handle())&&f.commit()&&flushDir(dir);
}
bool renameDurable(const QString &dir,const QString &from,const QString &to){
    return QFile::rename(from,to)&&flushDir(dir);
}
#endif
bool safeDir(const QString &dir){const QFileInfo f(dir);return f.isAbsolute()&&f.isDir()&&!f.isSymLink();}
bool safeFile(const QString &path){const QFileInfo f(path);return f.isFile()&&!f.isSymLink()&&f.size()>0&&f.size()<=32768;}
bool same(const Record &a,const Record &b){return a.tx.txid==b.tx.txid&&a.tx.wire==b.tx.wire&&encode(a.review)==encode(b.review);}
std::optional<Record> read(const QString &dir,const QString &address,const QString &owner){
    const auto path=QDir(dir).filePath(name);if(!safeDir(dir)||!safeFile(path)||!flushDir(dir))return {};
    QFile f(path);if(!f.open(QIODevice::ReadOnly))return {};const auto raw=f.read(32769);
    if(raw.size()>32768||!f.atEnd()||f.error()!=QFileDevice::NoError)return {};
    QJsonParseError err;auto doc=QJsonDocument::fromJson(raw,&err);if(err.error!=QJsonParseError::NoError||!doc.isObject())return {};
    const auto o=doc.object();const auto r=decode(o["review"].toObject());const auto wire=o["wire"].toString();
    if(o["schema"].toInteger(-1)!=1||o["address"].toString()!=address||address.isEmpty()||!r||hex(r->owner)!=owner||
       wire.size()>16000||wire.size()%2)return {};
    Record result{*r,{strictHex(o["txid"].toString(),32),strictHex(wire,wire.size()/2)}};
    if(!verify(result.review,result.tx,true))return {};return result;
}
}
Journal::Journal(QString d,QString a,QString o):directory(std::move(d)),address(std::move(a)),owner(std::move(o)){}
bool Journal::exists() const {const QFileInfo f(QDir(directory).filePath(name));return f.exists()||f.isSymLink();}
std::optional<Record> Journal::load() const{
    if(!safeDir(directory))return {};
    QLockFile l(QDir(directory).filePath("pq-stake-queue.lock"));if(!l.tryLock(0))return {};
    return read(directory,address,owner);
}
bool Journal::persist(const Record &r) const {
    if(!safeDir(directory)||address.isEmpty()||hex(r.review.owner)!=owner||!verify(r.review,r.tx,true))return false;
    const QDir d(directory);QLockFile l(d.filePath("pq-stake-queue.lock"));if(!l.tryLock(0))return false;
    if(exists()){auto old=read(directory,address,owner);return old&&same(*old,r);}
    const auto raw=QJsonDocument(QJsonObject{{"schema",1},{"address",address},{"review",encode(r.review)},
        {"txid",hex(r.tx.txid)},{"wire",hex(r.tx.wire)}}).toJson(QJsonDocument::Compact);
    return writeDurable(directory,d.filePath(name),raw);
}
bool Journal::archive(const Record &r) const {
    if(!safeDir(directory))return false;const QDir d(directory);QLockFile l(d.filePath("pq-stake-queue.lock"));if(!l.tryLock(0))return false;
    auto old=read(directory,address,owner);if(!old||!same(*old,r))return false;
    const auto dest=d.filePath("pq-stake-"+hex(r.tx.txid)+".json");
    return !QFileInfo(dest).exists()&&!QFileInfo(dest).isSymLink()&&renameDurable(directory,d.filePath(name),dest);
}
}
