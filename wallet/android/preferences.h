#pragma once
#include <QObject>
#include <QSettings>
#include <QTranslator>
class QQmlApplicationEngine;

class Preferences final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY languageChanged)
    Q_PROPERTY(bool screenshots READ screenshots WRITE setScreenshots NOTIFY screenshotsChanged)
    Q_PROPERTY(bool showProtectionReminder READ showProtectionReminder WRITE setShowProtectionReminder NOTIFY protectionReminderChanged)
public:
    explicit Preferences(QQmlApplicationEngine &engine);
    QString language() const { return m_language; }
    bool screenshots() const { return m_screenshots; }
    void setLanguage(const QString &code);
    void setScreenshots(bool allow);
    bool showProtectionReminder() const;
    void setShowProtectionReminder(bool enabled);
    Q_INVOKABLE QString readAmountVisibility(const QString &walletAddress) const;
    Q_INVOKABLE bool writeAmountVisibility(const QString &walletAddress, const QString &choice);
signals:
    void amountVisibilityChanged();
    void languageChanged();
    void screenshotsChanged();
    void protectionReminderChanged();
private:
    QQmlApplicationEngine &engine;
    QSettings settings;
    QTranslator translator;
    QString m_language;
    bool m_screenshots = false;
};
