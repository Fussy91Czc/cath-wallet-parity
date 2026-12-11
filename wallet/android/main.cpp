#include "wallet.h"
#include "mobiletools.h"
#ifdef Q_OS_ANDROID
#include <QJniObject>
#endif
#include "walletads.h"
#include "desktopstartup.h"
#include "confessional.h"
#include "walletupdates.h"
#include "biblereader.h"
#include "walletbooks.h"
#include "mining.h"
#include "preferences.h"
#include "pqsetup.h"
#include "cathnetwork.h"
#ifdef CATH_WALLET_PQ_TRANSFER_SUPPORT
#include "pqmigration.h"
#include "pqpayment.h"
#include "pqstatusbadge.h"
#ifdef CATH_WALLET_PQ_STAKE_SUPPORT
#include "pqstake.h"
#endif
#endif
#include "devwallet.h"
#include "nativewallet.h"
#include "cathnode.h"
#include "localexplorer.h"
#include "cathpeer.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDir>
#include <QFont>
#include <QGuiApplication>
#if defined(Q_OS_WIN)
#include <QIcon>
#endif
#include <QQmlApplicationEngine>
#if defined(Q_OS_ANDROID) && defined(CATH_EXPERIMENTAL_CHAIN_SNAPSHOT)
#include "chainsnapshotandroid.h"
#endif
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
    for (const auto *name : {"sendRecipient", "sendAmount", "sendVariableSymbol", "recordPaymentVoice", "attachPaymentMp3",
                             "receiveVariableSymbol", "registerPaymentVoice"})
        ok &= require(findVisualItem(window->contentItem(), QLatin1String(name)), "payment control exists in the actual page");


    qInfo("Layout %dx%d  content=%d  field=%d  pages=%s", width, window->height(),
          qRound(scroll->width()), qRound(field->width()), width < 680 ? "single" : "spread");
    if (!capture.isEmpty())
        ok &= require(window->grabWindow().save(capture + "-open.png"), "open screenshot saved");
    QMetaObject::invokeMethod(window, "turnTo", Q_ARG(QVariant, 8));
    auto *activation = window->findChild<QQuickItem *>("stakingActivation");
    ok &= require(activation && activation->isVisible() && activation->property("text").toString().contains(QString::number(cath_mainnet::staking_height)),
                  "staking activation is visible when locked");
    QMetaObject::invokeMethod(window, "turnTo", Q_ARG(QVariant, 7));
    auto *version = window->findChild<QQuickItem *>("installedWalletVersion");
    ok &= require(version && version->isVisible() &&
                      version->property("text").toString().contains(QCoreApplication::applicationVersion()),
                  "settings shows the installed version");
    ok &= require(window->findChild<QQuickItem *>("automaticWalletUpdates"),
                  "settings includes automatic wallet update checks");
    ok &= require(window->findChild<QQuickItem *>("mineAtWalletStart"), "settings offers starting mining at launch");
    auto *protectionEntry = window->findChild<QQuickItem *>("openPostQuantumProtection");
    auto *protection = window->findChild<QObject *>("postQuantumProtection");
    ok &= require(protectionEntry && protectionEntry->isVisible() && protection,
                  "settings always exposes post-quantum protection");
    if (protectionEntry && protection) {
        QMetaObject::invokeMethod(protectionEntry, "clicked");
        ok &= require(protection->property("visible").toBool(), "settings opens protection manually");
        auto *backupEntry = window->findChild<QQuickItem *>("openPqBackupWizard");
        ok &= require(backupEntry && !backupEntry->isEnabled(), "a locked wallet cannot start recovery setup");
        QMetaObject::invokeMethod(protection, "close");
    }
    if (window->findChild<QQuickItem *>("walletStartAtLogin") && QSysInfo::productType() == QStringLiteral("debian"))
        ok &= require(window->findChild<QQuickItem *>("walletStartAtLogin")->isVisible(), "desktop startup switch visible");
    auto *adsSettings = window->findChild<QQuickItem *>("openAdsSettings");
    ok &= require(adsSettings && adsSettings->isVisible(), "settings exposes advertising");
    if (adsSettings) QMetaObject::invokeMethod(adsSettings, "clicked");
    ok &= require(window->property("page").toInt() == 11 &&
                  window->findChild<QQuickItem *>("receiveCathAds"), "settings ad button opens advertising");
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
    if (width < 680) {
        auto *toggle = window->findChild<QQuickItem *>("toolbarToggle");
        if (toggle && !rail->isVisible()) QMetaObject::invokeMethod(toggle, "clicked");
    }
    auto *adsButton = findVisualItem(window->contentItem(), QStringLiteral("chapter11"));
    ok &= require(adsButton && adsButton->isVisible(), "advertising is reachable through the actual chapter menu");
    if (adsButton) QMetaObject::invokeMethod(adsButton, "clicked");
    ok &= require(window->property("page").toInt() == 11, "advertising chapter button navigates");
    ok &= require(window->findChild<QQuickItem *>("receiveCathAds") &&
                  window->findChild<QQuickItem *>("showCathAdsWhileLocked"),
                  "advertising preferences are available while the wallet is locked");
    QMetaObject::invokeMethod(window, "turnTo", Q_ARG(QVariant, 12));
    QCoreApplication::processEvents();
    auto *nodeStatus=findVisualItem(window->contentItem(),QStringLiteral("localNodeStatus"));
    auto *peerAddresses=findVisualItem(window->contentItem(),QStringLiteral("ownNodePeers"));
    auto *peerPort=findVisualItem(window->contentItem(),QStringLiteral("ownNodePeerPort"));
    ok &= require(nodeStatus && peerAddresses && peerPort, "own node page loads its actual controls");
    if(nodeStatus && peerAddresses && peerPort) {
        ok &= require(nodeStatus->width()>80 && nodeStatus->width()<=body->width()
                      && peerAddresses->width()>80 && peerAddresses->width()<=body->width()
                      && peerPort->width()>80 && peerPort->width()<=body->width() && peerPort->height()>=44,
                      "own node controls fit the mobile and desktop page");
    }
    if(!capture.isEmpty())ok &= require(window->grabWindow().save(capture+"-node.png"),"own node screenshot saved");
    QMetaObject::invokeMethod(window, "closeBook");
    ok &= require(!window->property("bookOpened").toBool(), "close restores the cover");
    QCoreApplication::exit(ok ? 0 : 1);
}
}

int main(int argc, char **argv)
{
#if defined(Q_OS_ANDROID)
    qputenv("QT_BLOCK_EVENT_LOOPS_WHEN_SUSPENDED",QByteArrayLiteral("0"));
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
#ifdef CATH_WALLET_PQ_MIGRATION_LAB
    QCommandLineOption labNode("lab3-node","Local LAB3 daemon port.","port");
    args.addOption(labNode);
#endif
    args.process(app);
#ifdef CATH_WALLET_PQ_MIGRATION_LAB
    bool validLabPort=false;
    const auto labPort=args.value(labNode).toUInt(&validLabPort);
    if(!validLabPort || labPort<1 || labPort>65535)return 2;
    QCoreApplication::setOrganizationName(QStringLiteral("CATH-LAB3"));
    QCoreApplication::setApplicationName(QStringLiteral("CATH Migration Rehearsal"));
#endif

    if (args.isSet(layout)) {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("CATH-Wallet-QA"));
        QCoreApplication::setApplicationName(QStringLiteral("CATH Layout"));
    }

    const auto dataPath = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (dataPath.isEmpty())
        return 1;
    Wallet wallet;
    WalletAds walletAds;
    DevWallet devnet(QDir(dataPath).filePath(QStringLiteral("cath-dev-key-v1.json")));
    const auto walletHome = QDir(dataPath).filePath(QStringLiteral("native-mainnet"));
    NativeWallet native(walletHome);
    QObject::connect(&native, &NativeWallet::voiceReceived, &wallet, &Wallet::playReceivedVoice);
    QObject::connect(&wallet,&Wallet::audioChanged,&native,[&] {
        native.setVoiceAudioBusy(wallet.recording() || wallet.playing());
    });
    QObject::connect(&native, &NativeWallet::closed, &wallet, &Wallet::clearVoice);
    WalletBooks walletBooks(walletHome, native);
    LocalExplorer localExplorer;
    QQmlApplicationEngine engine;
    Mining mining;
    DesktopStartup desktopStartup;
    CathNodeHost cathNodeHost;
    QObject::connect(&cathNodeHost, &CathNodeHost::rpcEndpointChanged,
                     &localExplorer, &LocalExplorer::setVerifiedEndpoint);
    engine.rootContext()->setContextProperty(QStringLiteral("localExplorer"), &localExplorer);
    CathPeer cathPeer;
#ifndef CATH_WALLET_PQ_MIGRATION_LAB
    QObject::connect(&cathNodeHost, &CathNodeHost::localEndpointChanged,
                     &native, &NativeWallet::setLocalNodeEndpoint);
#endif
    QObject::connect(&cathNodeHost, &CathNodeHost::rpcEndpointChanged,
                     &cathPeer, &CathPeer::setLocalEndpoint);
    QObject::connect(&cathPeer, &CathPeer::stateChanged,
                     &cathNodeHost, &CathNodeHost::setPeerState);
    QObject::connect(&cathPeer, &CathPeer::listenChanged,
                     &cathNodeHost, &CathNodeHost::setListenState);
    QObject::connect(&native, &NativeWallet::localTransactionQueued,
                     &cathPeer, &CathPeer::requestRelay);
    const auto configurePeer = [&cathPeer](const QStringList &peers, int port, bool share) {
        cathPeer.setPeers(peers);
        cathPeer.setListenPort(port);
        cathPeer.setShareEnabled(share);
    };
    QObject::connect(&cathNodeHost, &CathNodeHost::peerConfigurationChanged,
                     &cathPeer, configurePeer);
    configurePeer(cathNodeHost.peers(), cathNodeHost.listenPort(), cathNodeHost.shareEnabled());
    engine.rootContext()->setContextProperty(QStringLiteral("cathNodeHost"), &cathNodeHost);
#if defined(Q_OS_ANDROID) && defined(CATH_EXPERIMENTAL_CHAIN_SNAPSHOT)
    CathChainSnapshotAndroid chainSnapshot(cathNodeHost);
    engine.rootContext()->setContextProperty(QStringLiteral("chainSnapshot"), &chainSnapshot);
#else
    engine.rootContext()->setContextProperty(QStringLiteral("chainSnapshot"), QVariant::fromValue<QObject *>(nullptr));
#endif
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
    MobileTools mobile(native,walletBooks);
    PqSetup pqSetup;
    const auto updatePqWallet = [&] {
        pqSetup.setSession(native.isOpen() ? native.property("address").toString() : QString(), mobile.locked());
    };
    QObject::connect(&native, &NativeWallet::changed, &pqSetup, updatePqWallet);
    QObject::connect(&mobile, &MobileTools::changed, &pqSetup, updatePqWallet);
    QObject::connect(&native,&NativeWallet::newWalletCreated,&pqSetup,[&](const QString &address){
        updatePqWallet();
        if (pqSetup.unlocked()) {
            // Privacy-first default only for a genuinely newly generated identity.
            if (preferences.readAmountVisibility(address).isEmpty())
                preferences.writeAmountVisibility(address,QStringLiteral("private"));
            pqSetup.registerNewWallet(address);
        }
    });
    engine.rootContext()->setContextProperty(QStringLiteral("pqSetup"), &pqSetup);
#ifdef CATH_WALLET_PQ_TRANSFER_SUPPORT
    PqMigration pqMigration(native,pqSetup,preferences);
    QObject::connect(&app,&QGuiApplication::applicationStateChanged,&pqMigration,[&](Qt::ApplicationState s){
        // Activity inactivity is not a user cancellation: only the privacy lock
        // revokes spend access. The signed, bounded migration plan persists.
        if(s==Qt::ApplicationActive)pqMigration.applicationReturned();
    });
    PqPayment pqPayment(native,pqSetup,preferences);
    PqStatusBadge pqStatusBadge(native,pqSetup,[&pqMigration,&pqPayment]{
        const auto migration=pqMigration.view(),payment=pqPayment.view();
        return migration.value("busy").toBool()||migration.value("hasDraft").toBool()||
            payment.value("busy").toBool()||payment.value("reviewing").toBool()||payment.value("pending").toBool();
    });
    engine.rootContext()->setContextProperty(QStringLiteral("pqStatusBadge"),&pqStatusBadge);
    engine.rootContext()->setContextProperty(QStringLiteral("pqPayment"), &pqPayment);
    engine.rootContext()->setContextProperty(QStringLiteral("pqMigration"), &pqMigration);
#ifdef CATH_WALLET_PQ_MIGRATION_LAB
    native.setLocalNodeEndpoint(QStringLiteral("http://127.0.0.1:%1").arg(labPort));
#endif
#else
    engine.rootContext()->setContextProperty(QStringLiteral("pqStatusBadge"), QVariant::fromValue<QObject *>(nullptr));
    engine.rootContext()->setContextProperty(QStringLiteral("pqPayment"), QVariant::fromValue<QObject *>(nullptr));
    engine.rootContext()->setContextProperty(QStringLiteral("pqMigration"), QVariant::fromValue<QObject *>(nullptr));
#endif
#ifdef CATH_WALLET_PQ_STAKE_SUPPORT
    PqStake pqStake(native,pqSetup,preferences,pqMigration,pqPayment);
    engine.rootContext()->setContextProperty(QStringLiteral("pqStake"),&pqStake);
#else
    engine.rootContext()->setContextProperty(QStringLiteral("pqStake"),QVariant::fromValue<QObject *>(nullptr));
#endif
    engine.rootContext()->setContextProperty(QStringLiteral("mobile"),&mobile);
#ifdef Q_OS_ANDROID
    const auto backgroundSync=[&]{
        // A synchronized wallet or node must stay alive to handle the *next* block.
        // Biometric UI privacy is deliberately not part of this decision.
        const bool wanted=mobile.backgroundSyncEnabled() &&
                (native.isOpen() || cathNodeHost.busy() || cathNodeHost.running());
        const bool visible=app.applicationState()==Qt::ApplicationActive;
        QJniObject::callStaticMethod<void>("eu/lajkto/cathwallet/CathSyncService","run","(ZZ)V",
            jboolean(wanted),jboolean(visible));
    };
    QObject::connect(&native,&NativeWallet::syncChanged,&mobile,backgroundSync);
    QObject::connect(&native,&NativeWallet::changed,&mobile,backgroundSync);
    QObject::connect(&cathNodeHost,&CathNodeHost::changed,&mobile,backgroundSync);
    QObject::connect(&app,&QGuiApplication::applicationStateChanged,&mobile,backgroundSync);
    QObject::connect(&mobile,&MobileTools::backgroundSyncChanged,&mobile,backgroundSync);
    QObject::connect(&mobile,&MobileTools::backgroundSyncStopped,&mobile,[&]{
        // A notification Stop ends background work and disables local node auto-start.
        // Do not close an actively used wallet; the Settings switch merely drops the FGS.
        cathNodeHost.stop();
        if (native.isOpen() && (mobile.locked() || app.applicationState()!=Qt::ApplicationActive))
            native.lock();
    });
    QObject::connect(&mobile,&MobileTools::downloadFinished,&walletUpdates,&WalletUpdates::androidDownloadFinished);
#endif
    engine.rootContext()->setContextProperty(QStringLiteral("walletUpdates"), &walletUpdates);
    engine.rootContext()->setContextProperty(QStringLiteral("bibleReader"), &bibleReader);
    engine.rootContext()->setContextProperty(QStringLiteral("preferences"), &preferences);
    engine.rootContext()->setContextProperty(QStringLiteral("mining"), &mining);
    engine.rootContext()->setContextProperty(QStringLiteral("nativeWallet"), &native);
    engine.rootContext()->setContextProperty(QStringLiteral("devnet"), &devnet);
    engine.rootContext()->setContextProperty(QStringLiteral("wallet"), &wallet);
    engine.rootContext()->setContextProperty(QStringLiteral("walletAds"), &walletAds);
    QObject::connect(&native, &NativeWallet::changed, &walletAds, [&] { walletAds.setWalletOpen(native.isOpen()); });
    engine.loadFromModule("CathWallet", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;

    if (!args.isSet(layout)) {
        QTimer::singleShot(0, &mining, &Mining::startIfEnabled);
        QTimer::singleShot(0, &cathNodeHost, &CathNodeHost::startIfEnabled);
    }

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
    const int result = app.exec();
    qDeleteAll(engine.rootObjects());
    return result;
}
