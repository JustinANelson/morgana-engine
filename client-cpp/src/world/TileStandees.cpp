#include "world/TileStandees.hpp"

#include <algorithm>
#include <cmath>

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
            TileStandee s{std::clamp(intOr(t, "width", 1), 1, 256), std::clamp(intOr(t, "height", 1), 1, 256), base, {}};
            if (const auto turns = t.find("standeeTurns"); turns != t.end() && turns->is_array()) {
                for (const auto& v : *turns) {
                    if (v.is_object()) s.turns.push_back(TileRef{intOr(v, "tilesetId", 0), intOr(v, "x", 0), intOr(v, "y", 0)});
                }
            }
            s.frames = std::clamp(intOr(t, "animationFrames", 1), 1, 32);
            s.speedMs = std::clamp(intOr(t, "animationSpeedMs", 250), 16, 60000);
            s.frameStep = std::clamp(intOr(t, "animationFrameStep", s.widthTiles), 1, 64);
            const auto spread = t.find("animationSpread");
            s.spread = spread != t.end() && spread->is_boolean() && spread->get<bool>();
            byTile_[key(id, intOr(t, "x", 0), intOr(t, "y", 0))] = s;
        }
    }
}

std::uint64_t TileStandee::startMs(int tileX, int tileY) const {
    if (!spread || frames <= 1) return 0;
    std::uint32_t h = static_cast<std::uint32_t>(tileX) * 73856093u ^ static_cast<std::uint32_t>(tileY) * 19349663u;
    h = (h ^ (h >> 13)) * 1274126177u; // neighbours must land far apart
    return (h >> 8) % (static_cast<std::uint64_t>(frames) * static_cast<std::uint64_t>(speedMs));
}

TileRef TileStandee::animated(TileRef tile) const {
    if (tile.animationFrames <= 1 && frames > 1) {
        tile.animationFrames = frames;
        tile.animationSpeedMs = speedMs;
        tile.animationFrameStep = frameStep;
    }
    return tile;
}

int TileStandee::viewAt(float yawRad) const {
    const int views = static_cast<int>(turns.size()) + 1;
    if (views == 1) return 0;
    const int step = static_cast<int>(std::lround(yawRad * static_cast<float>(views) / 6.28318530718f)) % views;
    return step < 0 ? step + views : step;
}

TileRef TileStandees::facing(const TileRef& tile, float yawRad) const {
    const TileStandee* s = find(tile);
    const int view = s ? s->viewAt(yawRad) : 0;
    if (view == 0) return tile;
    const TileRef& turned = s->turns[static_cast<std::size_t>(view - 1)];
    return find(turned) ? turned : tile;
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
