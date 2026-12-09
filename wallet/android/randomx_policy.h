#pragma once

#include <algorithm>
#include <cstdint>

namespace mobile_rx {

constexpr std::uint64_t MiB = 1024ULL * 1024ULL;
constexpr std::uint64_t CacheBytes = 256 * MiB;
// RandomX rx/0: 2 GiB + (32 MiB - one 64-byte item). Round admission up.
constexpr std::uint64_t DatasetBytes = 2080 * MiB;
constexpr std::uint64_t ScratchBytesPerThread = 2 * MiB;
constexpr std::uint64_t AllocationOverhead = 64 * MiB;

enum class Profile { Auto = 0, Light = 1, Balanced = 2, Fast = 3, Turbo = 4 };
enum class Reason { None, MemoryUnavailable, LowMemory, InsufficientMemory, Thermal,
                    FullMemoryFallback, ThermalFallback, SessionFallback };

struct DeviceState {
    std::uint64_t total = 0;
    std::uint64_t available = 0;
    std::uint64_t threshold = 0;
    bool lowMemory = false;
    // -1 means unavailable (including Android API <29), never "cool".
    int thermal = -1;
    bool valid() const { return total > 0 && available <= total && threshold < total; }
};

struct Selection {
    bool allowed = false;
    bool full = false;
    bool jit = true;
    int threads = 1;
    int duty = 35;
    std::uint64_t allocation = 0;
    std::uint64_t reserve = 0;
    Reason reason = Reason::None;
};

inline std::uint64_t reserveBytes(const DeviceState &state)
{
    return std::max<std::uint64_t>(512 * MiB, state.total / 10);
}

inline std::uint64_t allocationBytes(bool full, int threads)
{
    return CacheBytes + (full ? DatasetBytes : 0) + AllocationOverhead +
           ScratchBytesPerThread * std::uint64_t(std::clamp(threads, 1, 256));
}

inline bool admits(const DeviceState &state, bool full, int threads)
{
    if (!state.valid() || state.lowMemory) return false;
    const auto reserve = reserveBytes(state);
    // Subtraction avoids overflow in malformed or injected snapshots.
    return state.available >= state.threshold &&
           state.available - state.threshold >= reserve &&
           state.available - state.threshold - reserve >= allocationBytes(full, threads);
}

inline Selection select(Profile profile, int threads, int userDuty,
                        const DeviceState &state, bool forceLight = false,
                        bool mobile = true)
{
    Selection out;
    out.threads = std::clamp(threads, 1, 256);
    out.duty = std::clamp(userDuty, 10, 100);
    if (!mobile) {
        // Existing desktop behavior and user limits are unchanged.
        out.allowed = true;
        out.jit = false;
        out.allocation = allocationBytes(false, out.threads);
        return out;
    }
    if (!state.valid()) { out.reason = Reason::MemoryUnavailable; return out; }
    if (state.lowMemory) { out.reason = Reason::LowMemory; return out; }
    if (state.thermal >= 3) { out.reason = Reason::Thermal; return out; }
    if (int(profile) < int(Profile::Auto) || int(profile) > int(Profile::Turbo))
        profile = Profile::Auto;
    switch (profile) {
    case Profile::Auto:
        out.threads = std::min(out.threads, 2);
        out.duty = std::min(out.duty, 35);
        break;
    case Profile::Light: out.duty = std::min(out.duty, 35); break;
    case Profile::Balanced: out.duty = std::min(out.duty, 60); break;
    case Profile::Fast: out.full = true; out.duty = std::min(out.duty, 60); break;
    case Profile::Turbo: out.full = true; break;
    }
    if (forceLight) {
        out.full = false;
        out.duty = std::min(out.duty, 35);
        out.reason = Reason::SessionFallback;
    }
    if (state.thermal >= 2) {
        out.full = false;
        out.duty = std::min(out.duty, 25);
        out.reason = Reason::ThermalFallback;
    } else if (state.thermal == 1) {
        out.duty = std::min(out.duty, 40);
    }
    if (out.full && !admits(state, true, out.threads)) {
        out.full = false;
        out.duty = std::min(out.duty, 35);
        out.reason = Reason::FullMemoryFallback;
    }
    out.reserve = reserveBytes(state);
    out.allocation = allocationBytes(out.full, out.threads);
    out.allowed = admits(state, out.full, out.threads);
    if (!out.allowed) out.reason = Reason::InsufficientMemory;
    return out;
}

// SHA-256d/Scrypt do not allocate a RandomX cache or dataset. Preserve the
// platform's pressure signal and kill threshold without imposing the RandomX reserve.
inline bool classicPressure(const DeviceState &state)
{
    return state.lowMemory || (state.valid() && state.available <= state.threshold);
}

// Used while memory is already allocated: do not charge the allocation twice.
inline bool pressure(const DeviceState &state)
{
    return !state.valid() || state.lowMemory || state.available < state.threshold ||
           state.available - state.threshold < reserveBytes(state);
}

} // namespace mobile_rx
