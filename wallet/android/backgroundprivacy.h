#pragma once
#include <cstdint>

namespace cath_android {
// Times passed here come from Android SystemClock.elapsedRealtime(), which also
// counts device sleep. Repeated Hidden and Suspended events never extend grace.
class BackgroundPrivacy {
public:
    static constexpr int GraceMs = 120000;
    void leave(std::int64_t now) { if (leftAt < 0) leftAt = now; }
    bool expired(std::int64_t now) const { return leftAt >= 0 && now - leftAt >= GraceMs; }
    int remaining(std::int64_t now) const {
        return leftAt < 0 || expired(now) ? 0 : int(GraceMs - (now - leftAt));
    }
    bool returnToApp(std::int64_t now) {
        const bool lock = expired(now);
        leftAt = -1;
        return lock;
    }
private:
    std::int64_t leftAt = -1;
};
}
