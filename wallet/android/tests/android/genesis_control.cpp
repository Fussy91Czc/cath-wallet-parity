// Entry point for the separate, disposable Android QA application.
#include "../../nativewallet.h"
#include <QDir>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>

int main(int argc, char** argv) {
    qputenv("ANDROID_OPENSSL_SUFFIX", "_3");
    QGuiApplication app(argc, argv);
    const auto home = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (!QDir().mkpath(home)) return 2;
    QTemporaryDir folder(home + "/genesis-qa-XXXXXX");
    if (!folder.isValid()) return 2;
    NativeWallet book(folder.path());
    QString password;
    for (int i = 0; i < 8; ++i) password += QString::number(QRandomGenerator::system()->generate(), 16);
    int stage = 0;
    QTimer drive;
    QObject::connect(&drive, &QTimer::timeout, &app, [&] {
        if (book.busy()) return;
        if (stage == 0) {
            ++stage;
            book.access(password);
        } else if (stage == 1) {
            if (!book.isOpen()) { qWarning("CATHGENESIS FAIL open"); app.exit(2); return; }
            book.signGenesisAddress("wrong");
            if (!book.property("genesisProof").toString().isEmpty()) { qWarning("CATHGENESIS FAIL password"); app.exit(2); return; }
            ++stage;
            book.signGenesisAddress(password);
            password.fill(QChar(0));
            password.clear();
        } else {
            const auto proof = book.property("genesisProof").toString().toUtf8();
            const auto obj = QJsonDocument::fromJson(proof).object();
            if (obj["message"].toString() != book.genesisMessage() ||
                obj["address"].toString() != book.property("address").toString() ||
                !obj["signature"].toString().startsWith("SigV2")) {
                qWarning("CATHGENESIS FAIL signature"); app.exit(2); return;
            }
            book.lock();
            if (!book.property("genesisProof").toString().isEmpty()) {
                qWarning("CATHGENESIS FAIL locking"); app.exit(2); return;
            }
            qInfo("CATHGENESIS PASS %s", proof.constData());
            drive.stop();
            app.exit(0);
        }
    });
    QTimer::singleShot(160000, &app, [&] { qWarning("CATHGENESIS FAIL timeout"); app.exit(2); });
    drive.start(300);
    return app.exec();
}
