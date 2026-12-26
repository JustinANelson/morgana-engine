#pragma once

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace morgana::core {

struct AimPoint {
    float x = 0.0f;
    float y = 0.0f;
};

/**
 * Aim help for a skill pressed on a stick or a touch screen, where a direction can be pointed but not a distance: the enemy
 * (or, with a [radius], the middle of the best group that fits in it) within [reach] and [halfAngleDegrees] of the pointed
 * direction. Nothing when no enemy is that way, so a skill still goes where it is pointed.
 */
inline std::optional<AimPoint> aimAssist(
    AimPoint from, float dirX, float dirY, float reach, float halfAngleDegrees, float radius, const std::vector<AimPoint>& enemies
) {
    const float len = std::hypot(dirX, dirY);
    if (len < 1e-4f || reach <= 0.0f) return std::nullopt;
    const float minCos = std::cos(halfAngleDegrees * 3.14159265f / 180.0f);
    std::optional<AimPoint> best;
    float bestScore = 0.0f;
    for (const auto& e : enemies) {
        const float dx = e.x - from.x, dy = e.y - from.y;
        const float dist = std::hypot(dx, dy);
        if (dist > reach) continue;
        const float cos = dist < 1.0f ? 1.0f : (dx * dirX + dy * dirY) / (dist * len);
        if (cos < minCos) continue;
        AimPoint at = e;
        int count = 1;
        if (radius > 0.0f) {
            // Half the radius: everything counted is then sure to be inside the blast around their middle.
            float sumX = 0.0f, sumY = 0.0f;
            count = 0;
            for (const auto& o : enemies) {
                if (std::hypot(o.x - e.x, o.y - e.y) > radius * 0.5f) continue;
                sumX += o.x;
                sumY += o.y;
                ++count;
            }
            at = {sumX / static_cast<float>(count), sumY / static_cast<float>(count)};
        }
        // More enemies first, then the one nearest the pointed line, then the closer one.
        const float score = static_cast<float>(count) * 10.0f + 4.0f * (cos - minCos) / std::max(1e-4f, 1.0f - minCos) + 2.0f * (1.0f - dist / reach);
        if (!best || score > bestScore) {
            best = at;
            bestScore = score;
        }
    }
    return best;
}

} // namespace morgana::core
