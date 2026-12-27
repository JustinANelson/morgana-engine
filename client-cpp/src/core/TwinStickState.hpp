#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace morgana::core {

struct TwinStickState {
    float lastAimDirX = 0.0f;
    float lastAimDirY = 0.0f;
    std::uint64_t lastAimMs = 0;
    bool firing = false;
    std::uint64_t nextPrimaryFireMs = 0;
    float aimWorldX = 0.0f;
    float aimWorldY = 0.0f;
    bool hasAimWorld = false;

    void recordAimDirection(float dirX, float dirY, float worldX, float worldY, std::uint64_t nowMs) {
        const float len = std::hypot(dirX, dirY);
        if (len > 0.05f) {
            lastAimDirX = dirX / len;
            lastAimDirY = dirY / len;
            lastAimMs = nowMs;
            aimWorldX = worldX;
            aimWorldY = worldY;
            hasAimWorld = true;
        }
    }

    bool hasRecentAim(std::uint64_t nowMs, std::uint64_t windowMs = 2500ULL) const {
        return lastAimMs > 0 && nowMs >= lastAimMs && (nowMs - lastAimMs) <= windowMs &&
               std::hypot(lastAimDirX, lastAimDirY) > 0.1f;
    }

    /** An aim this fresh decides the facing; shortly after it ends (a stick let go) walking does again. */
    bool holdsFacing(std::uint64_t nowMs) const { return hasRecentAim(nowMs, 350ULL); }

    static std::uint64_t fireIntervalMs(int cancelTicks, int tickRateHz, bool twinStick) {
        if (!twinStick) return 390ULL;
        const int raw = (cancelTicks > 0) ? (cancelTicks * 1000 / std::max(1, tickRateHz)) : 160;
        return static_cast<std::uint64_t>(std::clamp(raw, 140, 360));
    }
};

struct ArrowAimVector {
    float x = 0.0f;
    float y = 0.0f;
    bool active = false;
};

inline ArrowAimVector computeArrowAimVector(bool left, bool right, bool up, bool down) {
    float x = (right ? 1.0f : 0.0f) - (left ? 1.0f : 0.0f);
    float y = (down ? 1.0f : 0.0f) - (up ? 1.0f : 0.0f);
    const float len = std::hypot(x, y);
    if (len < 0.5f) return {};
    return {x / len, y / len, true};
}

} // namespace morgana::core
