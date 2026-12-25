#pragma once

#include "protocol/ProtocolDtos.hpp"

#include <algorithm>
#include <cmath>

namespace morgana::state {

/**
 * Integrates one free-flight projectile forward by `dt` seconds at `tickRateHz`,
 * matching server-side linear, accelerating, curving, and sine-wave kinematics.
 * Returns `false` when the projectile has exhausted its `remainingPixels`.
 */
inline bool stepFreeProjectileLocal(protocol::MapProjectile& pr, float dt, int tickRateHz) {
    if (!pr.free) return true;
    float remTicks = dt * static_cast<float>(std::max(1, tickRateHz));
    if (remTicks <= 0.0f) return true;

    const bool hasCurve = (pr.accel != 0.0f || pr.turnRateRad != 0.0f || pr.waveAmp != 0.0f);
    if (!hasCurve) {
        pr.px += pr.vx * remTicks;
        pr.py += pr.vy * remTicks;
        if (pr.remainingPixels > 0.0f) {
            const float speed = std::hypot(pr.vx, pr.vy);
            pr.remainingPixels -= speed * remTicks;
            if (pr.remainingPixels <= 0.0f) return false;
        }
        return true;
    }

    while (remTicks > 0.0f) {
        const float step = std::min(remTicks, 1.0f);
        remTicks -= step;

        float speed = std::hypot(pr.vx, pr.vy);
        float heading = std::atan2(pr.vy, pr.vx);
        if (pr.accel != 0.0f) {
            speed = std::clamp(speed + pr.accel * step, 0.25f, 64.0f);
        }
        if (pr.turnRateRad != 0.0f) {
            heading += pr.turnRateRad * step;
        }
        pr.vx = std::cos(heading) * speed;
        pr.vy = std::sin(heading) * speed;
        pr.ageTicks += step;

        float stepDx = pr.vx * step;
        float stepDy = pr.vy * step;
        if (pr.waveAmp != 0.0f && pr.waveFreq != 0.0f) {
            const float waveVel = std::cos(pr.ageTicks * pr.waveFreq) * pr.waveAmp * step;
            stepDx += (-std::sin(heading)) * waveVel;
            stepDy += std::cos(heading) * waveVel;
        }
        pr.px += stepDx;
        pr.py += stepDy;
        if (pr.remainingPixels > 0.0f) {
            pr.remainingPixels -= std::hypot(stepDx, stepDy);
            if (pr.remainingPixels <= 0.0f) return false;
        }
    }
    return true;
}

} // namespace morgana::state
