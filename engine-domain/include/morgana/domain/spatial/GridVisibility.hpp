#pragma once

#include "morgana/domain/spatial/SpatialTypes.hpp"

#include <functional>
#include <optional>
#include <vector>

namespace morgana::domain::spatial {

struct RaycastHit {
    bool hit = false;
    int tileX = 0;
    int tileY = 0;
    int lastOpenX = 0;
    int lastOpenY = 0;
    int steps = 0;

    bool operator==(const RaycastHit&) const = default;
};

// Pure deterministic 2D grid visibility helpers matching GridVisibility.kt.
struct GridVisibility {
    static constexpr int kMaxRadius = 48;
    static constexpr int kDefaultMaxRaySteps = 128;
    static constexpr int kMaxRaySteps = 512;

    using OpaqueFn = std::function<bool(int x, int y)>;

    static RaycastHit raycast(int width,
                              int height,
                              int x0,
                              int y0,
                              int x1,
                              int y1,
                              int maxSteps,
                              const OpaqueFn& isOpaque);

    static bool hasLineOfSight(int width,
                               int height,
                               int x0,
                               int y0,
                               int x1,
                               int y1,
                               const OpaqueFn& isOpaque);

    static std::vector<bool> computeFov(int width,
                                        int height,
                                        int originX,
                                        int originY,
                                        int radius,
                                        const OpaqueFn& isOpaque);

    static bool inVisionCone(int dx, int dy, Direction facing, int coneHalfAngleDeg) noexcept;

    static std::vector<TileCoord> visibleTiles(int width,
                                               int height,
                                               int originX,
                                               int originY,
                                               int radius,
                                               const OpaqueFn& isOpaque,
                                               std::optional<Direction> facing = std::nullopt,
                                               int coneHalfAngleDeg = 180);
};

} // namespace morgana::domain::spatial
