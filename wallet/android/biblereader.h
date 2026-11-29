#pragma once

#include <QObject>
#include <QPoint>
#include <QVariantMap>

class BibleReader final : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE QVariantMap edition(const QString &language) const;
    Q_INVOKABLE QPoint savedPlace() const;
    Q_INVOKABLE void remember(int book, int chapter) const;
    Q_INVOKABLE QString assetBase() const;
};
