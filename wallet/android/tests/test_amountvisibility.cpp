#include "preferences.h"
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QTemporaryDir>
#include <QQuickItem>
#include <QQuickWindow>
#include <QtTest/QTest>
#include <memory>

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName("CATH-QA");
    app.setApplicationName("AmountVisibility");
    QTemporaryDir isolated;
    if (!isolated.isValid()) return 1;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, isolated.path());
    QQmlApplicationEngine engine;
    Preferences store(engine);
    QQmlComponent component(&engine, QUrl::fromLocalFile(
        QStringLiteral(CATH_QML_DIR "/PostQuantumVisibility.qml")));
    std::unique_ptr<QObject> object(component.createWithInitialProperties(
        {{"preferenceStore", QVariant::fromValue<QObject*>(&store)}, {"walletAddress", "wallet-A"}}));
    if (!object) { qCritical() << component.errors(); return 1; }
    auto *panel = qobject_cast<QQuickItem *>(object.get());
    auto *privateChoice = object->findChild<QQuickItem *>("pqVisibilityPrivate");
    auto *publicChoice = object->findChild<QQuickItem *>("pqVisibilityPublic");
    auto *clear = object->findChild<QQuickItem *>("pqVisibilityClear");
    if (!panel || !privateChoice || !publicChoice || !clear) return 1;
    QQuickWindow window;
    window.resize(320, 780);
    panel->setParentItem(window.contentItem());
    panel->setWidth(310);
    window.show();
    QCoreApplication::processEvents();
    auto click = [&](QQuickItem *item) {
        const QPoint point = item->mapToScene(item->boundingRect().center()).toPoint();
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, point);
        QCoreApplication::processEvents();
    };
    const auto checked = [](QQuickItem *item) { return item->property("checked").toBool(); };
    if (checked(publicChoice) || checked(privateChoice) || clear->isVisible()) return 2;
    for (auto row : {std::pair{"en", "Allow a public amount"},
                     std::pair{"de", "Öffentlichen Betrag zulassen"},
                     std::pair{"cs", "Povolit veřejnou částku"}}) {
        store.setLanguage(QString::fromLatin1(row.first));
        QCoreApplication::processEvents();
        if (publicChoice->property("text").toString() != QString::fromUtf8(row.second)) return 3;
        if (checked(publicChoice) || checked(privateChoice)) return 4;
    }
    click(publicChoice);
    if (!checked(publicChoice) || checked(privateChoice) || store.readAmountVisibility("wallet-A") != "public") return 5;
    Preferences reopened(engine);
    if (reopened.readAmountVisibility("wallet-A") != "public") return 6;
    object->setProperty("walletAddress", "wallet-B");
    if (checked(publicChoice) || checked(privateChoice)) return 7;
    click(privateChoice);
    if (!checked(privateChoice) || store.readAmountVisibility("wallet-B") != "private") return 8;
    object->setProperty("walletAddress", "wallet-A");
    if (!checked(publicChoice)) return 9;
    click(clear);
    if (checked(publicChoice) || checked(privateChoice) || !store.readAmountVisibility("wallet-A").isEmpty()) return 10;
    object->setProperty("walletAddress", "");
    if (publicChoice->isEnabled() || privateChoice->isEnabled() || store.writeAmountVisibility("", "public")) return 11;
    if (store.writeAmountVisibility("wallet-B", "unexpected") || reopened.readAmountVisibility("wallet-B") != "private") return 12;
    return 0;
}
