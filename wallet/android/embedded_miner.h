#pragma once

#include <QObject>
#include <QString>

#include <memory>

class EmbeddedMiner final : public QObject
{
    Q_OBJECT

public:
    explicit EmbeddedMiner(QObject *parent = nullptr);
    ~EmbeddedMiner() override;

    bool start(const QString &host,
               quint16 port,
               const QString &login,
               const QString &password,
               int threadCount,
               int cpuLimitPercent);
    void stop();

signals:
    void started();
    void stopped();
    void stats(double hashRate, int acceptedShares, int rejectedShares);
    void status(const QString &text);
    void notice(const QString &message, const QString &detail);
    void error(const QString &text);

private:
    class Impl;
    std::unique_ptr<Impl> m_impl;
};
