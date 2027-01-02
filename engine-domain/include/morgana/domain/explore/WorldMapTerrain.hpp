#pragma once

#include "morgana/domain/map/MapDefinition.hpp"

#include <string>

namespace morgana::domain::explore {

// Exact port of core-domain/.../explore/WorldMapTerrain.kt.
struct WorldMapTerrain {
    static constexpr char kGrass = 'g';
    static constexpr char kWater = 'w';
    static constexpr char kBlocked = 'b';
    static constexpr char kWarp = 'p';
    static constexpr int kMaxSide = 64;

    struct Thumbnail {
        int scale = 1;
        int cols = 0;
        int rows = 0;
        std::string cells;

        char at(int col, int row) const noexcept {
            if (col >= 0 && col < cols && row >= 0 && row < rows) {
                return cells[static_cast<size_t>(row * cols + col)];
            }
            return kGrass;
        }
        bool operator==(const Thumbnail&) const = default;
    };

    static char classify(const map::MapCell* cell) noexcept;
    static Thumbnail thumbnail(const map::MapDefinition& map);
};

} // namespace morgana::domain::explore
