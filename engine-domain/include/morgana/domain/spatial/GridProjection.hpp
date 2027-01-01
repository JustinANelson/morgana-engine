#pragma once

#include "morgana/domain/spatial/SpatialTypes.hpp"

#include <array>
#include <utility>
#include <vector>

namespace morgana::domain::spatial {

// Pure deterministic grid projection & neighborhood math matching GridProjection.kt.
struct GridProjection {
    static std::pair<float, float> tileToProjected(float tx, float ty, float tileSize, MapProjection projection) noexcept;
    static TileCoord projectedToTile(float wx, float wy, float tileSize, MapProjection projection) noexcept;
    static std::array<TileCoord, 6> hexNeighbors(TileCoord coord) noexcept;
    static int hexDistance(TileCoord a, TileCoord b) noexcept;
    static std::vector<TileCoord> neighborsFor(TileCoord coord, MapProjection projection);
    static int distanceFor(TileCoord a, TileCoord b, MapProjection projection) noexcept;
};

} // namespace morgana::domain::spatial
