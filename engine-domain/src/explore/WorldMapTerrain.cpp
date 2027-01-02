#include "morgana/domain/explore/WorldMapTerrain.hpp"

#include <algorithm>

namespace morgana::domain::explore {

char WorldMapTerrain::classify(const map::MapCell* cell) noexcept {
    if (!cell) return kGrass;
    if (cell->has<map::tile_attr::Warp>()) return kWarp;
    if (cell->isBlocked()) return kBlocked;
    if (auto it = cell->layers.find(map::MapLayer::GROUND); it != cell->layers.end() && it->second.srcTileX == 3) {
        return kWater;
    }
    return kGrass;
}

WorldMapTerrain::Thumbnail WorldMapTerrain::thumbnail(const map::MapDefinition& map) {
    const int maxDim = std::max(map.width, map.height);
    const int scale = std::max(1, (maxDim + kMaxSide - 1) / kMaxSide);
    const int cols = (map.width + scale - 1) / scale;
    const int rows = (map.height + scale - 1) / scale;
    std::string out;
    out.reserve(static_cast<size_t>(std::max(0, cols) * std::max(0, rows)));
    for (int row = 0; row < rows; ++row) {
        for (int col = 0; col < cols; ++col) {
            int water = 0;
            int blocked = 0;
            int grass = 0;
            bool warp = false;
            const int yEnd = std::min((row + 1) * scale, map.height);
            const int xEnd = std::min((col + 1) * scale, map.width);
            for (int ty = row * scale; ty < yEnd; ++ty) {
                for (int tx = col * scale; tx < xEnd; ++tx) {
                    switch (classify(map.getCell(tx, ty))) {
                        case kWarp: warp = true; break;
                        case kBlocked: ++blocked; break;
                        case kWater: ++water; break;
                        default: ++grass; break;
                    }
                }
            }
            if (warp) out.push_back(kWarp);
            else if (blocked >= water && blocked > grass) out.push_back(kBlocked);
            else if (water > grass) out.push_back(kWater);
            else out.push_back(kGrass);
        }
    }
    return Thumbnail{scale, cols, rows, std::move(out)};
}

} // namespace morgana::domain::explore
