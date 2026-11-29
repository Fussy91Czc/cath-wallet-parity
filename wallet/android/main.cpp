#include "wallet.h"
#include "desktopstartup.h"
#include "confessional.h"
#include "walletupdates.h"
#include "biblereader.h"
#include "walletbooks.h"
#include "mining.h"
#include "preferences.h"
#include "devwallet.h"
#include "nativewallet.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDir>
#include <QFont>
#include <QGuiApplication>
#if defined(Q_OS_WIN)
#include <QIcon>
#endif
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTimer>

namespace {
bool require(bool accepted, const char *what)
{
    if (!accepted)
        qCritical("Layout check failed: %s", what);
    return accepted;
}

QQuickItem *findVisualItem(QQuickItem *item, const QString &name)
{
    if (item->objectName() == name)
        return item;
    for (auto *child : item->childItems()) {
        if (auto *found = findVisualItem(child, name))
            return found;
    }
    return nullptr;
}

void checkPages(QQuickWindow *window, int width, const QString &capture)
{
    auto *frame = window->findChild<QQuickItem *>("openBookFrame");
    auto *rail = window->findChild<QQuickItem *>("chapterPanel");
    auto *paper = window->findChild<QQuickItem *>("paper");
    auto *scroll = window->findChild<QQuickItem *>("pageScroll");
    auto *body = window->findChild<QQuickItem *>("pageBody");
    auto *title = window->findChild<QQuickItem *>("pageTitle");
    auto *field = window->findChild<QQuickItem *>("unlockPassword");
    bool ok = require(frame && rail && paper && scroll && body && title && field, "all items present");
    if (!ok) {
        QCoreApplication::exit(1);
        return;
    }

    ok &= require(frame->isVisible() && frame->width() <= width, "open book fits window");
    ok &= require(width >= 680 ? rail->isVisible() && rail->x() < paper->x() : !rail->isVisible(),
                  "wide navigation is visible and the mobile toolbar starts folded");
    ok &= require(body->width() <= scroll->width() && scroll->width() < paper->width(), "page stays inside viewport");
    ok &= require(field->width() <= body->width() && field->width() > 175 && field->height() >= 44,
                  "form field fits and has a touch target");
    ok &= require(title->property("text").toString() == QCoreApplication::translate("Main","Odeslat"), "chapter navigates");
    ok &= require(scroll->property("contentHeight").toReal() >= field->height(), "locked form can scroll");

    qInfo("Layout %dx%d  content=%d  field=%d  pages=%s", width, window->height(),
          qRound(scroll->width()), qRound(field->width()), width < 680 ? "single" : "spread");
    if (!capture.isEmpty())
        ok &= require(window->grabWindow().save(capture + "-open.png"), "open screenshot saved");
    QMetaObject::invokeMethod(window, "turnTo", Q_ARG(QVariant, 8));
    auto *activation = window->findChild<QQuickItem *>("stakingActivation");
    ok &= require(activation && activation->isVisible() && activation->property("text").toString().contains("10000"),
                  "staking activation is visible when locked");
    QMetaObject::invokeMethod(window, "turnTo", Q_ARG(QVariant, 7));
    auto *version = window->findChild<QQuickItem *>("installedWalletVersion");
    ok &= require(version && version->isVisible() &&
                      version->property("text").toString().contains(QCoreApplication::applicationVersion()),
                  "settings shows the installed version");
    ok &= require(window->findChild<QQuickItem *>("automaticWalletUpdates"),
                  "settings includes automatic wallet update checks");
    ok &= require(window->findChild<QQuickItem *>("mineAtWalletStart"), "settings offers starting mining at launch");
    if (window->findChild<QQuickItem *>("walletStartAtLogin") && QSysInfo::productType() == QStringLiteral("debian"))
        ok &= require(window->findChild<QQuickItem *>("walletStartAtLogin")->isVisible(), "desktop startup switch visible");
    QMetaObject::invokeMethod(window, "turnTo", Q_ARG(QVariant, 9));
    ok &= require(window->findChild<QQuickItem *>("confessionalRooms"), "Zpovednice loads its room picker");
    const auto *chat = findVisualItem(window->contentItem(), QStringLiteral("chapter9"));
    auto *altar = findVisualItem(window->contentItem(), QStringLiteral("chapter10"));
    ok &= require(chat && altar, "chat and altar are reachable from chapter navigation");
    if (altar)
        QMetaObject::invokeMethod(altar, "clicked");
    for (const auto *item : {"blessing", "sermon", "cleansing", "redemption", "candle"})
        ok &= require(findVisualItem(window->contentItem(), QStringLiteral("altar-") + QLatin1String(item)),
                      "altar offering is visible to a locked wallet");
    QMetaObject::invokeMethod(window, "closeBook");
    ok &= require(!window->property("bookOpened").toBool(), "close restores the cover");
    QCoreApplication::exit(ok ? 0 : 1);
}
}

int main(int argc, char **argv)
{
#if defined(Q_OS_ANDROID)
    qputenv("ANDROID_OPENSSL_SUFFIX", QByteArrayLiteral("_3"));
#endif
    QGuiApplication app(argc, argv);
#if defined(Q_OS_WIN)
    QGuiApplication::setWindowIcon(QIcon(QStringLiteral(":/cath-brand/cath-coin-logo.png")));
#endif
#if defined(Q_OS_WIN)
    QGuiApplication::setFont(QFont(QStringLiteral("Segoe UI")));
#elif defined(Q_OS_ANDROID)
    QGuiApplication::setFont(QFont(QStringLiteral("Roboto")));
#endif
    QCoreApplication::setApplicationName(QStringLiteral("CATH Wallet"));
    QCoreApplication::setApplicationVersion(QStringLiteral(CATH_WALLET_VERSION));
    QCoreApplication::setOrganizationName(QStringLiteral("Catholic Coin"));

    QCommandLineParser args;
    args.addHelpOption();
    args.addVersionOption();
    QCommandLineOption layout("layout-test", "Verify the wallet layout at this width.", "width");
    QCommandLineOption capture("capture", "Output prefix for layout screenshots.", "path");
    args.addOption(layout);
    args.addOption(capture);
    args.process(app);

    const auto dataPath = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (dataPath.isEmpty())
        return 1;
    Wallet wallet;
    DevWallet devnet(QDir(dataPath).filePath(QStringLiteral("cath-dev-key-v1.json")));
    const auto walletHome = QDir(dataPath).filePath(QStringLiteral("native-mainnet"));
    NativeWallet native(walletHome);
    WalletBooks walletBooks(walletHome, native);
    QQmlApplicationEngine engine;
    Mining mining;
    DesktopStartup desktopStartup;
    Confessional confessional;
    engine.rootContext()->setContextProperty(QStringLiteral("confessional"), &confessional);
    QObject::connect(&walletBooks, &WalletBooks::switching, &mining, &Mining::switchWallet);
    QObject::connect(&native, &NativeWallet::changed, &mining, [&] {
        mining.rememberAddress(native.property("address").toString());
    });
    engine.rootContext()->setContextProperty(QStringLiteral("desktopStartup"), &desktopStartup);
    engine.rootContext()->setContextProperty(QStringLiteral("walletBooks"), &walletBooks);
    BibleReader bibleReader;
    Preferences preferences(engine);
    WalletUpdates walletUpdates;
    engine.rootContext()->setContextProperty(QStringLiteral("walletUpdates"), &walletUpdates);
    engine.rootContext()->setContextProperty(QStringLiteral("bibleReader"), &bibleReader);
    engine.rootContext()->setContextProperty(QStringLiteral("preferences"), &preferences);
    engine.rootContext()->setContextProperty(QStringLiteral("mining"), &mining);
    engine.rootContext()->setContextProperty(QStringLiteral("nativeWallet"), &native);
    engine.rootContext()->setContextProperty(QStringLiteral("devnet"), &devnet);
    engine.rootContext()->setContextProperty(QStringLiteral("wallet"), &wallet);
    engine.loadFromModule("CathWallet", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;

    if (!args.isSet(layout))
        QTimer::singleShot(0, &mining, &Mining::startIfEnabled);

    if (args.isSet(layout)) {
        bool valid = false;
        const auto width = args.value(layout).toInt(&valid);
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        if (!valid || width < 300 || width > 2000 || !window)
            return 1;
        window->resize(width, width < 680 ? 720 : 780);
        const auto prefix = args.value(capture);

        QTimer::singleShot(180, &app, [window, width, prefix] {
            auto *closed = window->findChild<QQuickItem *>("closedBook");
            auto *button = window->findChild<QQuickItem *>("openBook");
            bool ok = require(closed && button && closed->isVisible(), "starts closed");
            if (ok)
                ok = require(button->height() >= 44 && button->mapToScene(QPointF(button->width(), 0)).x() <= width,
                             "cover button has a touch target and fits");
            if (ok && !prefix.isEmpty())
                ok = require(window->grabWindow().save(prefix + "-closed.png"), "cover screenshot saved");
            if (!ok) {
                QCoreApplication::exit(1);
                return;
            }
            QMetaObject::invokeMethod(window, "openBook");
            QTimer::singleShot(325, window, [window, width, prefix] {
                if (!require(window->property("bookOpened").toBool(), "cover opens")) {
                    QCoreApplication::exit(1);
                    return;
                }
                QMetaObject::invokeMethod(window, "turnTo", Q_ARG(QVariant, 4));
                if (!require(window->findChild<QQuickItem *>("revealHolyWords"), "native recovery chapter exists")) {
                    QCoreApplication::exit(1); return;
                }
                QMetaObject::invokeMethod(window, "turnTo", Q_ARG(QVariant, 1));
                QTimer::singleShot(80, window, [window, width, prefix] { checkPages(window, width, prefix); });
            });
        });
    }
    return app.exec();
}
