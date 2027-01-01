#pragma once

#include <utility>
#include <vector>

namespace morgana::domain::explore {

struct MapNode {
    int id = 0;
    int north = 0;
    int south = 0;
    int east = 0;
    int west = 0;
};

struct GridPos {
    int x = 0;
    int y = 0;

    bool operator==(const GridPos&) const = default;
    bool operator<(const GridPos& o) const noexcept {
        return (y != o.y) ? (y < o.y) : (x < o.x);
    }
};

// Pure deterministic world-map layout matching WorldMapLayout.kt.
struct WorldMapLayout {
    static std::vector<std::pair<int, GridPos>> layout(const std::vector<MapNode>& nodes);
};

} // namespace morgana::domain::explore
