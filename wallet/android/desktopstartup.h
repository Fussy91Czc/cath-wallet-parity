#pragma once

#include <QObject>
#include <QString>

class DesktopStartup final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool supported READ supported CONSTANT)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    using QObject::QObject;
    bool supported() const;
    bool enabled() const;
    QString error() const { return lastError; }
    void setEnabled(bool enabled);
signals:
    void changed();
private:
    QString lastError;
};
