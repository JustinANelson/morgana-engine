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
    const auto hasFringe1 = [&](int x, int y) {
        const auto* c = map.cellAt(x, y);
        return c && c->layers[static_cast<int>(world::MapLayer::FRINGE_1)].has_value();
    };
    const auto hasFringe2 = [&](int x, int y) {
        const auto* c = map.cellAt(x, y);
        return c && c->layers[static_cast<int>(world::MapLayer::FRINGE_2)].has_value();
    };
    const auto hasFringe = [&](int x, int y) {
        return hasFringe1(x, y) || hasFringe2(x, y);
    };
    const auto fringeMatchesTileset = [&](int x, int y, int tilesetId) {
        const auto* c = map.cellAt(x, y);
        if (!c || tilesetId < 0) return false;
        const auto& f1 = c->layers[static_cast<int>(world::MapLayer::FRINGE_1)];
        const auto& f2 = c->layers[static_cast<int>(world::MapLayer::FRINGE_2)];
        return (f1.has_value() && f1->tilesetId == tilesetId) ||
               (f2.has_value() && f2->tilesetId == tilesetId);
    };
    const auto footprintTileset = [&](int x, int y) -> int {
        const auto* c = map.cellAt(x, y);
        if (!c) return -1;
        const auto& m2 = c->layers[static_cast<int>(world::MapLayer::MASK_2)];
        if (m2.has_value()) return m2->tilesetId;
        const auto& m1 = c->layers[static_cast<int>(world::MapLayer::MASK_1)];
        return m1.has_value() ? m1->tilesetId : -1;
    };
    const auto isFootprint = [&](int x, int y) {
        const auto* c = map.cellAt(x, y);
        if (!c) return false;
        const auto& m1 = c->layers[static_cast<int>(world::MapLayer::MASK_1)];
        const auto& m2 = c->layers[static_cast<int>(world::MapLayer::MASK_2)];
        // Passable standing ground decor (e.g. field grass) uses MASK_2 with no MASK_1 or Z attribute.
        if (!c->blocked && !c->isWarp) {
            return !c->hasZAttribute() && !m1.has_value() && m2.has_value();
        }
        // Props standing on top of an elevated z=1 FRINGE_1 deck belong to kElevatedProp, not ground footprints.
        if (c->hasZAttribute() && c->isBlockedAtZ(0) && hasFringe1(x, y)) return false;
        if (!m1.has_value() && !m2.has_value()) return false;
        // Animated water placed on MASK_1 (e.g., alpha-autotiled canals) has no upper fringe and must lie flat.
        if (m1.has_value() && m1->animationFrames > 1 && !m2.has_value() &&
            !hasFringe(x, y) && (y == 0 || !hasFringe(x, y - 1))) {
            return false;
        }
        return true;
    };

    constexpr int kDx[4] = {-1, 1, 0, 0};
    constexpr int kDy[4] = {0, 0, -1, 1};

    // Pre-mark connected FRINGE_1 decks/bridges that carry z-level attributes so adjacent piers/walls do not
    // swallow them as upright kFringeStands billboards.
    std::deque<std::pair<int, int>> deckQueue;
    for (int y = 0; y < out.height; ++y) {
        for (int x = 0; x < out.width; ++x) {
            const auto* c = map.cellAt(x, y);
            const bool isDeckSeed = c && c->hasZAttribute() && (c->isBlockedAtZ(0) || (c->isZGateway && c->zGatewayTarget >= 1));
            if (!isDeckSeed || !hasFringe1(x, y) || isFootprint(x, y)) continue;
            const auto i = idx(x, y);
            out.flags[i] |= kElevatedDeck;
            out.anchorRow[i] = y;
            deckQueue.emplace_back(x, y);
        }
    }
    while (!deckQueue.empty()) {
        const auto [x, y] = deckQueue.front();
        deckQueue.pop_front();
        for (int d = 0; d < 4; ++d) {
            const int nx = x + kDx[d];
            const int ny = y + kDy[d];
            if (nx < 0 || ny < 0 || nx >= out.width || ny >= out.height) continue;
            const auto i = idx(nx, ny);
            if (out.flags[i] & kElevatedDeck) continue;
            const auto* nc = map.cellAt(nx, ny);
            if (!nc || !hasFringe1(nx, ny) || isFootprint(nx, ny)) continue;
            if (nc->isBlockedAtZ(1) && !nc->isBlockedAtZ(0)) {
                const auto* cur = map.cellAt(x, y);
                const auto& curF1 = cur->layers[static_cast<int>(world::MapLayer::FRINGE_1)];
                const auto& nbF1 = nc->layers[static_cast<int>(world::MapLayer::FRINGE_1)];
                const bool sameAsDeck = curF1.has_value() && nbF1.has_value() && curF1->tilesetId == nbF1->tilesetId;
                const bool hasPropBelow = (ny + 1 < out.height) && isFootprint(nx, ny + 1) &&
                    nbF1.has_value() && footprintTileset(nx, ny + 1) == nbF1->tilesetId;
                if (!sameAsDeck || hasPropBelow) continue;
            }
            out.flags[i] |= kElevatedDeck;
            out.anchorRow[i] = ny;
            deckQueue.emplace_back(nx, ny);
        }
    }

    std::deque<std::pair<int, int>> queue;
    // Footprints, nearest the viewer first, so where two props stack in one column the lower footprint keeps its own
    // tiles and the upper one only claims what is left above it.
    for (int y = out.height - 1; y >= 0; --y) {
        for (int x = 0; x < out.width; ++x) {
            if (!isFootprint(x, y)) continue;
            // A blocked body cell with a ground MASK_1 overlay (different tileset from its continuing FRINGE)
            // already claimed as kFringeStands by a footprint below it is not a separate standing prop.
            if (out.flags[idx(x, y)] & kFringeStands) {
                const auto* c = map.cellAt(x, y);
                const auto& m1 = c->layers[static_cast<int>(world::MapLayer::MASK_1)];
                const auto& m2 = c->layers[static_cast<int>(world::MapLayer::MASK_2)];
                if (!m2.has_value() && m1.has_value() && !fringeMatchesTileset(x, y, m1->tilesetId)) {
                    continue;
                }
            }
            out.anchorRow[idx(x, y)] = y;
            out.flags[idx(x, y)] |= kMaskStands;
            if (const auto* cell = map.cellAt(x, y); cell && cell->isWarp && !cell->blocked) {
                out.flags[idx(x, y)] |= kWarpStands;
            }
            const int fpTileset = footprintTileset(x, y);
            for (int fy = y; fy >= 0; --fy) {
                if (!hasFringe(x, fy)) {
                    if (fy == y) continue; // the footprint itself need not have fringe; the run starts above it
                    break;
                }
                const auto i = idx(x, fy);
                if (out.flags[i] & (kFringeStands | kElevatedDeck)) break;
                if (fy != y && isFootprint(x, fy)) {
                    const auto* fc = map.cellAt(x, fy);
                    const auto& fm1 = fc->layers[static_cast<int>(world::MapLayer::MASK_1)];
                    const auto& fm2 = fc->layers[static_cast<int>(world::MapLayer::MASK_2)];
                    const bool groundOverlayUnderFringe = fc && !fm2.has_value() && fm1.has_value() &&
                        fm1->tilesetId != fpTileset && fringeMatchesTileset(x, fy, fpTileset);
                    if (!groundOverlayUnderFringe) break; // the next prop up starts here
                }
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
                    if (!(out.flags[i] & (kMaskStands | kFringeStands))) out.anchorRow[i] = base;
                    out.flags[i] |= kWallFace;
                } else {
                    if (!(out.flags[i] & (kMaskStands | kFringeStands))) out.anchorRow[i] = y;
                    out.flags[i] |= kWallTop;
                }
            }
        }
    }

    // Spread to joined fringe tiles that have no footprint of their own (a canopy wider than its trunk).
    while (!queue.empty()) {
        const auto [x, y] = queue.front();
        queue.pop_front();
        const int anchor = out.anchorRow[idx(x, y)];
        for (int d = 0; d < 4; ++d) {
            const int nx = x + kDx[d];
            const int ny = y + kDy[d];
            if (nx < 0 || ny < 0 || nx >= out.width || ny >= out.height) continue;
            const auto i = idx(nx, ny);
            if (out.flags[i] & (kFringeStands | kElevatedDeck)) continue;
            if (ny > anchor || !hasFringe(nx, ny)) continue;
            out.anchorRow[i] = anchor;
            out.flags[i] |= kFringeStands;
            queue.emplace_back(nx, ny);
        }
    }

    // Props standing on top of a kElevatedDeck dais (MASK_2 footprint + FRINGE_2 canopy/upper body).
    std::deque<std::pair<int, int>> elevPropQueue;
    for (int y = out.height - 1; y >= 0; --y) {
        for (int x = 0; x < out.width; ++x) {
            const auto i = idx(x, y);
            if (!(out.flags[i] & kElevatedDeck)) continue;
            const auto* c = map.cellAt(x, y);
            if (!c || !c->layers[static_cast<int>(world::MapLayer::MASK_2)].has_value()) continue;
            out.flags[i] |= kElevatedProp;
            out.anchorRow[i] = y;
            for (int fy = y; fy >= 0; --fy) {
                if (!hasFringe2(x, fy)) {
                    if (fy == y) continue;
                    break;
                }
                const auto fi = idx(x, fy);
                if (out.flags[fi] & (kFringeStands | kElevatedProp)) break;
                if (fy != y) {
                    const auto* fc = map.cellAt(x, fy);
                    if ((out.flags[fi] & kElevatedDeck) && fc && fc->layers[static_cast<int>(world::MapLayer::MASK_2)].has_value()) break;
                }
                out.anchorRow[fi] = y;
                out.flags[fi] |= kElevatedProp;
                elevPropQueue.emplace_back(x, fy);
            }
        }
    }
    while (!elevPropQueue.empty()) {
        const auto [x, y] = elevPropQueue.front();
        elevPropQueue.pop_front();
        const int anchor = out.anchorRow[idx(x, y)];
        for (int d = 0; d < 4; ++d) {
            const int nx = x + kDx[d];
            const int ny = y + kDy[d];
            if (nx < 0 || ny < 0 || nx >= out.width || ny >= out.height) continue;
            const auto ni = idx(nx, ny);
            if (out.flags[ni] & (kFringeStands | kElevatedProp)) continue;
            if (ny > anchor || !hasFringe2(nx, ny)) continue;
            out.anchorRow[ni] = anchor;
            out.flags[ni] |= kElevatedProp;
            elevPropQueue.emplace_back(nx, ny);
        }
    }

    // Remaining non-standing FRINGE_2 (overhead canopies) lift to z=2.
    for (int y = 0; y < out.height; ++y) {
        for (int x = 0; x < out.width; ++x) {
            const auto i = idx(x, y);
            if (out.flags[i] & (kFringeStands | kElevatedProp)) continue;
            if (hasFringe2(x, y)) {
                out.flags[i] |= kElevatedCanopy;
                if (out.anchorRow[i] < 0) out.anchorRow[i] = y;
            }
        }
    }
    return out;
}

} // namespace morgana::render
