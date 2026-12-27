#include "editor/TilesetRules.hpp"

#include <algorithm>
#include <array>
#include <set>

namespace morgana::editor {

namespace {
constexpr int kN = 1, kNE = 2, kE = 4, kSE = 8, kS = 16, kSW = 32, kW = 64, kNW = 128;

bool cellHasOnlyBlockedAttr(const world::MapCell& cell) {
    if (cell.attributes.size() != 1) return false;
    const auto& a = cell.attributes[0];
    return a.is_object() && a.value("_type", "") == "blocked";
}

bool cellHasAnyBlockingTile(const world::MapCell& cell, const TilesetRules& rules) {
    for (const auto& opt : cell.layers) {
        if (!opt.has_value()) continue;
        const auto p = rules.resolve(opt->tilesetId, opt->srcTileX, opt->srcTileY);
        if (p.hasBlocks && p.blocks) return true;
    }
    return false;
}
} // namespace

int TilesetRules::canonicalBlobMask(int rawMask) {
    const int m = rawMask & 0xFF;
    int out = m & (kN | kE | kS | kW);
    if ((out & (kN | kE)) == (kN | kE) && (m & kNE) != 0) out |= kNE;
    if ((out & (kE | kS)) == (kE | kS) && (m & kSE) != 0) out |= kSE;
    if ((out & (kS | kW)) == (kS | kW) && (m & kSW) != 0) out |= kSW;
    if ((out & (kW | kN)) == (kW | kN) && (m & kNW) != 0) out |= kNW;
    return out;
}

const std::vector<int>& TilesetRules::blob47Masks() {
    static const std::vector<int> kMasks = [] {
        std::set<int> uniq;
        for (int i = 0; i < 256; ++i) uniq.insert(canonicalBlobMask(i));
        return std::vector<int>(uniq.begin(), uniq.end());
    }();
    return kMasks;
}

const std::vector<int>& TilesetRules::cardinal16Masks() {
    static const std::vector<int> kMasks = [] {
        std::vector<int> v(16);
        for (int i = 0; i < 16; ++i) v[static_cast<std::size_t>(i)] = i;
        return v;
    }();
    return kMasks;
}

void TilesetRules::clear() {
    docs_.clear();
    hasAutotiles_ = false;
}

void TilesetRules::load(const std::unordered_map<int, nlohmann::json>& tilesetDocs) {
    clear();
    for (const auto& [id, json] : tilesetDocs) {
        if (!json.is_object()) continue;
        TilesetRuleDoc doc;
        doc.id = json.value("id", id);
        if (json.contains("defaultMaterial") && json["defaultMaterial"].is_string()) {
            doc.defaultMaterial = json["defaultMaterial"].get<std::string>();
        }
        if (json.contains("tiles") && json["tiles"].is_array()) {
            for (const auto& t : json["tiles"]) {
                if (!t.is_object()) continue;
                TilePropRect r;
                r.x = t.value("x", 0);
                r.y = t.value("y", 0);
                r.width = std::max(1, t.value("width", 1));
                r.height = std::max(1, t.value("height", 1));
                if (t.contains("blocks") && t["blocks"].is_boolean()) {
                    r.hasBlocks = true;
                    r.blocks = t["blocks"].get<bool>();
                }
                if (t.contains("flat") && t["flat"].is_boolean()) {
                    r.hasFlat = true;
                    r.flat = t["flat"].get<bool>();
                }
                if (t.contains("material") && t["material"].is_string()) {
                    r.material = t["material"].get<std::string>();
                }
                r.animationFrames = t.value("animationFrames", 0);
                r.animationSpeedMs = t.value("animationSpeedMs", 0);
                r.animationFrameStep = t.value("animationFrameStep", 0);
                if (t.contains("tags") && t["tags"].is_array()) {
                    for (const auto& tg : t["tags"]) {
                        if (tg.is_string()) r.tags.push_back(tg.get<std::string>());
                    }
                }
                doc.tiles.push_back(std::move(r));
            }
        }
        if (json.contains("autotiles") && json["autotiles"].is_array()) {
            for (const auto& a : json["autotiles"]) {
                if (!a.is_object()) continue;
                AutotileDef def;
                def.name = a.value("name", "");
                if (def.name.empty()) continue;
                def.cardinal16 = (a.value("layout", "BLOB_47") == "CARDINAL_16");
                def.x = a.value("x", 0);
                def.y = a.value("y", 0);
                def.columns = a.value("columns", 0);
                def.edgesJoin = a.value("edgesJoin", true);
                if (a.contains("joins") && a["joins"].is_array()) {
                    for (const auto& jn : a["joins"]) {
                        if (jn.is_string()) def.joins.push_back(jn.get<std::string>());
                    }
                }
                const int cols = def.columns > 0 ? def.columns : (def.cardinal16 ? 4 : 8);
                const auto& masks = def.cardinal16 ? cardinal16Masks() : blob47Masks();
                for (std::size_t i = 0; i < masks.size(); ++i) {
                    const int px = def.x + static_cast<int>(i % static_cast<std::size_t>(cols));
                    const int py = def.y + static_cast<int>(i / static_cast<std::size_t>(cols));
                    def.maskToXY[masks[i]] = {px, py};
                }
                if (a.contains("cells") && a["cells"].is_array()) {
                    for (const auto& c : a["cells"]) {
                        if (!c.is_object()) continue;
                        def.maskToXY[c.value("mask", 0)] = {c.value("x", 0), c.value("y", 0)};
                    }
                }
                for (const auto& [m, xy] : def.maskToXY) {
                    def.xyToMask[packXY(xy.first, xy.second)] = m;
                }
                doc.autotiles.push_back(std::move(def));
                hasAutotiles_ = true;
            }
        }
        docs_[doc.id] = std::move(doc);
    }
}

ResolvedTileProps TilesetRules::resolve(int tilesetId, int x, int y) const {
    ResolvedTileProps out;
    auto it = docs_.find(tilesetId);
    if (it == docs_.end()) return out;
    const auto& doc = it->second;
    out.material = doc.defaultMaterial;
    std::set<std::string> tags;
    for (const auto& r : doc.tiles) {
        if (x < r.x || y < r.y || x >= r.x + r.width || y >= r.y + r.height) continue;
        if (r.hasBlocks) { out.hasBlocks = true; out.blocks = r.blocks; }
        if (r.hasFlat) { out.hasFlat = true; out.flat = r.flat; }
        if (!r.material.empty()) out.material = r.material;
        if (r.animationFrames > 0) out.animationFrames = r.animationFrames;
        if (r.animationSpeedMs > 0) out.animationSpeedMs = r.animationSpeedMs;
        if (r.animationFrameStep > 0) out.animationFrameStep = r.animationFrameStep;
        for (const auto& tg : r.tags) tags.insert(tg);
    }
    out.tags.assign(tags.begin(), tags.end());
    return out;
}

TilesetRules::FoundAutotile TilesetRules::findAutotile(const world::TileRef& ref) const {
    auto it = docs_.find(ref.tilesetId);
    if (it == docs_.end()) return {};
    const auto packed = packXY(ref.srcTileX, ref.srcTileY);
    for (const auto& a : it->second.autotiles) {
        if (a.xyToMask.find(packed) != a.xyToMask.end()) {
            return {it->second.id, &a};
        }
    }
    return {};
}

int TilesetRules::computeMask(
    const world::MapDefinition& map,
    world::MapLayer layer,
    int x,
    int y,
    const FoundAutotile& found
) const {
    const auto lIdx = static_cast<std::size_t>(layer);
    const auto belongs = [&](int dx, int dy) -> bool {
        const auto* cell = map.cellAt(x + dx, y + dy);
        if (!cell) return found.def->edgesJoin;
        const auto& opt = cell->layers[lIdx];
        if (!opt.has_value()) return false;
        const auto other = findAutotile(*opt);
        if (!other.def) return false;
        if (other.tilesetId == found.tilesetId && other.def->name == found.def->name) return true;
        return std::find(found.def->joins.begin(), found.def->joins.end(), other.def->name) != found.def->joins.end();
    };
    if (found.def->cardinal16) {
        return (belongs(0, -1) ? 1 : 0) |
               (belongs(1, 0) ? 2 : 0) |
               (belongs(0, 1) ? 4 : 0) |
               (belongs(-1, 0) ? 8 : 0);
    }
    const int raw = (belongs(0, -1) ? kN : 0) |
                    (belongs(1, -1) ? kNE : 0) |
                    (belongs(1, 0) ? kE : 0) |
                    (belongs(1, 1) ? kSE : 0) |
                    (belongs(0, 1) ? kS : 0) |
                    (belongs(-1, 1) ? kSW : 0) |
                    (belongs(-1, 0) ? kW : 0) |
                    (belongs(-1, -1) ? kNW : 0);
    return canonicalBlobMask(raw);
}

bool TilesetRules::retileNeighborhood(world::MapDefinition& map, world::MapLayer layer, int cx, int cy) const {
    if (!hasAutotiles_) return false;
    bool changed = false;
    const auto lIdx = static_cast<std::size_t>(layer);
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const int tx = cx + dx;
            const int ty = cy + dy;
            auto* cell = map.cellAtMut(tx, ty);
            if (!cell || !cell->layers[lIdx].has_value()) continue;
            auto& ref = *cell->layers[lIdx];
            const auto found = findAutotile(ref);
            if (!found.def) continue;
            int mask = computeMask(map, layer, tx, ty, found);
            auto mIt = found.def->maskToXY.find(mask);
            if (mIt == found.def->maskToXY.end() && !found.def->cardinal16) {
                // Fall back to cardinal-only bits when a blob piece is omitted.
                mIt = found.def->maskToXY.find(mask & (kN | kE | kS | kW));
            }
            if (mIt == found.def->maskToXY.end()) continue;
            if (ref.srcTileX != mIt->second.first || ref.srcTileY != mIt->second.second) {
                ref.srcTileX = mIt->second.first;
                ref.srcTileY = mIt->second.second;
                changed = true;
            }
        }
    }
    return changed;
}

bool TilesetRules::applyOnPaint(
    world::MapDefinition& map,
    world::MapLayer layer,
    int x,
    int y,
    bool brushAnimOverride
) const {
    auto* cell = map.cellAtMut(x, y);
    if (!cell) return false;
    const auto lIdx = static_cast<std::size_t>(layer);
    if (!cell->layers[lIdx].has_value()) return false;
    bool changed = false;
    auto& ref = *cell->layers[lIdx];
    const auto props = resolve(ref.tilesetId, ref.srcTileX, ref.srcTileY);
    if (!brushAnimOverride && props.animationFrames > 1) {
        ref.animationFrames = props.animationFrames;
        if (props.animationSpeedMs > 0) ref.animationSpeedMs = props.animationSpeedMs;
        if (props.animationFrameStep > 0) ref.animationFrameStep = props.animationFrameStep;
        changed = true;
    }
    if (props.hasBlocks && props.blocks && cell->attributes.empty()) {
        if (world::setCellBlockedAttribute(*cell, true)) changed = true;
    }
    if (retileNeighborhood(map, layer, x, y)) changed = true;
    return changed;
}

bool TilesetRules::applyOnErase(world::MapDefinition& map, world::MapLayer layer, int x, int y) const {
    auto* cell = map.cellAtMut(x, y);
    if (!cell) return false;
    bool changed = false;
    if (cell->blocked && cellHasOnlyBlockedAttr(*cell) && !cellHasAnyBlockingTile(*cell, *this)) {
        if (world::setCellBlockedAttribute(*cell, false)) changed = true;
    }
    if (retileNeighborhood(map, layer, x, y)) changed = true;
    return changed;
}

} // namespace morgana::editor
