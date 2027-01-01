#include "morgana/domain/map/TilesetAndAutotile.hpp"

#include <algorithm>
#include <set>

namespace morgana::domain::map {

ResolvedTileProperties ResolvedTileProperties::merge(const TileProperties& t) const {
    ResolvedTileProperties out = *this;
    if (t.blocks.has_value()) out.blocks = *t.blocks;
    if (t.material.has_value()) out.material = *t.material;
    if (t.flat.has_value()) out.flat = *t.flat;
    if (t.animationFrames.has_value()) out.animationFrames = *t.animationFrames;
    if (t.animationSpeedMs.has_value()) out.animationSpeedMs = *t.animationSpeedMs;
    if (t.animationFrameStep.has_value()) out.animationFrameStep = *t.animationFrameStep;
    for (const auto& tag : t.tags) out.tags.insert(tag);
    if (t.moveCost.has_value()) out.moveCost = *t.moveCost;
    return out;
}

TilePlacement ResolvedTileProperties::applyDefaults(const TilePlacement& placement) const {
    if (animationFrames > 1 && placement.animationFrames <= 1) {
        TilePlacement out = placement;
        out.animationFrames = animationFrames;
        out.animationSpeedMs = animationSpeedMs;
        out.animationFrameStep = animationFrameStep;
        return out;
    }
    return placement;
}

std::vector<int> AutotileDefinition::masks() const {
    return Autotiler::masksOf(layout);
}

std::map<int, std::pair<int, int>> AutotileDefinition::pieces() const {
    std::map<int, std::pair<int, int>> out;
    const int cols = (columns <= 0) ? (layout == AutotileLayout::BLOB_47 ? 8 : 4) : columns;
    const auto& ms = Autotiler::masksOf(layout);
    for (size_t i = 0; i < ms.size(); ++i) {
        out[ms[i]] = {x + static_cast<int>(i) % cols, y + static_cast<int>(i) / cols};
    }
    for (const auto& c : cells) {
        out[c.mask] = {c.x, c.y};
    }
    return out;
}

std::map<std::pair<int, int>, int> AutotileDefinition::maskAt() const {
    std::map<std::pair<int, int>, int> out;
    for (const auto& [m, xy] : pieces()) {
        out[xy] = m;
    }
    return out;
}

ResolvedTileProperties TilesetDefinition::propertiesAt(int x, int y) const {
    ResolvedTileProperties out;
    out.material = defaultMaterial;
    bool hit = false;
    for (const auto& t : tiles) {
        const int w = std::clamp(t.width, 1, kMaxSpan);
        const int h = std::clamp(t.height, 1, kMaxSpan);
        if (x >= t.x && x < t.x + w && y >= t.y && y < t.y + h) {
            out = out.merge(t);
            hit = true;
        }
    }
    (void)hit;
    return out;
}

bool TilesetDefinition::isValidName(std::string_view name) noexcept {
    if (name.empty() || name.size() > 32) return false;
    for (char ch : name) {
        const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_';
        if (!ok) return false;
    }
    return true;
}

TilesetCatalog::TilesetCatalog(const std::vector<TilesetDefinition>& definitions) {
    for (const auto& def : definitions) {
        if (!def.autotiles.empty()) hasAutotiles_ = true;
        std::map<std::pair<int, int>, ResolvedTileProperties> resolved;
        for (const auto& t : def.tiles) {
            const int w = std::clamp(t.width, 1, TilesetDefinition::kMaxSpan);
            const int h = std::clamp(t.height, 1, TilesetDefinition::kMaxSpan);
            for (int dy = 0; dy < h; ++dy) {
                for (int dx = 0; dx < w; ++dx) {
                    const std::pair<int, int> key{t.x + dx, t.y + dy};
                    auto it = resolved.find(key);
                    ResolvedTileProperties base;
                    if (it != resolved.end()) {
                        base = it->second;
                    } else {
                        base.material = def.defaultMaterial;
                    }
                    resolved[key] = base.merge(t);
                }
            }
        }
        resolvedById_[def.id] = std::move(resolved);
        byId_[def.id] = def;
    }
}

const TilesetDefinition* TilesetCatalog::definition(int tilesetId) const noexcept {
    auto it = byId_.find(tilesetId);
    return it == byId_.end() ? nullptr : &it->second;
}

std::optional<ResolvedTileProperties> TilesetCatalog::propertiesOf(const TilePlacement& placement) const {
    auto defIt = byId_.find(placement.tilesetId);
    if (defIt == byId_.end()) return std::nullopt;
    auto resIt = resolvedById_.find(placement.tilesetId);
    if (resIt != resolvedById_.end()) {
        auto cellIt = resIt->second.find({placement.srcTileX, placement.srcTileY});
        if (cellIt != resIt->second.end()) return cellIt->second;
    }
    if (defIt->second.defaultMaterial.empty()) return ResolvedTileProperties{};
    ResolvedTileProperties p;
    p.material = defIt->second.defaultMaterial;
    return p;
}

bool TilesetCatalog::blocks(const MapCell& cell) const {
    for (const auto& [layer, placement] : cell.layers) {
        (void)layer;
        const auto props = propertiesOf(placement);
        if (props.has_value() && props->blocks) return true;
    }
    return false;
}

int TilesetCatalog::moveCost(const MapCell& cell, const std::map<std::string, int>& tagOverrides) const {
    if (byId_.empty()) return 1;
    int base = 1;
    bool hasOverride = false;
    int overrideMax = 1;
    for (const auto& [layer, placement] : cell.layers) {
        (void)layer;
        const auto props = propertiesOf(placement);
        if (!props.has_value()) continue;
        const int c = std::clamp(props->moveCost, 1, 16);
        if (c > base) base = c;
        if (!tagOverrides.empty()) {
            for (const auto& tag : props->tags) {
                auto it = tagOverrides.find(tag);
                if (it == tagOverrides.end()) continue;
                const int clamped = std::clamp(it->second, 1, 16);
                if (!hasOverride || clamped > overrideMax) {
                    overrideMax = clamped;
                    hasOverride = true;
                }
            }
        }
    }
    return hasOverride ? overrideMax : base;
}

std::pair<MapDefinition, int> TilesetCatalog::withTileCollision(const MapDefinition& map) const {
    if (byId_.empty()) return {map, 0};
    int changed = 0;
    MapDefinition out = map;
    for (auto& cell : out.cells) {
        if (cell.attribute.is<tile_attr::None>() && blocks(cell)) {
            cell.attribute = tile_attr::Blocked{};
            ++changed;
        }
    }
    return {changed == 0 ? map : out, changed};
}

int Autotiler::canonicalBlob(int raw) noexcept {
    const int m = raw & 0xFF;
    int out = m & (kN | kE | kS | kW);
    if ((out & (kN | kE)) == (kN | kE) && (m & kNE) != 0) out |= kNE;
    if ((out & (kE | kS)) == (kE | kS) && (m & kSE) != 0) out |= kSE;
    if ((out & (kS | kW)) == (kS | kW) && (m & kSW) != 0) out |= kSW;
    if ((out & (kW | kN)) == (kW | kN) && (m & kNW) != 0) out |= kNW;
    return out;
}

const std::vector<int>& Autotiler::blob47Masks() {
    static const std::vector<int> kMasks = [] {
        std::set<int> uniq;
        for (int i = 0; i < 256; ++i) uniq.insert(canonicalBlob(i));
        return std::vector<int>(uniq.begin(), uniq.end());
    }();
    return kMasks;
}

const std::vector<int>& Autotiler::cardinal16Masks() {
    static const std::vector<int> kMasks = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
    return kMasks;
}

const std::vector<int>& Autotiler::masksOf(AutotileLayout layout) {
    return layout == AutotileLayout::BLOB_47 ? blob47Masks() : cardinal16Masks();
}

std::optional<Autotiler::Found> Autotiler::autotileOf(const TilePlacement& placement, const TilesetCatalog& catalog) {
    const TilesetDefinition* def = catalog.definition(placement.tilesetId);
    if (!def) return std::nullopt;
    const std::pair<int, int> key{placement.srcTileX, placement.srcTileY};
    for (const auto& a : def->autotiles) {
        const auto m = a.maskAt();
        if (m.find(key) != m.end()) {
            return Found{def->id, &a};
        }
    }
    return std::nullopt;
}

int Autotiler::maskAt(const MapDefinition& map, MapLayer layer, int x, int y, const Found& found, const TilesetCatalog& catalog) {
    std::set<std::string> names;
    names.insert(found.autotile->name);
    for (const auto& j : found.autotile->joins) names.insert(j);

    auto belongs = [&](int dx, int dy) -> bool {
        const MapCell* cell = map.getCell(x + dx, y + dy);
        if (!cell) return found.autotile->edgesJoin;
        auto it = cell->layers.find(layer);
        if (it == cell->layers.end()) return false;
        const auto other = autotileOf(it->second, catalog);
        if (!other.has_value()) return false;
        return (other->tilesetId == found.tilesetId && other->autotile->name == found.autotile->name) ||
               names.contains(other->autotile->name);
    };

    if (found.autotile->layout == AutotileLayout::CARDINAL_16) {
        return (belongs(0, -1) ? 1 : 0) | (belongs(1, 0) ? 2 : 0) |
               (belongs(0, 1) ? 4 : 0) | (belongs(-1, 0) ? 8 : 0);
    }
    return canonicalBlob(
        (belongs(0, -1) ? kN : 0) | (belongs(1, -1) ? kNE : 0) | (belongs(1, 0) ? kE : 0) |
        (belongs(1, 1) ? kSE : 0) | (belongs(0, 1) ? kS : 0) | (belongs(-1, 1) ? kSW : 0) |
        (belongs(-1, 0) ? kW : 0) | (belongs(-1, -1) ? kNW : 0)
    );
}

std::optional<std::pair<int, int>> Autotiler::pieceFor(const AutotileDefinition& autotile, int mask) {
    const auto p = autotile.pieces();
    auto it = p.find(mask);
    if (it != p.end()) return it->second;
    if (autotile.layout == AutotileLayout::BLOB_47) {
        auto it2 = p.find(mask & (kN | kE | kS | kW));
        if (it2 != p.end()) return it2->second;
    }
    return std::nullopt;
}

MapDefinition Autotiler::retile(const MapDefinition& map, MapLayer layer, const std::vector<std::pair<int, int>>& changed, const TilesetCatalog& catalog) {
    if (!catalog.hasAutotiles() || changed.empty()) return map;
    std::set<std::pair<int, int>> targets;
    for (const auto& [x, y] : changed) {
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (map.isInBounds(x + dx, y + dy)) targets.insert({x + dx, y + dy});
            }
        }
    }
    bool dirty = false;
    MapDefinition out = map;
    for (const auto& [x, y] : targets) {
        const MapCell* cell = map.getCell(x, y);
        if (!cell) continue;
        auto it = cell->layers.find(layer);
        if (it == cell->layers.end()) continue;
        const auto found = autotileOf(it->second, catalog);
        if (!found.has_value()) continue;
        const int mask = maskAt(map, layer, x, y, *found, catalog);
        const auto xy = pieceFor(*found->autotile, mask);
        if (!xy.has_value()) continue;
        if (xy->first == it->second.srcTileX && xy->second == it->second.srcTileY) continue;
        TilePlacement nextP = it->second;
        nextP.srcTileX = xy->first;
        nextP.srcTileY = xy->second;
        out.cells[static_cast<size_t>(out.cellIndex(x, y))].layers[layer] = nextP;
        dirty = true;
    }
    return dirty ? out : map;
}

MapDefinition Autotiler::retileAll(const MapDefinition& map, const TilesetCatalog& catalog) {
    if (!catalog.hasAutotiles()) return map;
    std::vector<std::pair<int, int>> all;
    all.reserve(static_cast<size_t>(map.width * map.height));
    for (int y = 0; y < map.height; ++y) {
        for (int x = 0; x < map.width; ++x) all.emplace_back(x, y);
    }
    MapDefinition out = map;
    for (MapLayer layer : kAllMapLayers) {
        out = retile(out, layer, all, catalog);
    }
    return out;
}

std::vector<std::pair<std::string, std::string>> Autotiler::problems(const AutotileDefinition& a) {
    std::vector<std::pair<std::string, std::string>> out;
    if (!TilesetDefinition::isValidName(a.name)) {
        out.emplace_back("name", "name must be lowercase letters, digits and _ (1..32), got '" + a.name + "'");
    }
    if (a.x < 0 || a.y < 0) out.emplace_back("x", "x and y must be >= 0");
    if (a.columns < 0 || a.columns > 64) out.emplace_back("columns", "columns must be 0 to 64");
    const auto& validVec = masksOf(a.layout);
    const std::set<int> valid(validVec.begin(), validVec.end());
    for (size_t i = 0; i < a.cells.size(); ++i) {
        const auto& c = a.cells[i];
        if (!valid.contains(c.mask)) {
            out.emplace_back("cells/" + std::to_string(i) + "/mask", "invalid mask " + std::to_string(c.mask));
        }
        if (c.x < 0 || c.y < 0) {
            out.emplace_back("cells/" + std::to_string(i) + "/x", "x and y must be >= 0");
        }
    }
    std::map<std::pair<int, int>, int> counts;
    for (const auto& [m, xy] : a.pieces()) {
        (void)m;
        counts[xy] += 1;
    }
    for (const auto& [xy, count] : counts) {
        if (count > 1) {
            out.emplace_back("cells", "two masks share tile (" + std::to_string(xy.first) + "," + std::to_string(xy.second) + ")");
            break;
        }
    }
    return out;
}

} // namespace morgana::domain::map
