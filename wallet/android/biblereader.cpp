#include "biblereader.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>

QString BibleReader::assetBase() const
{
#ifdef Q_OS_ANDROID
    return QStringLiteral("assets:/biblia/");
#else
    return QStringLiteral("qrc:/biblia/");
#endif
}

QVariantMap BibleReader::edition(const QString &language) const
{
    if (language != "cs" && language != "en" && language != "de")
        return {};
#ifdef Q_OS_ANDROID
    const QString base = assetBase();
#else
    const QString base = QStringLiteral(":/biblia/");
#endif
    QFile file(base + language + ".json");
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(file.readAll()).object().toVariantMap();
}

QPoint BibleReader::savedPlace() const
{
    return QSettings().value("bible/readingPlace", QPoint(1, 0)).toPoint();
}

void BibleReader::remember(int book, int chapter) const
{
    QSettings().setValue("bible/readingPlace", QPoint(book, chapter));
}
