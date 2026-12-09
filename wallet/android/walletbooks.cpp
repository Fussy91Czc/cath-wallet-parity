#include "walletbooks.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>

namespace {
constexpr qint64 MaxKeyBytes = 4 * 1024 * 1024;
const QString localKey = QStringLiteral("cath.keys");
const QString original = QStringLiteral("original");

QString backupPath(const QUrl &url) {
    if (url.isLocalFile()) return url.toLocalFile();
#ifdef Q_OS_ANDROID
    if (url.scheme() == "content") return url.toString(QUrl::FullyEncoded);
#endif
    return {};
}

QByteArray readFile(const QString &path, qint64 limit) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    const auto data = file.read(limit + 1);
    if (data.size() > limit || file.error() != QFileDevice::NoError || !file.atEnd()) return {};
    return data;
}

bool privateWrite(const QString &path, const QByteArray &data) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
#ifndef Q_OS_WIN
    if (!file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)) return false;
#endif
    return file.write(data) == data.size() && file.commit();
}

bool exportKey(const QUrl &url, const QByteArray &data) {
    const auto path = backupPath(url);
    if (path.isEmpty() || data.isEmpty()) return false;
    if (url.isLocalFile()) {
        if (!privateWrite(path, data)) return false;
    } else {
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
            file.write(data) != data.size() || !file.flush()) return false;
        file.close();
    }
    return readFile(path, MaxKeyBytes) == data;
}

bool validId(const QString &id) {
    static const QRegularExpression safe(QStringLiteral("^book-[A-Za-z0-9]{6,32}$"));
    return id == original || safe.match(id).hasMatch();
}
bool validAddress(const QString &address) {
    static const QRegularExpression addressPattern(QStringLiteral("^C[1-9A-HJ-NP-Za-km-z]{94}$"));
    return addressPattern.match(address).hasMatch();
}
}

struct WalletBooks::Job {
    QString mode, pass, words, address, initialAddress;
    quint64 epoch = 0;
    QUrl backup;
    std::unique_ptr<QTemporaryDir> directory;
    std::unique_ptr<NativeWallet> engine;
    bool finishing = false;
    ~Job() {
        pass.fill(QChar(0));
        words.fill(QChar(0));
    }
};

WalletBooks::WalletBooks(const QString &home, NativeWallet &current, QObject *parent)
    : QObject(parent), root(home), wallet(current) {
    const QString path = root.filePath("books.json");
    if (!QFileInfo::exists(path)) return;
    indexBytes = readFile(path, 1024 * 1024);
    const auto obj = QJsonDocument::fromJson(indexBytes).object();
    const auto selected = obj.value("active").toString();
    const auto list = obj.value("books").toArray();
    QSet<QString> ids, addresses;
    indexValid = obj.value("version").toInt() == 1 && !list.isEmpty();
    for (const auto &item : list) {
        const auto row = item.toObject();
        const auto id = row.value("id").toString(), addr = row.value("address").toString();
        if (!validId(id) || !validAddress(addr) || ids.contains(id) || addresses.contains(addr)) indexValid = false;
        ids.insert(id); addresses.insert(addr);
    }
    if (!indexValid || !ids.contains(selected) || !QFileInfo::exists(QDir(folder(selected)).filePath(localKey))) {
        indexValid = false;
        statusOnly(tr("Seznam peněženek se nepodařilo ověřit."));
        return;
    }
    books = list; active = selected;
    wallet.changeDirectory(folder(active));
}
WalletBooks::~WalletBooks() {
    if (job && job->engine) disconnect(job->engine.get(),nullptr,this,nullptr);
    job.reset();
}
QString WalletBooks::folder(const QString &id) const {
    return id == original ? root.absolutePath() : root.filePath("books/" + id);
}
bool WalletBooks::saveIndex(const QJsonArray &list, const QString &id) {
    QLockFile lock(root.filePath("books.lock"));
    if (!indexValid || !lock.tryLock(0)) return false;
    const QString path = root.filePath("books.json");
    if (QFileInfo::exists(path) != !indexBytes.isEmpty() || readFile(path,1024 * 1024) != indexBytes) return false;
    const QByteArray bytes = QJsonDocument(QJsonObject{{"version",1},{"active",id},{"books",list}}).toJson(QJsonDocument::Compact);
    if (!privateWrite(path,bytes)) return false;
    indexBytes = bytes; books = list; active = id;
    return true;
}
void WalletBooks::statusOnly(const QString &message) { notice = message; emit changed(); }
void WalletBooks::select(const QString &id) {
    if (busy() || wallet.busy() || id == active) return;
    if (!wallet.review().isEmpty()) { statusOnly(tr("Nejdřív dokonči nebo zruš rozpracovanou platbu.")); return; }
    for (const auto &entry : books) {
        if (entry.toObject().value("id").toString() != id) continue;
        if (!QFileInfo::exists(QDir(folder(id)).filePath(localKey)) || !saveIndex(books,id)) {
            statusOnly(tr("Výběr peněženky se nepodařilo uložit.")); return;
        }
        emit switching();
        wallet.changeDirectory(folder(id));
        statusOnly(tr("Vybraná peněženka je připravená k odemčení."));
        return;
    }
}
void WalletBooks::add(const QString &mode,const QString &password,const QString &input,const QUrl &backup) {
    if (busy() || wallet.busy()) return;
    if (!indexValid) { statusOnly(tr("Seznam peněženek se nepodařilo ověřit.")); return; }
    if (!wallet.review().isEmpty()) { statusOnly(tr("Nejdřív dokonči nebo zruš rozpracovanou platbu.")); return; }
    if ((wallet.exists() && !wallet.matchesPassword(password)) || (!wallet.exists() && password.size()<8)) {
        statusOnly(tr("Zkontroluj heslo peněženky.")); return;
    }
    if (mode!="random" && mode!="seed" && mode!="personal" && mode!="backup") return;
    const QString words = input.normalized(QString::NormalizationForm_C).simplified();
    if (mode=="seed" && words.split(' ',Qt::SkipEmptyParts).size()!=25) {
        statusOnly(tr("Zadej všech 25 slov nativní zálohy ve správném pořadí.")); return;
    }
    if (mode=="personal" || mode=="backup") {
        const QString path = backupPath(backup);
        if (words.isEmpty() || words.size()>2048 || path.isEmpty()) {
            statusOnly(tr("Vyber záložní soubor a zadej vlastní slova.")); return;
        }
        if (backup.isLocalFile()) {
            const QFileInfo dest(path);
            const auto realParent = dest.dir().canonicalPath();
            const auto rootDir = root.canonicalPath();
            if (!rootDir.isEmpty() && (realParent==rootDir || realParent.startsWith(rootDir+"/") || dest.isSymLink())) {
                statusOnly(tr("Vyber záložní soubor mimo složku peněženky.")); return;
            }
        }
    }
    if (!QDir().mkpath(root.filePath("books"))) { statusOnly(tr("Pro novou peněženku nelze vytvořit složku.")); return; }
    auto fresh = std::make_unique<Job>();
    fresh->directory = std::make_unique<QTemporaryDir>(root.filePath("books/book-XXXXXX"));
    if (!fresh->directory->isValid()) { statusOnly(tr("Pro novou peněženku nelze vytvořit složku.")); return; }
    fresh->mode=mode; fresh->pass=password; fresh->words=words; fresh->backup=backup;
    fresh->initialAddress=wallet.m_address; fresh->epoch=wallet.epoch;
    fresh->engine=std::make_unique<NativeWallet>(fresh->directory->path());
    job=std::move(fresh);
    statusOnly(tr("Připravuji peněženku…"));
    if (mode=="backup") {
        const auto encrypted = readFile(backupPath(backup),MaxKeyBytes);
        if (encrypted.isEmpty() || !privateWrite(job->engine->dir.filePath(localKey),encrypted)) {
            reject(tr("Záložní soubor se nepodařilo načíst.")); return;
        }
    }
    auto *engine=job->engine.get(); engine->m_busy=true;
    connect(engine,&NativeWallet::changed,this,[this,engine] {
        if (job && !job->finishing && !engine->m_busy && !engine->m_status.isEmpty())
            reject(tr("Místní jádro se nepodařilo otevřít."));
    });
    engine->start([this]{ run(); });
}
void WalletBooks::rpc(const QString &method,const QJsonObject &args,Result next) {
    job->engine->call(method,args,std::move(next),[this] {
        reject(tr("Jádro odmítlo operaci. Zkontroluj slova a vybranou zálohu."));
    });
}
void WalletBooks::run() {
    const auto mode=job->mode;
    const bool personal=mode=="personal" || mode=="backup";
    QJsonObject p{{"filename","cath"},{"password",personal ? job->words : job->pass}};
    QString method;
    if (mode=="backup") method="open_wallet";
    else if (mode=="seed") { method="restore_deterministic_wallet";p["seed"]=job->words;p["restore_height"]=0; }
    else { method="create_wallet";p["language"]="English"; }
    rpc(method,p,[this](QJsonObject){readAddress();});
}
void WalletBooks::readAddress() {
    rpc("get_address",{{"account_index",0}},[this](QJsonObject r){
        job->address=r.value("address").toString();
        if (!validAddress(job->address)) { reject(tr("Jádro nevrátilo nativní adresu CATH.")); return; }
        bool duplicate=job->address==job->initialAddress;
        for (const auto &b : books) duplicate |= b.toObject().value("address").toString()==job->address;
        if (duplicate) { reject(tr("Tuto adresu už máš mezi uloženými peněženkami.")); return; }
        if (job->mode=="backup" || job->mode=="personal") {
            rpc("query_key",{{"key_type","mnemonic"}},[this](QJsonObject r){
                if (r.value("key").toString().simplified().split(' ',Qt::SkipEmptyParts).size()!=25) {
                    reject(tr("Záloha neobsahuje nativní peněženku s 25 slovy."));return;
                }
                rpc("close_wallet",{},[this](QJsonObject){personalise();});
            });
        } else {
            rpc("close_wallet",{},[this](QJsonObject){verifyKey();});
        }
    });
}
void WalletBooks::personalise() {
    if (job->mode=="personal") {
        const auto encrypted=readFile(job->engine->dir.filePath(localKey),MaxKeyBytes);
        if (!exportKey(job->backup,encrypted)) { reject(tr("Uložení a kontrola záložního souboru se nezdařily.")); return; }
    }
    rpc("open_wallet",{{"filename","cath"},{"password",job->words}},[this](QJsonObject) {
        rpc("change_wallet_password",{{"old_password",job->words},{"new_password",job->pass}},[this](QJsonObject){
            rpc("set_attribute",{{"key","cath.personal.words.v1"},{"value",job->words}},[this](QJsonObject){
                rpc("store",{},[this](QJsonObject){rpc("close_wallet",{},[this](QJsonObject){verifyKey();});});
            });
        });
    });
}
void WalletBooks::verifyKey() {
    rpc("open_wallet",{{"filename","cath"},{"password",job->pass}},[this](QJsonObject){
        rpc("get_address",{{"account_index",0}},[this](QJsonObject r){
            if (r.value("address").toString()!=job->address) { reject(tr("Ověření nové peněženky selhalo.")); return; }
            rpc("close_wallet",{},[this](QJsonObject){QTimer::singleShot(0,this,[this]{if(job && !job->finishing) commit();});});
        });
    });
}
void WalletBooks::commit() {
    if (wallet.epoch!=job->epoch || wallet.m_address!=job->initialAddress || wallet.busy() || !wallet.review().isEmpty()) {
        reject(tr("Stav původní peněženky se změnil. Otevři ji a zkus to znovu.")); return;
    }
    QJsonArray list=books;
    if (list.isEmpty() && validAddress(job->initialAddress)) list.append(QJsonObject{{"id",original},{"address",job->initialAddress}});
    const QString id=QFileInfo(job->directory->path()).fileName();
    list.append(QJsonObject{{"id",id},{"address",job->address},{"personal",job->mode=="personal" || job->mode=="backup"}});
    if (!validId(id) || !saveIndex(list,id)) { reject(tr("Výběr peněženky se nepodařilo uložit.")); return; }
    job->directory->setAutoRemove(false);
    QString password=job->pass;
    // Only keys generated by this job are new; seed and file imports are not.
    const QString newlyCreatedAddress=(job->mode=="random" || job->mode=="personal") ? job->address : QString();
    disconnect(job->engine.get(),nullptr,this,nullptr);
    job.reset();
    emit switching();
    wallet.changeDirectory(folder(id));
    wallet.accessInternal(password,{},newlyCreatedAddress);password.fill(QChar(0));
    statusOnly(tr("Nová peněženka je vybraná."));
    emit added();
}
void WalletBooks::reject(const QString &message) {
    if (!job || job->finishing) return;
    job->finishing=true;
    QTimer::singleShot(0,this,[this,message]{
        disconnect(job->engine.get(),nullptr,this,nullptr);
        job.reset(); statusOnly(message);
    });
}
