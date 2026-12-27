#include "world/TileStandees.hpp"

#include <algorithm>

namespace morgana::world {

namespace {

int intOr(const nlohmann::json& j, const char* name, int fallback) {
    const auto it = j.find(name);
    return it != j.end() && it->is_number_integer() ? it->get<int>() : fallback;
}

} // namespace

void TileStandees::load(const std::unordered_map<int, nlohmann::json>& tilesetDocs) {
    ++version_;
    byTile_.clear();
    for (const auto& [id, doc] : tilesetDocs) {
        const auto tiles = doc.is_object() ? doc.find("tiles") : doc.end();
        if (!doc.is_object() || tiles == doc.end() || !tiles->is_array()) continue;
        for (const auto& t : *tiles) {
            if (!t.is_object()) continue;
            const int base = intOr(t, "standeeBasePx", -1);
            if (base < 0) continue;
            const TileStandee s{std::clamp(intOr(t, "width", 1), 1, 256), std::clamp(intOr(t, "height", 1), 1, 256), base};
            byTile_[key(id, intOr(t, "x", 0), intOr(t, "y", 0))] = s;
        }
    }
}

MapDefinition TileStandees::withoutStandees(const MapDefinition& map) const {
    MapDefinition out = map;
    for (auto& cell : out.cells) {
        for (auto& layer : cell.layers) {
            if (!layer.has_value() || !find(*layer)) continue;
            layer.reset();
            cell.blocked = false;
        }
    }
    return out;
}

} // namespace morgana::world
