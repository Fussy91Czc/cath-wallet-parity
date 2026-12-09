#include "../chainsnapshot.h"
#include <QCoreApplication>
#include <QFile>
#include <QSaveFile>
#include <QTextStream>

int main(int argc, char **argv) {
    QCoreApplication app(argc,argv);
    const auto a=app.arguments();
    if (a.size()!=6) return 2;
    const auto genesis=QByteArray::fromHex(a[5].toLatin1());
    QString error;
    cath_chain_snapshot::Manifest m;
    QSaveFile package(a[3]);
    package.setDirectWriteFallback(false);
    if (!package.open(QIODevice::WriteOnly) ||
        !cath_chain_snapshot::writeSnapshot(a[1],a[2],genesis,package,m,error) ||
        !package.commit()) {
        QTextStream(stderr)<<error<<Qt::endl;
        return 3;
    }
    QFile completed(a[3]);
    if (!completed.open(QIODevice::ReadOnly) ||
        !cath_chain_snapshot::stageSnapshot(completed,a[4],genesis,m,error)) {
        QTextStream(stderr)<<error<<Qt::endl;
        return 4;
    }
    QTextStream(stdout)<<m.height<<' '<<m.bytes<<' '<<m.tip.toHex()<<' '<<m.digest.toHex()<<Qt::endl;
    return 0;
}
