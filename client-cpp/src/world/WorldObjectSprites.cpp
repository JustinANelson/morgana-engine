#include "world/WorldObjectSprites.hpp"

#include <algorithm>
#include <cstdlib>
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
    crops_.clear();
    soilKind_.clear();
    if (!def.is_object()) return;
    if (def.contains("worldObjects") && def["worldObjects"].is_object()) {
        const auto& kinds = def["worldObjects"].value("kinds", nlohmann::json::array());
        for (const auto& k : kinds) {
            if (!k.is_object()) continue;
            if (auto t = tileOf(intField(k, "spriteTilesetId"), intField(k, "spriteTileX"), intField(k, "spriteTileY"))) {
                kindSprites_[k.value("id", "")] = *t;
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

WorldObjectLook WorldObjectSprites::lookOf(const protocol::WorldObject& obj, long long tick) const {
    WorldObjectLook look;
    if (const auto k = kindSprites_.find(obj.kind); k != kindSprites_.end()) look.layers.push_back(k->second);
    if (soilKind_.empty() || obj.kind != soilKind_) return look;

    if (const auto watered = longOf(obj.data, "wateredUntil")) look.watered = *watered > tick;
    const auto cropId = obj.data.find("crop");
    if (cropId == obj.data.end()) return look;
    const auto crop = crops_.find(cropId->second);
    if (crop == crops_.end() || crop->second.stages.empty()) return look;

    const auto witherAt = longOf(obj.data, "witherAt");
    if (witherAt && tick >= *witherAt && crop->second.withered) {
        look.layers.push_back(*crop->second.withered);
        return look;
    }
    const int stage = std::min(stageAt(obj.data, tick), static_cast<int>(crop->second.stages.size()) - 1);
    if (const auto& t = crop->second.stages[static_cast<size_t>(stage)]) look.layers.push_back(*t);
    return look;
}

} // namespace morgana::world
