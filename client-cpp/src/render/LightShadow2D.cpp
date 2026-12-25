#include "render/LightShadow2D.hpp"

#include <algorithm>
#include <cmath>

namespace morgana::render {

LightFan castLightFan(
    float originX,
    float originY,
    float radiusPx,
    float tileSize,
    int mapWidth,
    int mapHeight,
    const std::function<bool(int, int)>& isOpaque,
    int rayCount
) {
    LightFan fan;
    fan.originX = originX;
    fan.originY = originY;
    fan.radiusPx = std::max(0.0f, radiusPx);
    if (fan.radiusPx <= 0.01f || tileSize <= 0.01f || mapWidth <= 0 || mapHeight <= 0) {
        return fan;
    }

    const int rays = std::clamp(rayCount, 32, 256);
    fan.rim.reserve(static_cast<std::size_t>(rays));

    constexpr float kTwoPi = 6.28318530717958647692f;
    const float maxWorldX = static_cast<float>(mapWidth) * tileSize;
    const float maxWorldY = static_cast<float>(mapHeight) * tileSize;
    const float stepPx = std::max(2.0f, tileSize * 0.125f);
    const int originTx = static_cast<int>(std::floor(originX / tileSize));
    const int originTy = static_cast<int>(std::floor(originY / tileSize));

    for (int i = 0; i < rays; ++i) {
        const float angle = (static_cast<float>(i) / static_cast<float>(rays)) * kTwoPi;
        const float dx = std::cos(angle);
        const float dy = std::sin(angle);

        float dist = stepPx;
        float hitDist = fan.radiusPx;
        while (dist < fan.radiusPx) {
            const float px = originX + dx * dist;
            const float py = originY + dy * dist;
            if (px < 0.0f || py < 0.0f || px >= maxWorldX || py >= maxWorldY) {
                hitDist = dist;
                break;
            }
            const int tx = static_cast<int>(std::floor(px / tileSize));
            const int ty = static_cast<int>(std::floor(py / tileSize));
            if ((tx != originTx || ty != originTy) && isOpaque && isOpaque(tx, ty)) {
                hitDist = dist;
                break;
            }
            dist += stepPx;
        }
        const float wx = originX + dx * hitDist;
        const float wy = originY + dy * hitDist;
        fan.rim.push_back(LightRayPoint{wx, wy, std::clamp(hitDist / fan.radiusPx, 0.0f, 1.0f)});
    }
    return fan;
}

} // namespace morgana::render
