#include "render/StandingProps.hpp"

#include "world/MapData.hpp"

#include <deque>

namespace morgana::render {

StandingProps StandingProps::compute(const world::MapDefinition& map) {
    StandingProps out;
    out.width = std::max(0, map.width);
    out.height = std::max(0, map.height);
    const std::size_t n = static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height);
    out.anchorRow.assign(n, -1);
    out.flags.assign(n, 0);
    if (n == 0) return out;

    const auto idx = [&](int x, int y) { return static_cast<std::size_t>(y * out.width + x); };
    const auto hasFringe = [&](int x, int y) {
        const auto* c = map.cellAt(x, y);
        return c && (c->layers[static_cast<int>(world::MapLayer::FRINGE_1)].has_value() ||
                     c->layers[static_cast<int>(world::MapLayer::FRINGE_2)].has_value());
    };
    const auto isFootprint = [&](int x, int y) {
        const auto* c = map.cellAt(x, y);
        if (!c || (!c->blocked && !c->isWarp)) return false;
        const auto& m1 = c->layers[static_cast<int>(world::MapLayer::MASK_1)];
        const auto& m2 = c->layers[static_cast<int>(world::MapLayer::MASK_2)];
        if (!m1.has_value() && !m2.has_value()) return false;
        // Animated water placed on MASK_1 (e.g., alpha-autotiled canals) has no upper fringe and must lie flat.
        if (m1.has_value() && m1->animationFrames > 1 && !m2.has_value() &&
            !hasFringe(x, y) && (y == 0 || !hasFringe(x, y - 1))) {
            return false;
        }
        return true;
    };

    std::deque<std::pair<int, int>> queue;
    // Footprints, nearest the viewer first, so where two props stack in one column the lower footprint keeps its own
    // tiles and the upper one only claims what is left above it.
    for (int y = out.height - 1; y >= 0; --y) {
        for (int x = 0; x < out.width; ++x) {
            if (!isFootprint(x, y)) continue;
            out.anchorRow[idx(x, y)] = y;
            out.flags[idx(x, y)] |= kMaskStands;
            if (const auto* cell = map.cellAt(x, y); cell && cell->isWarp && !cell->blocked) {
                out.flags[idx(x, y)] |= kWarpStands;
            }
            for (int fy = y; fy >= 0; --fy) {
                if (!hasFringe(x, fy)) {
                    if (fy == y) continue; // the footprint itself need not have fringe; the run starts above it
                    break;
                }
                const auto i = idx(x, fy);
                if (out.flags[i] & kFringeStands) break;
                if (fy != y && isFootprint(x, fy)) break; // the next prop up starts here
                out.anchorRow[i] = y;
                out.flags[i] |= kFringeStands;
                queue.emplace_back(x, fy);
            }
        }
    }
    // Walls: faces stand on their base, tops are lifted onto them.
    const int faceRows = map.wallFaceRows;
    out.wallFaceRows = faceRows > 0 ? std::min(faceRows, 3) : 0;
    if (out.wallFaceRows > 0) {
        const auto isWall = [&](int x, int y) {
            const auto* c = map.cellAt(x, y);
            return c && c->blocked && c->layers[static_cast<int>(world::MapLayer::GROUND)].has_value() &&
                   !c->layers[static_cast<int>(world::MapLayer::MASK_1)].has_value() &&
                   !c->layers[static_cast<int>(world::MapLayer::MASK_2)].has_value();
        };
        for (int y = 0; y < out.height; ++y) {
            for (int x = 0; x < out.width; ++x) {
                if (!isWall(x, y)) continue;
                const auto i = idx(x, y);
                // A face when one of the F cells below it (itself included) is the base: wall all the way down to it,
                // and open floor (inside the map) right below the base.
                int base = -1;
                for (int d = 0; d < out.wallFaceRows; ++d) {
                    const int by = y + d;
                    if (by >= out.height || !isWall(x, by)) break;
                    if (by + 1 < out.height && !isWall(x, by + 1) && !map.isBlocked(x, by + 1)) { base = by; break; }
                }
                if (base >= 0) {
                    out.anchorRow[i] = base;
                    out.flags[i] |= kWallFace;
                } else {
                    out.anchorRow[i] = y + out.wallFaceRows;
                    out.flags[i] |= kWallTop;
                }
            }
        }
    }

    // Spread to joined fringe tiles that have no footprint of their own (a canopy wider than its trunk).
    constexpr int kDx[4] = {-1, 1, 0, 0};
    constexpr int kDy[4] = {0, 0, -1, 1};
    while (!queue.empty()) {
        const auto [x, y] = queue.front();
        queue.pop_front();
        const int anchor = out.anchorRow[idx(x, y)];
        for (int d = 0; d < 4; ++d) {
            const int nx = x + kDx[d];
            const int ny = y + kDy[d];
            if (nx < 0 || ny < 0 || nx >= out.width || ny >= out.height) continue;
            const auto i = idx(nx, ny);
            if (out.flags[i] & kFringeStands) continue;
            if (ny > anchor || !hasFringe(nx, ny)) continue;
            out.anchorRow[i] = anchor;
            out.flags[i] |= kFringeStands;
            queue.emplace_back(nx, ny);
        }
    }
    return out;
}

} // namespace morgana::render
