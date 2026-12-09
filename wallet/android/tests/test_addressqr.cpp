#include "../addressqr.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QDebug>
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    const QString a=QStringLiteral("C")+QString(94,u'A');
    const QString b=QStringLiteral("C")+QString(105,u'B');
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 1;
    for (const auto &address:{a,b}) {
        const auto qr=cath_qr::encode(address);
        const auto path=tmp.filePath("address.png");
        if (qr.isNull() || cath_qr::decode(qr)!=address || !qr.save(path) ||
            cath_qr::decodeFile(QUrl::fromLocalFile(path))!=address) return 2;
    }
    if (!cath_qr::encode("https://example.com").isNull() || !cath_qr::decode(QImage()).isEmpty() ||
        !cath_qr::decodeFile(QUrl("https://example.com/qr.png")).isEmpty()) return 3;
    qInfo()<<"QR 95/106-character round-trip and image-file decoding passed";
    return 0;
}
