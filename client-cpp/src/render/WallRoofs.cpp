#include "render/WallRoofs.hpp"

#include <bit>
#include <vector>

namespace morgana::render {

namespace { constexpr int kSides = 1 | 4 | 16 | 64; }

int WallRoofs::shapeAt(const world::MapDefinition& map, int x, int y, const CellTest& joins) {
    const auto j = [&](int dx, int dy) {
        const int nx = x + dx, ny = y + dy;
        return nx < 0 || ny < 0 || nx >= map.width || ny >= map.height || joins(nx, ny);
    };
    const bool n = j(0, -1), e = j(1, 0), s = j(0, 1), w = j(-1, 0);
    int shape = (n ? 1 : 0) | (e ? 4 : 0) | (s ? 16 : 0) | (w ? 64 : 0);
    if (n && e && j(1, -1)) shape |= 2;
    if (s && e && j(1, 1)) shape |= 8;
    if (s && w && j(-1, 1)) shape |= 32;
    if (n && w && j(-1, -1)) shape |= 128;
    return shape;
}

WallRoofs WallRoofs::learn(const world::MapDefinition& map, const CellTest& isWall, const CellTest& isFace) {
    const CellTest isTop = [&](int x, int y) { return isWall(x, y) && !isFace(x, y); };
    std::map<std::pair<int, int>, std::vector<std::pair<world::TileRef, int>>> seen;
    for (int y = 0; y < map.height; ++y) {
        for (int x = 0; x < map.width; ++x) {
            if (!isTop(x, y)) continue;
            const auto* cell = map.cellAt(x, y);
            if (!cell) continue;
            const auto& tile = cell->layers[static_cast<int>(world::MapLayer::GROUND)];
            if (!tile.has_value()) continue;
            auto& used = seen[{tile->tilesetId, shapeAt(map, x, y, isTop)}];
            bool known = false;
            for (auto& [t, count] : used) {
                if (t == *tile) { ++count; known = true; break; }
            }
            if (!known) used.emplace_back(*tile, 1);
        }
    }
    WallRoofs roofs;
    for (const auto& [key, used] : seen) {
        const auto* best = &used.front();
        for (const auto& u : used) if (u.second > best->second) best = &u;
        roofs.byShape_.emplace(key, best->first);
    }
    return roofs;
}

std::optional<world::TileRef> WallRoofs::find(int tilesetId, int shape) const {
    std::optional<world::TileRef> best;
    int bestDiff = 9;
    for (auto it = byShape_.lower_bound({tilesetId, 0}); it != byShape_.end() && it->first.first == tilesetId; ++it) {
        const int diff = it->first.second ^ shape;
        if (diff & kSides) continue;
        const int corners = std::popcount(static_cast<unsigned>(diff));
        if (corners < bestDiff) { bestDiff = corners; best = it->second; }
    }
    return best;
}

} // namespace morgana::render
