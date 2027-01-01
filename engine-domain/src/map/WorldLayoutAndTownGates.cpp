#include "morgana/domain/map/WorldLayoutAndTownGates.hpp"

#include <algorithm>
#include <set>

namespace morgana::domain::map {

WorldLayout::WorldLayout(const std::vector<MapDefinition>& maps) {
    for (const auto& m : maps) {
        if (m.worldX.has_value() && m.worldY.has_value() && !m.instanced) {
            placed_.push_back(m);
        }
    }
    std::sort(placed_.begin(), placed_.end(), [](const MapDefinition& a, const MapDefinition& b) {
        return a.id < b.id;
    });
    for (size_t i = 0; i < placed_.size(); ++i) {
        byId_[placed_[i].id] = i;
    }
}

const MapDefinition* WorldLayout::mapAt(int wx, int wy) const noexcept {
    for (const auto& m : placed_) {
        const int x0 = *m.worldX;
        const int y0 = *m.worldY;
        if (wx >= x0 && wx < x0 + m.width && wy >= y0 && wy < y0 + m.height) return &m;
    }
    return nullptr;
}

std::optional<WorldTile> WorldLayout::toWorld(int mapId, int tx, int ty) const noexcept {
    auto it = byId_.find(mapId);
    if (it == byId_.end()) return std::nullopt;
    const auto& m = placed_[it->second];
    return WorldTile{*m.worldX + tx, *m.worldY + ty};
}

std::optional<TileOffset> WorldLayout::offsetBetween(int from, int other) const noexcept {
    auto itA = byId_.find(from);
    auto itB = byId_.find(other);
    if (itA == byId_.end() || itB == byId_.end()) return std::nullopt;
    const auto& a = placed_[itA->second];
    const auto& b = placed_[itB->second];
    return TileOffset{*b.worldX - *a.worldX, *b.worldY - *a.worldY};
}

std::optional<Crossing> WorldLayout::crossing(const MapDefinition& from, int tx, int ty) const noexcept {
    if (!byId_.contains(from.id)) return std::nullopt;
    const int wx = *from.worldX + tx;
    const int wy = *from.worldY + ty;
    const MapDefinition* to = mapAt(wx, wy);
    if (!to || to->id == from.id) return std::nullopt;
    return Crossing{to, wx - *to->worldX, wy - *to->worldY, *from.worldX - *to->worldX, *from.worldY - *to->worldY};
}

std::vector<std::pair<const MapDefinition*, TileOffset>> WorldLayout::around(int mapId, int margin) const {
    auto itA = byId_.find(mapId);
    if (itA == byId_.end()) return {};
    const auto& a = placed_[itA->second];
    const int ax = *a.worldX;
    const int ay = *a.worldY;
    std::vector<std::pair<const MapDefinition*, TileOffset>> out;
    for (const auto& b : placed_) {
        if (b.id == mapId) continue;
        const int bx = *b.worldX;
        const int by = *b.worldY;
        const int gapX = std::max({bx - (ax + a.width), ax - (bx + b.width), 0});
        const int gapY = std::max({by - (ay + a.height), ay - (by + b.height), 0});
        if (gapX <= margin && gapY <= margin) {
            out.emplace_back(&b, TileOffset{bx - ax, by - ay});
        }
    }
    return out;
}

MapNeighborLinks WorldLayout::linksOf(const MapDefinition& map) const {
    if (!byId_.contains(map.id)) return map.neighbors;
    const int mx = *map.worldX;
    const int my = *map.worldY;

    auto spanX = [&](const MapDefinition& o) noexcept {
        return std::min(mx + map.width, *o.worldX + o.width) - std::max(mx, *o.worldX);
    };
    auto spanY = [&](const MapDefinition& o) noexcept {
        return std::min(my + map.height, *o.worldY + o.height) - std::max(my, *o.worldY);
    };
    auto best = [&](auto&& pick, auto&& overlap) -> int {
        int bestId = 0;
        int bestOv = 0;
        for (const auto& o : placed_) {
            if (o.id == map.id || !pick(o)) continue;
            const int ov = overlap(o);
            if (ov > 0 && ov > bestOv) {
                bestOv = ov;
                bestId = o.id;
            }
        }
        return bestId;
    };

    return MapNeighborLinks{
        best([&](const MapDefinition& o) { return *o.worldY + o.height == my; }, spanX),
        best([&](const MapDefinition& o) { return *o.worldY == my + map.height; }, spanX),
        best([&](const MapDefinition& o) { return *o.worldX == mx + map.width; }, spanY),
        best([&](const MapDefinition& o) { return *o.worldX + o.width == mx; }, spanY),
    };
}

std::vector<std::pair<int, int>> WorldLayout::overlaps() const {
    std::vector<std::pair<int, int>> out;
    for (size_t i = 0; i < placed_.size(); ++i) {
        const auto& a = placed_[i];
        const int ax = *a.worldX;
        const int ay = *a.worldY;
        for (size_t j = i + 1; j < placed_.size(); ++j) {
            const auto& b = placed_[j];
            const int bx = *b.worldX;
            const int by = *b.worldY;
            if (ax < bx + b.width && bx < ax + a.width && ay < by + b.height && by < ay + a.height) {
                out.emplace_back(a.id, b.id);
            }
        }
    }
    return out;
}

std::vector<WorldTile> WorldLayout::mismatchedBorderTiles(const MapDefinition& a, const MapDefinition& b) const {
    if (!byId_.contains(a.id) || !byId_.contains(b.id)) return {};
    auto isOpen = [](const MapDefinition& m, int wx, int wy) noexcept -> bool {
        const MapCell* c = m.getCell(wx - *m.worldX, wy - *m.worldY);
        return c != nullptr && !c->isBlocked();
    };
    std::vector<WorldTile> out;
    auto checkPair = [&](const MapDefinition& l, const MapDefinition& r) {
        if (*l.worldX + l.width == *r.worldX) {
            const int yStart = std::max(*l.worldY, *r.worldY);
            const int yEnd = std::min(*l.worldY + l.height, *r.worldY + r.height);
            for (int wy = yStart; wy < yEnd; ++wy) {
                if (isOpen(l, *r.worldX - 1, wy) != isOpen(r, *r.worldX, wy)) {
                    out.push_back(WorldTile{*r.worldX - 1, wy});
                }
            }
        }
        if (*l.worldY + l.height == *r.worldY) {
            const int xStart = std::max(*l.worldX, *r.worldX);
            const int xEnd = std::min(*l.worldX + l.width, *r.worldX + r.width);
            for (int wx = xStart; wx < xEnd; ++wx) {
                if (isOpen(l, wx, *r.worldY - 1) != isOpen(r, wx, *r.worldY)) {
                    out.push_back(WorldTile{wx, *r.worldY - 1});
                }
            }
        }
    };
    checkPair(a, b);
    checkPair(b, a);
    return out;
}

std::optional<TownGateTown> TownGates::nearest(const std::map<int, MapDefinition>& maps,
                                               int fromMapId,
                                               const std::vector<TownGateTown>& towns) {
    if (towns.empty()) return std::nullopt;
    std::map<int, size_t> byMap;
    for (size_t i = 0; i < towns.size(); ++i) {
        byMap[towns[i].mapId] = i;
    }

    auto collectLinks = [&](int mapId) -> std::vector<int> {
        std::vector<int> links;
        auto it = maps.find(mapId);
        if (it == maps.end()) return links;
        const auto& m = it->second;
        links.push_back(m.neighbors.northMapId);
        links.push_back(m.neighbors.southMapId);
        links.push_back(m.neighbors.eastMapId);
        links.push_back(m.neighbors.westMapId);
        for (const auto& cell : m.cells) {
            if (const auto* w = cell.find<tile_attr::Warp>()) {
                links.push_back(w->targetMapId);
            }
        }
        return links;
    };

    std::set<int> seen = {fromMapId};
    std::vector<int> frontier = {fromMapId};
    while (!frontier.empty()) {
        bool found = false;
        size_t bestIdx = towns.size();
        for (int id : frontier) {
            auto it = byMap.find(id);
            if (it != byMap.end() && it->second < bestIdx) {
                bestIdx = it->second;
                found = true;
            }
        }
        if (found) return towns[bestIdx];

        std::set<int> nextSet;
        std::vector<int> next;
        for (int id : frontier) {
            for (int nb : collectLinks(id)) {
                if (nb != 0 && seen.insert(nb).second && nextSet.insert(nb).second) {
                    next.push_back(nb);
                }
            }
        }
        frontier = std::move(next);
    }
    return towns.front();
}

} // namespace morgana::domain::map
