#include "world/WorldObjectSprites.hpp"

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <sstream>

namespace morgana::world {

namespace {

int intField(const nlohmann::json& j, const char* key) {
    if (!j.is_object() || !j.contains(key) || !j[key].is_number_integer()) return 0;
    return j[key].get<int>();
}

/** A tile when the tileset id is above 0 (0 means "no sprite"). */
std::optional<TileRef> tileOf(int tilesetId, int x, int y) {
    if (tilesetId <= 0 || x < 0 || y < 0) return std::nullopt;
    TileRef t;
    t.tilesetId = tilesetId;
    t.srcTileX = x;
    t.srcTileY = y;
    return t;
}

std::optional<long long> longOf(const std::map<std::string, std::string>& data, const char* key) {
    const auto it = data.find(key);
    if (it == data.end() || it->second.empty()) return std::nullopt;
    char* end = nullptr;
    const long long v = std::strtoll(it->second.c_str(), &end, 10);
    if (end == it->second.c_str()) return std::nullopt;
    return v;
}

} // namespace

void WorldObjectSprites::load(const nlohmann::json& def) {
    kindSprites_.clear();
    kindSizes_.clear();
    kindBlocks_.clear();
    kindLooks_.clear();
    crops_.clear();
    soilKind_.clear();
    claimRadii_.clear();
    if (!def.is_object()) return;
    if (def.contains("worldObjects") && def["worldObjects"].is_object()) {
        const auto& kinds = def["worldObjects"].value("kinds", nlohmann::json::array());
        for (const auto& k : kinds) {
            if (!k.is_object()) continue;
            const std::string id = k.value("id", "");
            const int w = std::clamp(k.value("widthTiles", 1), 1, 16);
            const int h = std::clamp(k.value("heightTiles", 1), 1, 16);
            if (!id.empty() && (w != 1 || h != 1)) kindSizes_[id] = {w, h};
            if (!id.empty()) kindBlocks_[id] = k.value("blocksMovement", true);
            if (auto t = tileOf(intField(k, "spriteTilesetId"), intField(k, "spriteTileX"), intField(k, "spriteTileY"))) {
                kindSprites_[id] = *t;
            }
            if (k.contains("looks") && k["looks"].is_array()) {
                auto& looks = kindLooks_[id];
                for (const auto& l : k["looks"]) {
                    if (!l.is_object() || !l.contains("id") || !l["id"].is_string()) continue;
                    looks[l["id"].get<std::string>()] = tileOf(intField(l, "spriteTilesetId"), intField(l, "spriteTileX"), intField(l, "spriteTileY"));
                }
            }
        }
    }
    if (def.contains("farming") && def["farming"].is_object()) {
        const auto& f = def["farming"];
        soilKind_ = f.value("soilKind", "");
        for (const auto& c : f.value("crops", nlohmann::json::array())) {
            if (!c.is_object()) continue;
            Crop crop;
            for (const auto& s : c.value("stages", nlohmann::json::array())) {
                crop.stages.push_back(tileOf(intField(s, "tilesetId"), intField(s, "tileX"), intField(s, "tileY")));
            }
            if (c.contains("witheredSprite") && c["witheredSprite"].is_object()) {
                const auto& w = c["witheredSprite"];
                crop.withered = tileOf(intField(w, "tilesetId"), intField(w, "tileX"), intField(w, "tileY"));
            }
            crops_[c.value("id", "")] = std::move(crop);
        }
    }
    if (def.contains("territory") && def["territory"].is_object()) {
        for (const auto& ck : def["territory"].value("claimKinds", nlohmann::json::array())) {
            if (!ck.is_object()) continue;
            const std::string kind = ck.value("kind", "");
            if (kind.empty()) continue;
            std::vector<int> radii;
            for (const auto& lv : ck.value("levels", nlohmann::json::array())) {
                if (lv.is_object()) radii.push_back(std::max(0, intField(lv, "radiusTiles")));
            }
            if (!radii.empty()) claimRadii_[kind] = std::move(radii);
        }
    }
}

void WorldObjectSprites::loadTilesets(const std::unordered_map<int, nlohmann::json>& tilesetDocs) {
    animatedRects_.clear();
    for (const auto& [id, doc] : tilesetDocs) {
        if (!doc.is_object() || !doc.contains("tiles") || !doc["tiles"].is_array()) continue;
        for (const auto& t : doc["tiles"]) {
            if (!t.is_object() || t.contains("standeeBasePx")) continue; // TileStandees has these
            AnimatedRect r;
            r.frames = std::clamp(intField(t, "animationFrames"), 0, 32);
            r.speedMs = std::clamp(intField(t, "animationSpeedMs"), 0, 60000);
            r.frameStep = std::clamp(intField(t, "animationFrameStep"), 0, 64);
            if (r.frames == 0 && r.speedMs == 0 && r.frameStep == 0) continue;
            r.x = intField(t, "x");
            r.y = intField(t, "y");
            r.width = std::max(1, intField(t, "width"));
            r.height = std::max(1, intField(t, "height"));
            animatedRects_[id].push_back(r);
        }
    }
}

TileRef WorldObjectSprites::animated(TileRef tile) const {
    const auto it = animatedRects_.find(tile.tilesetId);
    if (it == animatedRects_.end()) return tile;
    for (const auto& r : it->second) {
        if (tile.srcTileX < r.x || tile.srcTileY < r.y || tile.srcTileX >= r.x + r.width || tile.srcTileY >= r.y + r.height) continue;
        if (r.frames > 0) tile.animationFrames = r.frames;
        if (r.speedMs > 0) tile.animationSpeedMs = r.speedMs;
        if (r.frameStep > 0) tile.animationFrameStep = r.frameStep;
    }
    return tile;
}

int WorldObjectSprites::claimRadiusOf(const protocol::WorldObject& obj) const {
    const auto it = claimRadii_.find(obj.kind);
    if (it == claimRadii_.end() || it->second.empty()) return 0;
    int level = 1;
    if (const auto lv = longOf(obj.data, "level")) {
        level = static_cast<int>(*lv);
    }
    const int idx = std::clamp(level, 1, static_cast<int>(it->second.size())) - 1;
    return it->second[static_cast<std::size_t>(idx)];
}

int WorldObjectSprites::stageAt(const std::map<std::string, std::string>& data, long long tick) {
    const auto it = data.find("stages");
    if (it == data.end()) return 0;
    int stage = 0;
    int index = 0;
    std::stringstream ss(it->second);
    std::string part;
    while (std::getline(ss, part, ',')) {
        char* end = nullptr;
        const long long start = std::strtoll(part.c_str(), &end, 10);
        if (end != part.c_str() && start <= tick) stage = index;
        ++index;
    }
    return stage;
}

std::string WorldObjectSprites::lookIdAt(const std::map<std::string, std::string>& data, long long tick) {
    std::string id;
    if (const auto it = data.find("look"); it != data.end()) id = it->second;
    const auto it = data.find("lookAt");
    if (it == data.end()) return id;
    long long best = std::numeric_limits<long long>::min();
    std::stringstream ss(it->second);
    std::string part;
    while (std::getline(ss, part, ',')) {
        const auto colon = part.find(':');
        if (colon == std::string::npos || colon == 0) continue;
        char* end = nullptr;
        const long long at = std::strtoll(part.c_str(), &end, 10);
        if (end == part.c_str()) continue;
        while (end < part.c_str() + colon && *end == ' ') ++end;
        if (end != part.c_str() + colon) continue;
        if (at <= tick && at >= best) {
            best = at;
            std::string named = part.substr(colon + 1);
            const auto first = named.find_first_not_of(' ');
            const auto last = named.find_last_not_of(' ');
            id = first == std::string::npos ? std::string() : named.substr(first, last - first + 1);
        }
    }
    return id;
}

WorldObjectLook WorldObjectSprites::lookOf(const protocol::WorldObject& obj, long long tick) const {
    WorldObjectLook look;
    if (const auto sz = kindSizes_.find(obj.kind); sz != kindSizes_.end()) {
        look.widthTiles = sz->second.first;
        look.heightTiles = sz->second.second;
    }
    if (const auto bl = kindBlocks_.find(obj.kind); bl != kindBlocks_.end()) {
        look.blocksMovement = bl->second;
    }
    std::optional<TileRef> base;
    if (const auto k = kindSprites_.find(obj.kind); k != kindSprites_.end()) base = k->second;
    if (const auto kl = kindLooks_.find(obj.kind); kl != kindLooks_.end()) {
        const std::string id = lookIdAt(obj.data, tick);
        if (!id.empty()) {
            if (id == "ready") look.ready = true;
            if (const auto l = kl->second.find(id); l != kl->second.end()) base = l->second;
        }
    }
    if (base) look.layers.push_back(animated(*base));
    if (soilKind_.empty() || obj.kind != soilKind_) return look;

    if (const auto watered = longOf(obj.data, "wateredUntil")) look.watered = *watered > tick;
    const auto cropId = obj.data.find("crop");
    if (cropId == obj.data.end()) return look;
    const auto crop = crops_.find(cropId->second);
    if (crop == crops_.end() || crop->second.stages.empty()) return look;

    const auto witherAt = longOf(obj.data, "witherAt");
    if (witherAt && tick >= *witherAt && crop->second.withered) {
        look.layers.push_back(animated(*crop->second.withered));
        return look;
    }
    const int stage = std::min(stageAt(obj.data, tick), static_cast<int>(crop->second.stages.size()) - 1);
    if (crop->second.stages.size() > 1 && stage >= static_cast<int>(crop->second.stages.size()) - 1) {
        look.ready = true;
    }
    if (const auto& t = crop->second.stages[static_cast<size_t>(stage)]) look.layers.push_back(animated(*t));
    return look;
}

} // namespace morgana::world
