#include "chainsnapshotandroid.h"
#include "chainsnapshot.h"
#include "cathnetwork.h"
#include "cathnode.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJniEnvironment>
#include <QJniObject>
#include <QLockFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <memory>
#include <unistd.h>

namespace {
bool picked(const QUrl &url) {
    return url.isValid() && url.scheme()==QStringLiteral("content") &&
        !url.host().isEmpty() && url.toEncoded().size()<=4096;
}
bool openPicked(QFile &f, const QUrl &url, bool out) {
    if (!picked(url)) return false;
    const auto context=QNativeInterface::QAndroidApplication::context();
    const auto location=QJniObject::fromString(url.toString(QUrl::FullyEncoded));
    const jint fd=QJniObject::callStaticMethod<jint>("eu/lajkto/cathwallet/ChainSnapshotDocuments",
        "open", "(Landroid/content/Context;Ljava/lang/String;Z)I", context.object(), location.object(), jboolean(out));
    const auto mode=out ? QIODevice::ReadWrite : QIODevice::ReadOnly;
    if (fd<0) return false;
    if (!f.open(fd,mode,QFileDevice::AutoCloseHandle)) { ::close(fd); return false; }
    return true;
}
bool stablePrivateDir(const QString &dir) {
    if (!QDir().mkpath(dir)) return false;
    const QFileInfo f(dir);
    return f.isDir() && !f.isSymLink();
}
}

CathChainSnapshotAndroid::CathChainSnapshotAndroid(CathNodeHost &node, QObject *parent)
  : QObject(parent), m_node(node) {
    const auto app=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (!app.isEmpty()) {
        m_scratch=QDir(app).filePath("chain-snapshot-work");
        m_quarantine=QDir(app).filePath("chain-snapshot-quarantine");
    }
}
bool CathChainSnapshotAndroid::staged() const {
    if (m_quarantine.isEmpty()) return false;
    const QFileInfo f(QDir(m_quarantine).filePath("chain-package.staged"));
    return f.isFile() && !f.isSymLink();
}
void CathChainSnapshotAndroid::exportDocument(const QUrl &uri) { transfer(uri,true); }
void CathChainSnapshotAndroid::stageDocument(const QUrl &uri) { transfer(uri,false); }
void CathChainSnapshotAndroid::discardStaged() {
    if (m_busy || !staged() || QFileInfo(m_quarantine).isSymLink()) return;
    if (QFile::remove(QDir(m_quarantine).filePath("chain-package.staged")))
        m_status=tr("Odložená kopie smazána. Běžící uzel se nezměnil.");
    else m_status=tr("Odloženou kopii nelze smazat.");
    emit changed();
}
void CathChainSnapshotAndroid::transfer(const QUrl &uri, bool output) {
    if (m_busy) return;
    if (!picked(uri) || m_scratch.isEmpty() || m_quarantine.isEmpty() || !m_node.bundledNode()) {
        m_status=tr("Vyber dokument přes systémový výběr Androidu.");
        emit changed(); return;
    }
    if (output && !m_node.ready()) {
        m_status=tr("Export vyžaduje spuštěný ověřený a synchronizovaný vlastní uzel.");
        emit changed(); return;
    }
    const auto root=QDir(m_node.dataDirectory()).filePath("lmdb");
    const auto scratch=m_scratch, quarantine=m_quarantine;
    const QByteArray genesis=QByteArray::fromHex(cath_mainnet::genesis);
    auto result=std::make_shared<QString>();
    auto *worker=QThread::create([uri,output,root,scratch,quarantine,genesis,result] {
        cath_chain_snapshot::Manifest metadata; QString reason;
        QFile document;
        if (!output) {
            if (!stablePrivateDir(quarantine) || !openPicked(document,uri,false))
                reason=tr("Vybraný dokument nebo interní úložiště nelze otevřít.");
            else if (cath_chain_snapshot::stageSnapshot(document,quarantine,genesis,metadata,reason)) {
                *result=tr("Soubor prošel kontrolou formátu a kontrolního součtu (blok %1). Zůstává oddělený; běžící řetězec se nezměnil.").arg(metadata.height);
                return;
            }
        } else if (!stablePrivateDir(scratch)) reason=tr("Soukromou pracovní složku nelze otevřít.");
        else {
            const auto lockfile=QDir(scratch).filePath("operation.lock");
            QLockFile lock(lockfile);
            if (QFileInfo(lockfile).isSymLink() || !lock.tryLock(0)) {
                *result=tr("Už probíhá export řetězce.");
                return;
            }
            // Previous Android force-stop may have prevented temporary-file destructors.
            // Only private directories created by this feature are candidates.
            QDir work(scratch);
            for (const auto &name: work.entryList({"snapshot-copy-*","snapshot-clean-*","document-*"},
                                                 QDir::Dirs|QDir::NoSymLinks|QDir::NoDotAndDotDot))
                if (!QDir(work.filePath(name)).removeRecursively()) {
                    *result=tr("Nedokončený soukromý export nelze bezpečně uklidit.");
                    return;
                }
            QTemporaryDir tmp(work.filePath("document-XXXXXX"));
            QFile file(QDir(tmp.path()).filePath("chain.cathchain"));
            if (!tmp.isValid() || !file.open(QIODevice::ReadWrite))
                reason=tr("Interní dočasný soubor nelze otevřít.");
            else if (cath_chain_snapshot::writeSnapshot(root,scratch,genesis,file,metadata,reason)) {
                if (!file.flush() || !file.seek(0) || !openPicked(document,uri,true) ||
                    document.isSequential() || document.size()!=0 || !document.seek(0)) {
                    reason=tr("Cílový dokument není prázdný nebo jeho poskytovatel nepodporuje ověřitelný zápis.");
                } else {
                    qint64 done=0;
                    while (done<file.size()) {
                        const auto block=file.read(1024*1024);
                        if (block.isEmpty() || document.write(block)!=block.size()) break;
                        done+=block.size();
                    }
                    const bool written=done==file.size() && document.flush() && ::fsync(document.handle())==0;
                    document.close();
                    cath_chain_snapshot::Manifest check;
                    if (written && openPicked(document,uri,false) &&
                        cath_chain_snapshot::checkTransport(document,genesis,check,reason) && check.digest==metadata.digest) {
                        *result=tr("Ověřený CATH řetězec exportován do bloku %1. Peněženka ani klíče se neukládaly.").arg(metadata.height);
                        return;
                    }
                    reason=tr("Export zůstal neúplný nebo ověření zápisu selhalo. Nepoužívej cílový soubor.");
                }
            }
        }
        *result=reason.isEmpty() ? tr("Akci se nepodařilo bezpečně dokončit.") : reason;
    });
    m_busy=true;
    m_status=output ? tr("Kopíruji a ověřuji řetězec…") : tr("Ověřuji vybraný soubor…");
    connect(worker,&QThread::finished,this,[this,result] {
        m_busy=false; m_status=*result; emit changed();
    });
    connect(worker,&QThread::finished,worker,&QObject::deleteLater);
    worker->start();
    emit changed();
}
