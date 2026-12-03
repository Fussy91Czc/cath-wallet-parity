#pragma once

#include <QObject>
#include "classicalgorithm.h"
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
               int cpuLimitPercent,
               int mobileProfile = 0, cath_classic::Algorithm algorithm = cath_classic::Algorithm::RandomX);
    void stop();

signals:
    void started();
    void stopped();
    void stats(double hashRate, int acceptedShares, int rejectedShares);
    void status(const QString &text);
    void notice(const QString &message, const QString &detail);
    void error(const QString &text);
    void preparationChanged(bool preparing, int percent);
    void runtimeChanged(const QString &memoryMode, bool jit, int duty, int threads, const QString &detail);
    void deviceStateChanged(int thermalStatus);
    void safetyStopped(const QString &reason);

private:
    class Impl;
    std::unique_ptr<Impl> m_impl;
};
