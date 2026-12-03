#include "randomx_mobile.h"

#include <QMetaObject>
#ifdef Q_OS_ANDROID
#include <QCoreApplication>
#include <QJniEnvironment>
#include <QJniObject>
#endif
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace mobile_rx {

DeviceState readDeviceState()
{
    DeviceState state;
#ifdef Q_OS_ANDROID
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid()) return state;
#ifdef CATH_WALLET_VERSION
    constexpr auto clazz = "eu/lajkto/cathwallet/MiningDeviceState";
#else
    constexpr auto clazz = "eu/lajkto/lkctwallet/MiningDeviceState";
#endif
    const QJniObject values = QJniObject::callStaticObjectMethod(
        clazz, "snapshot", "(Landroid/content/Context;)[J", context.object<jobject>());
    QJniEnvironment env;
    if (env->ExceptionCheck()) { env->ExceptionClear(); return state; }
    if (!values.isValid()) return state;
    auto array = values.object<jlongArray>();
    if (env->GetArrayLength(array) != 5) return state;
    jlong v[5] = {};
    env->GetLongArrayRegion(array, 0, 5, v);
    if (env->ExceptionCheck()) { env->ExceptionClear(); return state; }
    if (v[0] <= 0 || v[1] < 0 || v[2] < 0) return state;
    state.total = std::uint64_t(v[0]);
    state.available = std::uint64_t(v[1]);
    state.threshold = std::uint64_t(v[2]);
    state.lowMemory = v[3] != 0;
    state.thermal = v[4] >= 0 && v[4] <= 6 ? int(v[4]) : -1;
#endif
    return state;
}

QString reasonText(Reason reason)
{
    switch (reason) {
    case Reason::MemoryUnavailable: return QStringLiteral("Údaje o dostupné paměti nejsou k dispozici. Těžba se nespustila.");
    case Reason::LowMemory: return QStringLiteral("Android hlásí nedostatek paměti. Těžba je zastavena.");
    case Reason::InsufficientMemory: return QStringLiteral("Pro RandomX nezbývá dost paměti s rezervou pro systém.");
    case Reason::Thermal: return QStringLiteral("Android hlásí silné přehřívání. Těžba je zastavena.");
    case Reason::FullMemoryFallback: return QStringLiteral("Pro celý dataset nezbývá dost paměti. Používám light režim.");
    case Reason::ThermalFallback: return QStringLiteral("Android omezuje výkon kvůli teplotě. Používám light režim při 25 %.");
    case Reason::SessionFallback: return QStringLiteral("Pro tuto relaci zůstává bezpečnější light režim.");
    default: return {};
    }
}

Resources::~Resources()
{
    if (dataset) randomx_release_dataset(dataset);
    if (cache) randomx_release_cache(cache);
}

randomx_vm *Resources::createVm() const
{
    // Secure JIT never maps a VM code page writable and executable together.
    // Large pages are intentionally not requested on Android: admission uses
    // ordinary memory and does not depend on privileges or reserved hugepages.
    return randomx_create_vm(flags, cache, dataset);
}

class Preparation::Impl {
public:
    struct Request {
        quint64 epoch = 0, token = 0;
        QByteArray seed;
        Profile profile = Profile::Auto;
        int threads = 1, duty = 35;
        bool forceLight = false, mobile = true;
    };

    Impl(QObject *owner, Ready completed, Progress updated, Snapshot read)
        : context(owner), ready(std::move(completed)), progress(std::move(updated)),
          snapshot(std::move(read)), thread([this] { loop(); }) {}
    ~Impl()
    {
        { std::lock_guard<std::mutex> guard(mutex); quitting = true; pending = false; ++epoch; }
        cv.notify_all();
        if (thread.joinable()) thread.join();
    }
    void request(Request value)
    {
        { std::lock_guard<std::mutex> guard(mutex); value.epoch = ++epoch; next = value; pending = true; }
        cv.notify_all();
    }
    void cancel()
    {
        { std::lock_guard<std::mutex> guard(mutex); ++epoch; pending = false; }
        cv.notify_all();
    }

private:
    bool cancelled(const Request &r) const { return quitting.load() || epoch.load() != r.epoch; }
    void notify(const Request &r, int percent, const QString &text)
    {
        if (cancelled(r)) return;
        const auto callback = progress;
        QMetaObject::invokeMethod(context, [callback, token=r.token, percent, text] {
            callback(token, percent, text);
        }, Qt::QueuedConnection);
    }
    void pause(const Request &r, std::chrono::microseconds duration)
    {
        std::unique_lock<std::mutex> guard(mutex);
        cv.wait_for(guard, duration, [this, &r] { return cancelled(r); });
    }

    std::shared_ptr<Resources> build(const Request &r, QString &detail)
    {
        const auto initial = snapshot();
        auto selection = select(r.profile, r.threads, r.duty, initial, r.forceLight, r.mobile);
        if (!selection.allowed) { detail = reasonText(selection.reason); return {}; }
        auto state = std::make_shared<Resources>();
        state->selection = selection;
        detail = reasonText(selection.reason);
        notify(r, 0, QStringLiteral("Připravuji RandomX cache…"));

        int supported = int(randomx_get_flags());
        int vmFlags = supported & int(RANDOMX_FLAG_HARD_AES);
        if (selection.jit && (supported & int(RANDOMX_FLAG_JIT)))
            vmFlags |= int(RANDOMX_FLAG_JIT) | int(RANDOMX_FLAG_SECURE);
        // Both pinned RandomX trees implement initCacheCompile as RW -> RX
        // (verified in dataset.cpp and the AArch64/x86 compiler backends).
        // The dataset initializer can therefore use its JIT without RWX pages.
        const auto portableCacheFlags = randomx_flags(supported & int(RANDOMX_FLAG_ARGON2));
        bool cacheJit = selection.full && selection.jit && (supported & int(RANDOMX_FLAG_JIT));
        state->cache = randomx_alloc_cache(randomx_flags(portableCacheFlags | (cacheJit ? RANDOMX_FLAG_JIT : RANDOMX_FLAG_DEFAULT)));
        if (!state->cache && cacheJit) {
            cacheJit = false;
            state->cache = randomx_alloc_cache(portableCacheFlags);
        }
        if (!state->cache) { detail = QStringLiteral("RandomX cache se nepodařilo vytvořit."); return {}; }
        if (cancelled(r)) return {};
        try {
            randomx_init_cache(state->cache, r.seed.constData(), std::size_t(r.seed.size()));
        } catch (const std::exception &) {
            if (!cacheJit) throw;
            // A device can reject executable mappings even when the CPU can
            // execute JIT code. Release first; retry the portable initializer.
            randomx_release_cache(state->cache); state->cache = nullptr;
            if (cancelled(r)) return {};
            state->cache = randomx_alloc_cache(portableCacheFlags);
            if (!state->cache) { detail = QStringLiteral("RandomX cache se nepodařilo vytvořit."); return {}; }
            randomx_init_cache(state->cache, r.seed.constData(), std::size_t(r.seed.size()));
        }
        if (cancelled(r)) return {};

        // Recheck after the cache is allocated. Charge only the remaining
        // dataset/scratchpad/overhead because availMem already excludes cache.
        if (r.mobile) {
            auto now = snapshot();
            if (now.thermal == 2) {
                selection.full = false;
                selection.duty = std::min(selection.duty, 25);
                selection.reason = Reason::ThermalFallback;
                selection.allocation = allocationBytes(false, selection.threads);
                state->selection = selection;
                detail = reasonText(Reason::ThermalFallback);
            }
            const auto remaining = selection.allocation - CacheBytes;
            if (pressure(now) || now.thermal >= 3 ||
                now.available - now.threshold - reserveBytes(now) < remaining) {
                detail = now.thermal >= 3 ? reasonText(Reason::Thermal) : reasonText(Reason::LowMemory);
                return {};
            }
        }
        if (selection.full) {
            const auto count = randomx_dataset_item_count();
            if (std::uint64_t(count) * RANDOMX_DATASET_ITEM_SIZE != DatasetBytes - 64) {
                detail = QStringLiteral("Parametry RandomX datasetu neodpovídají rx/0."); return {};
            }
            state->dataset = randomx_alloc_dataset(RANDOMX_FLAG_DEFAULT);
            if (!state->dataset) {
                state->selection.full = false;
                state->selection.duty = std::min(state->selection.duty, 35);
                state->selection.allocation = allocationBytes(false, state->selection.threads);
                state->selection.reason = Reason::FullMemoryFallback;
                detail = reasonText(Reason::FullMemoryFallback);
            } else {
                notify(r, 5, QStringLiteral("Připravuji celý RandomX dataset…"));
                auto lastCheck = std::chrono::steady_clock::now();
                int lastPercent = -1;
                constexpr unsigned long chunkItems = 16384; // 1 MiB, interruptible boundary
                for (unsigned long offset = 0; offset < count; offset += chunkItems) {
                    if (cancelled(r)) return {};
                    const auto began = std::chrono::steady_clock::now();
                    randomx_init_dataset(state->dataset, state->cache, offset, std::min(chunkItems, count-offset));
                    const auto now = std::chrono::steady_clock::now();
                    if (r.mobile && now - lastCheck >= std::chrono::milliseconds(500)) {
                        const auto device = snapshot();
                        if (pressure(device) || device.thermal >= 3) {
                            detail = device.thermal >= 3 ? reasonText(Reason::Thermal) : reasonText(Reason::LowMemory);
                            return {};
                        }
                        if (device.thermal == 2) {
                            // Moderate heat does not require another miner start. Drop the partially built full dataset
                            // before using the already initialized cache in light
                            // mode. No second dataset/cache is ever allocated.
                            randomx_release_dataset(state->dataset);
                            state->dataset = nullptr;
                            state->selection.full = false;
                            state->selection.duty = std::min(state->selection.duty, 25);
                            state->selection.reason = Reason::ThermalFallback;
                            state->selection.allocation = allocationBytes(false, state->selection.threads);
                            detail = reasonText(Reason::ThermalFallback);
                            notify(r, 99, detail);
                            break;
                        }
                        lastCheck = now;
                    }
                    const int percent = 5 + int((std::uint64_t(offset + std::min(chunkItems, count-offset))*94)/count);
                    if (percent != lastPercent) {
                        notify(r, percent, QStringLiteral("Připravuji celý RandomX dataset…"));
                        lastPercent = percent;
                    }
                    if (selection.duty < 100) {
                        const auto active = std::chrono::duration_cast<std::chrono::microseconds>(now-began).count();
                        pause(r, std::chrono::microseconds(active * (100-selection.duty) / selection.duty));
                    }
                }
                if (state->dataset) vmFlags |= int(RANDOMX_FLAG_FULL_MEM);
            }
        }
        if (cancelled(r)) return {};
        state->flags = randomx_flags(vmFlags);
        auto *probe = state->createVm();
        if (!probe && (vmFlags & int(RANDOMX_FLAG_JIT))) {
            vmFlags &= ~(int(RANDOMX_FLAG_JIT) | int(RANDOMX_FLAG_SECURE));
            state->flags = randomx_flags(vmFlags);
            probe = state->createVm();
        }
        if (!probe) { detail = QStringLiteral("RandomX VM se nepodařilo vytvořit."); return {}; }
        randomx_destroy_vm(probe);
        state->jit = (vmFlags & int(RANDOMX_FLAG_JIT)) != 0;
        if (selection.jit && !state->jit) {
            if (!detail.isEmpty()) detail += QLatin1Char('\n');
            detail += QStringLiteral("JIT není dostupné. Používám interpretovaný výpočet.");
        }
        notify(r, 100, QStringLiteral("RandomX je připraven."));
        return state;
    }

    void loop()
    {
        std::weak_ptr<Resources> previous;
        for (;;) {
            Request r;
            {
                std::unique_lock<std::mutex> guard(mutex);
                cv.wait(guard, [this] { return quitting.load() || pending; });
                if (quitting.load()) return;
                r = next; pending = false;
            }
            // The old resources may still belong to a worker finishing one
            // hash, or to a queued callback. Never overlap their allocations.
            while (!previous.expired() && !cancelled(r))
                pause(r, std::chrono::milliseconds(10));
            if (cancelled(r)) continue;
            QString detail;
            std::shared_ptr<Resources> state;
            try { state = build(r, detail); }
            catch (const std::exception &) { detail = QStringLiteral("Příprava RandomX selhala; paměť byla uvolněna."); }
            if (cancelled(r)) continue;
            previous = state;
            const auto callback = ready;
            QMetaObject::invokeMethod(context, [callback, token=r.token, state=std::move(state), detail] {
                callback(token, state, detail);
            }, Qt::QueuedConnection);
        }
    }

    QObject *context;
    Ready ready;
    Progress progress;
    Snapshot snapshot;
    std::mutex mutex;
    std::condition_variable cv;
    std::atomic<bool> quitting {false};
    std::atomic<quint64> epoch {0};
    Request next;
    bool pending = false;
    std::thread thread;
};

Preparation::Preparation(QObject *context, Ready ready, Progress progress, Snapshot snapshot)
    : d(std::make_unique<Impl>(context, std::move(ready), std::move(progress), std::move(snapshot))) {}
Preparation::~Preparation() = default;
void Preparation::request(quint64 token, const QByteArray &seed, Profile profile,
                          int threads, int duty, bool forceLight, bool mobile)
{
    Impl::Request r;
    r.token = token; r.seed = seed; r.profile = profile; r.threads = threads;
    r.duty = duty; r.forceLight = forceLight; r.mobile = mobile;
    d->request(std::move(r));
}
void Preparation::cancel() { d->cancel(); }

} // namespace mobile_rx
