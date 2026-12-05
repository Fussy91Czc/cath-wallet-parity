#include "preferences.h"
#include <QCryptographicHash>
#include <QCoreApplication>
#include <QLocale>
#include <QQmlApplicationEngine>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#endif

namespace {
const QString protectionReminderKey = QStringLiteral("security/showPostQuantumReminder");
}

bool Preferences::showProtectionReminder() const
{
    return settings.value(protectionReminderKey, true).toBool();
}

void Preferences::setShowProtectionReminder(bool enabled)
{
    if (showProtectionReminder() == enabled) return;
    settings.setValue(protectionReminderKey, enabled);
    settings.sync();
    emit protectionReminderChanged();
}

namespace {
QString amountVisibilityKey(const QString &address)
{
    const auto digest = QCryptographicHash::hash(address.toUtf8(), QCryptographicHash::Sha256);
    return QStringLiteral("security/amountVisibility/v1/") + QString::fromLatin1(digest.toHex());
}

bool validAmountVisibility(const QString &value)
{
    return value == QStringLiteral("private") || value == QStringLiteral("public");
}
}

QString Preferences::readAmountVisibility(const QString &walletAddress) const
{
    if (walletAddress.isEmpty()) return {};
    QSettings local;
    local.setFallbacksEnabled(false);
    const auto choice = local.value(amountVisibilityKey(walletAddress)).toString();
    return local.status() == QSettings::NoError && validAmountVisibility(choice) ? choice : QString();
}

bool Preferences::writeAmountVisibility(const QString &walletAddress, const QString &choice)
{
    if (walletAddress.isEmpty() || (!choice.isEmpty() && !validAmountVisibility(choice))) return false;
    QSettings local;
    local.setFallbacksEnabled(false);
    const auto key = amountVisibilityKey(walletAddress);
    if (choice.isEmpty()) local.remove(key);
    else local.setValue(key, choice);
    local.sync();
    emit amountVisibilityChanged();
    return local.status() == QSettings::NoError && readAmountVisibility(walletAddress) == choice;
}

Preferences::Preferences(QQmlApplicationEngine &qml) : engine(qml)
{
#ifdef Q_OS_ANDROID
    m_screenshots = QJniObject::callStaticMethod<jboolean>(
        "eu/lajkto/cathwallet/CathActivity", "screenshotsAllowed", "()Z");
#endif
    QString code = settings.value("interface/language", QLocale::system().name().left(2)).toString();
    if (code != "en" && code != "de" && code != "cs") code = "cs";
    setLanguage(code);
}

void Preferences::setLanguage(const QString &code)
{
    if (code == m_language || (code != "cs" && code != "en" && code != "de")) return;
    QCoreApplication::removeTranslator(&translator);
    if (code != "cs" && translator.load(":/i18n/cath_" + code + ".qm"))
        QCoreApplication::installTranslator(&translator);
    m_language = code;
    settings.setValue("interface/language", code);
    QLocale::setDefault(QLocale(code));
#ifdef Q_OS_ANDROID
    QJniObject::callStaticMethod<void>("eu/lajkto/cathwallet/CathActivity", "setWalletLanguage",
        "(Ljava/lang/String;)V", QJniObject::fromString(code).object<jstring>());
#endif
    engine.setUiLanguage(code);
    engine.retranslate();
    emit languageChanged();
}

void Preferences::setScreenshots(bool allow)
{
    if (allow == m_screenshots) return;
#ifdef Q_OS_ANDROID
    QJniObject::callStaticMethod<void>("eu/lajkto/cathwallet/CathActivity",
                                       "allowScreenshots", "(Z)V", jboolean(allow));
#endif
    m_screenshots = allow;
    emit screenshotsChanged();
}
