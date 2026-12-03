#pragma once

#include "randomx_policy.h"
#include "randomx.h"

#include <QByteArray>
#include <QObject>
#include <QString>
#include <functional>
#include <memory>

namespace mobile_rx {

DeviceState readDeviceState();
QString reasonText(Reason reason);

struct Resources {
    randomx_flags flags = RANDOMX_FLAG_DEFAULT;
    randomx_cache *cache = nullptr;
    randomx_dataset *dataset = nullptr;
    Selection selection;
    bool jit = false;
    ~Resources();
    randomx_vm *createVm() const;
};

// One serial initializer per miner. A new allocation waits for every VM and
// queued result holding the previous Resources to release it. stop()/request()
// only signal cancellation; Argon2 cache initialization itself has no interrupt
// API, so cancellation is checked immediately after that call and between small
// dataset chunks. Neither operation blocks the Qt event loop.
class Preparation final {
public:
    using Snapshot = std::function<DeviceState()>;
    using Ready = std::function<void(quint64, std::shared_ptr<Resources>, QString)>;
    using Progress = std::function<void(quint64, int, QString)>;
    Preparation(QObject *context, Ready ready, Progress progress,
                Snapshot snapshot = readDeviceState);
    ~Preparation();
    void request(quint64 token, const QByteArray &seed, Profile profile,
                 int threads, int duty, bool forceLight, bool mobile);
    void cancel();
private:
    class Impl;
    std::unique_ptr<Impl> d;
};

} // namespace mobile_rx
