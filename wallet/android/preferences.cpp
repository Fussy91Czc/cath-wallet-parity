#include "preferences.h"
#include <QCoreApplication>
#include <QLocale>
#include <QQmlApplicationEngine>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#endif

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
