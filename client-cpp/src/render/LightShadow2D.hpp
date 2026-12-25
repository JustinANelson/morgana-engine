#pragma once

#include <functional>
#include <vector>

namespace morgana::render {

struct LightRayPoint {
    float wx = 0.0f;
    float wy = 0.0f;
    float normDist = 1.0f;
};

struct LightFan {
    float originX = 0.0f;
    float originY = 0.0f;
    float radiusPx = 0.0f;
    std::vector<LightRayPoint> rim;
};

/**
 * Pure deterministic 2D grid DDA visibility/shadow-fan raycaster (zero SDL dependency).
 * Casts [rayCount] evenly spaced rays (clamped to 32..256) from `(originX, originY)` up to
 * `radiusPx`, clipping at opaque tiles (`isOpaque(tx, ty)`) or map boundaries.
 */
LightFan castLightFan(
    float originX,
    float originY,
    float radiusPx,
    float tileSize,
    int mapWidth,
    int mapHeight,
    const std::function<bool(int, int)>& isOpaque,
    int rayCount = 72
);

} // namespace morgana::render
