#pragma once

#include "morgana/domain/spatial/SpatialTypes.hpp"

#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace morgana::domain::spatial {

struct PathResult {
    std::vector<TileCoord> path;
    bool reachedGoal = false;
    int expandedNodes = 0;
};

struct FlowField {
    int mapId = 0;
    int width = 0;
    int height = 0;
    std::vector<TileCoord> goals;
    std::vector<std::optional<Direction>> nextDir;
    std::vector<int> distance;

    std::optional<Direction> stepFrom(TileCoord tile) const noexcept {
        if (tile.x < 0 || tile.x >= width || tile.y < 0 || tile.y >= height) return std::nullopt;
        return nextDir[static_cast<size_t>(tile.y * width + tile.x)];
    }

    int distanceFrom(TileCoord tile) const noexcept {
        if (tile.x < 0 || tile.x >= width || tile.y < 0 || tile.y >= height) return -1;
        return distance[static_cast<size_t>(tile.y * width + tile.x)];
    }
};

// Pure deterministic grid pathfinding matching GridPathfinder.kt.
struct GridPathfinder {
    static constexpr int kDefaultMaxNodes = 256;
    static constexpr int kMaxAllowedNodes = 4096;
    static constexpr int kDefaultFlowMaxRange = 64;
    static constexpr int kMaxFlowRange = 256;

    using CanStepFn = std::function<bool(TileCoord from, TileCoord to, Direction dir)>;
    using TileCostFn = std::function<int(TileCoord tile)>;

    static PathResult findPath(int width,
                               int height,
                               TileCoord start,
                               TileCoord goal,
                               int maxNodes,
                               bool allowDiagonal,
                               int stopDistance,
                               const CanStepFn& canStep,
                               const TileCostFn& tileCost = [](TileCoord) { return 1; },
                               MapProjection projection = MapProjection::ORTHOGONAL);

    // Returns reachable tiles ordered deterministically by (cost, y, x).
    static std::vector<std::pair<TileCoord, int>> reachableTiles(
        int width,
        int height,
        TileCoord start,
        int maxSteps,
        MapProjection projection,
        bool allowDiagonal,
        const CanStepFn& canStep,
        const TileCostFn& tileCost = [](TileCoord) { return 1; });

    static FlowField buildFlowField(int mapId,
                                    int width,
                                    int height,
                                    const std::vector<TileCoord>& goals,
                                    int maxRange,
                                    const CanStepFn& canStepToGoal);
};

} // namespace morgana::domain::spatial
