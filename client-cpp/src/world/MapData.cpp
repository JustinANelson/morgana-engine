#include "world/MapData.hpp"

#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace morgana::world {

const MapCell* MapDefinition::cellAt(int x, int y) const {
    if (x < 0 || y < 0 || x >= width || y >= height) return nullptr;
    const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
    if (idx >= cells.size()) return nullptr;
    return &cells[idx];
}

MapCell* MapDefinition::cellAtMut(int x, int y) {
    if (x < 0 || y < 0 || x >= width || y >= height) return nullptr;
    const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
    if (idx >= cells.size()) return nullptr;
    return &cells[idx];
}

bool MapDefinition::isBlocked(int x, int y) const {
    const auto* c = cellAt(x, y);
    return c == nullptr || c->blocked;
}

void MapDefinition::applyTileChange(const protocol::TileChange& tc) {
    if (tc.x < 0 || tc.y < 0 || tc.x >= width || tc.y >= height) return;
    const std::size_t idx = static_cast<std::size_t>(tc.y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(tc.x);
    if (idx >= cells.size()) return;
    auto& cell = cells[idx];
    cell.blocked = tc.blocked;
    for (std::size_t i = 0; i < 5; ++i) {
        if (tc.layers[i].has_value()) {
            const auto& lr = *tc.layers[i];
            cell.layers[i] = TileRef{lr.tilesetId, lr.srcTileX, lr.srcTileY, 1, 250, 1};
        } else {
            cell.layers[i].reset();
        }
    }
}

/** Null members mean "not set" on the wire; dropping them lets value() fall back to its default. */
static nlohmann::json withoutNulls(const nlohmann::json& j) {
    if (j.is_object()) {
        nlohmann::json out = nlohmann::json::object();
        for (const auto& [key, value] : j.items()) {
            if (!value.is_null()) out[key] = withoutNulls(value);
        }
        return out;
    }
    if (j.is_array()) {
        nlohmann::json out = nlohmann::json::array();
        for (const auto& value : j) out.push_back(withoutNulls(value));
        return out;
    }
    return j;
}

nlohmann::json rewriteCommandDiscriminator(const nlohmann::json& j, const std::string& fromKey, const std::string& toKey) {
    if (j.is_object()) {
        nlohmann::json out = nlohmann::json::object();
        for (const auto& [key, value] : j.items()) {
            if (key == fromKey && !j.contains(toKey)) {
                out[toKey] = rewriteCommandDiscriminator(value, fromKey, toKey);
            } else {
                out[key] = rewriteCommandDiscriminator(value, fromKey, toKey);
            }
        }
        return out;
    }
    if (j.is_array()) {
        nlohmann::json out = nlohmann::json::array();
        for (const auto& value : j) {
            out.push_back(rewriteCommandDiscriminator(value, fromKey, toKey));
        }
        return out;
    }
    return j;
}

static nlohmann::json readJsonFile(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) throw std::runtime_error("Failed to open JSON file: " + path);
    nlohmann::json j;
    in >> j;
    return j;
}

SpriteProfile parseSpriteProfile(const nlohmann::json& sprites) {
    SpriteProfile profile;
    if (sprites.is_object()) {
        const auto s = withoutNulls(sprites);
        // A missing size means the engine's default cell (SpriteProfile.CLASSIC_CELL_SIZE, 32 px): the server leaves out
        // fields that hold their default, so a 32 px game's character list arrives without cellWidth.
        profile.cellWidth = s.value("cellWidth", 32);
        profile.cellHeight = s.value("cellHeight", 32);
        profile.paperdollingV2 = s.value("paperdollingV2", false);
        if (s.contains("stateFrames") && s["stateFrames"].is_object()) {
            const auto& sf = s["stateFrames"];
            profile.idleFrames = sf.value("idle", 2);
            profile.walkFrames = sf.value("walk", 4);
            profile.attackFrames = sf.value("attack", 6);
            profile.castFrames = sf.value("cast", 4);
            profile.harvestFrames = sf.value("harvest", 4);
            profile.jumpFrames = sf.value("jump", 3);
            profile.hurtFrames = sf.value("hurt", 2);
            profile.pickupFrames = sf.value("pickup", 0);
        }
        if (s.contains("uiHeights") && s["uiHeights"].is_object()) {
            for (const auto& [k, v] : s["uiHeights"].items()) {
                if (v.is_number_integer()) {
                    try {
                        profile.uiHeights[std::stoi(k)] = v.get<int>();
                    } catch (...) {}
                }
            }
        }
    }
    return profile;
}

GameMetadata parseGameMetadata(const nlohmann::json& gameDefinition) {
    const auto j = withoutNulls(gameDefinition);
    GameMetadata out;
    out.id = j.value("id", "");
    out.name = j.value("name", "");
    if (j.contains("sprites")) out.sprites = parseSpriteProfile(j["sprites"]);
    if (j.contains("hud")) out.hud = ui::parseHud(j["hud"]);
    if (j.contains("ui") && j["ui"].is_object()) {
        const std::string cam = j["ui"].value("camera", "flat");
        out.defaultCameraTilt = cam == "tilted" ? 1 : (cam == "steep" ? 2 : 0);
        const float yawDeg = std::clamp(j["ui"].value("cameraYawDeg", 0.0f), -180.0f, 180.0f);
        out.defaultCameraYawRad = yawDeg * 0.017453292519943295f;
        out.cameraLock = j["ui"].value("cameraLock", false);
        out.mapTransition = j["ui"].value("mapTransition", std::string("none"));
        out.nameRangeTiles = std::clamp(j["ui"].value("nameRangeTiles", 0), 0, 64);
        out.uiSkin = j["ui"].value("skin", std::string("classic"));
    }
    if (j.contains("combat") && j["combat"].is_object()) {
        out.actionCombat = (j["combat"].value("module", "") == "action");
    }
    if (j.contains("clock")) out.clock = parseGameClock(j["clock"]);
    if (j.contains("farming") && j["farming"].is_object()) {
        out.hasFarming = true;
        const auto& f = j["farming"];
        auto ints = [&f](const char* key, std::vector<int>& into) {
            if (!f.contains(key) || !f[key].is_array()) return;
            for (const auto& v : f[key]) {
                if (v.is_number_integer()) into.push_back(v.get<int>());
            }
        };
        ints("tillableMapIds", out.tillableMapIds);
        ints("tillToolItemIds", out.tillToolItemIds);
    }
    if (j.contains("appearance") && j["appearance"].is_object()) {
        protocol::CharacterAppearanceCatalog cat;
        protocol::from_json(j["appearance"], cat);
        out.appearance = std::move(cat);
    }
    if (j.contains("attributes") && j["attributes"].is_array()) {
        for (const auto& ja : j["attributes"]) {
            AttributeDef a;
            a.id = ja.value("id", "");
            a.name = ja.value("name", a.id);
            a.shortName = ja.value("short", a.id);
            a.base = ja.value("base", 10);
            a.allocatable = ja.value("allocatable", true);
            if (!a.id.empty()) out.attributes.push_back(std::move(a));
        }
    }
    if (j.contains("vitals") && j["vitals"].is_array()) {
        for (const auto& jv : j["vitals"]) {
            VitalDef v;
            v.id = jv.value("id", "");
            v.name = jv.value("name", v.id);
            v.shortName = jv.value("short", v.id);
            v.colorHex = jv.value("color", "#dc2626");
            if (jv.contains("role") && jv["role"].is_string()) v.role = jv["role"].get<std::string>();
            if (!v.id.empty()) out.vitals.push_back(std::move(v));
        }
    }
    if (j.contains("equipmentPassives") && j["equipmentPassives"].is_object() &&
        j["equipmentPassives"].value("enabled", true) &&
        j["equipmentPassives"].contains("categories") && j["equipmentPassives"]["categories"].is_array()) {
        for (const auto& jc : j["equipmentPassives"]["categories"]) {
            if (!jc.is_object()) continue;
            EquipmentPassiveCategorySummary cat;
            cat.id = jc.value("id", "");
            cat.name = jc.value("name", cat.id);
            cat.unlockProficiencyLevel = jc.value("unlockProficiencyLevel", 3);
            cat.passiveName = jc.value("passiveName", cat.name);
            cat.passiveDescription = jc.value("passiveDescription", "");
            if (jc.contains("itemTypes") && jc["itemTypes"].is_array()) {
                for (const auto& it : jc["itemTypes"]) {
                    if (it.is_string()) cat.itemTypes.push_back(it.get<std::string>());
                }
            }
            if (!cat.id.empty()) out.equipmentPassives.push_back(std::move(cat));
        }
    }
    if (j.contains("equipmentSlots") && j["equipmentSlots"].is_array()) {
        for (const auto& je : j["equipmentSlots"]) {
            EquipmentSlotDef es;
            es.id = je.value("id", "");
            es.label = je.value("short", je.value("name", es.id));
            if (!es.id.empty()) out.equipmentSlots.push_back(std::move(es));
        }
    }
    if (out.equipmentSlots.empty()) {
        out.equipmentSlots = {
            {"WEAPON", "WPN"}, {"SHIELD", "SHD"}, {"HELMET", "HLM"},
            {"ARMOR", "ARM"}, {"BOOTS", "BTS"}, {"RING", "RNG"},
            {"AMULET", "AML"}, {"TOOL", "TOL"}, {"AMMO", "AMO"}
        };
    }
    return out;
}

nlohmann::json loadRawJsonFile(const std::string& jsonPath) {
    return readJsonFile(jsonPath);
}

GameMetadata loadGameMetadata(const std::string& gameJsonPath) {
    return parseGameMetadata(readJsonFile(gameJsonPath));
}

static std::optional<TileRef> parseTileRef(const nlohmann::json& j) {
    if (!j.is_object()) return std::nullopt;
    TileRef t;
    t.tilesetId = j.value("tilesetId", 0);
    if (t.tilesetId <= 0) return std::nullopt;
    t.srcTileX = j.value("srcTileX", 0);
    t.srcTileY = j.value("srcTileY", 0);
    t.animationFrames = std::max(1, j.value("animationFrames", 1));
    t.animationSpeedMs = std::max(1, j.value("animationSpeedMs", 250));
    t.animationFrameStep = std::max(1, j.value("animationFrameStep", 1));
    return t;
}

static std::string attributeTypeOf(const nlohmann::json& attr) {
    if (!attr.is_object()) return "none";
    // "pkt" on the wire, "_type" or "type" in files.
    return attr.value("pkt", attr.value("_type", attr.value("type", std::string("none"))));
}

static nlohmann::json normalizeAttribute(const nlohmann::json& attr, const char* disc) {
    nlohmann::json out = attr.is_object() ? attr : nlohmann::json::object();
    const std::string t = attributeTypeOf(out);
    out.erase("pkt");
    out.erase("_type");
    out.erase("type");
    out[disc] = t;
    return out;
}

static void recomputeCellFlags(MapCell& cell) {
    cell.blocked = false;
    cell.isWarp = false;
    cell.isZGateway = false;
    cell.zGatewayTarget = 0;
    cell.zBlockMask = 0;
    cell.isTallGrass = false;
    cell.tallGrassColorHex = "#3E8E41";
    cell.tallGrassTipColorHex = "#74C365";
    cell.tallGrassSway = 1.0f;
    cell.tallGrassSoundId.clear();
    cell.isShallowWater = false;
    cell.shallowWaterColorHex = "#3A8EC2";
    cell.shallowWaterFoamColorHex = "#BCE8FF";
    cell.shallowWaterRipple = 1.0f;
    cell.shallowWaterSoundId.clear();
    for (const auto& a : cell.attributes) {
        const std::string t = attributeTypeOf(a);
        if (t == "blocked" || t == "resource_node") cell.blocked = true;
        if (t == "warp") cell.isWarp = true;
        if (t == "z_gateway") {
            cell.isZGateway = true;
            cell.zGatewayTarget = a.value("targetZ", 1);
        }
        if (t == "z_block") {
            const int zl = a.value("zLevel", 0);
            if (zl >= 0 && zl < 8) {
                cell.zBlockMask |= static_cast<std::uint8_t>(1u << zl);
            }
        }
        if (t == "tall_grass") {
            cell.isTallGrass = true;
            cell.tallGrassColorHex = a.value("colorHex", std::string("#3E8E41"));
            cell.tallGrassTipColorHex = a.value("tipColorHex", std::string("#74C365"));
            cell.tallGrassSway = std::clamp(a.value("swayStrength", 1.0f), 0.0f, 2.0f);
            cell.tallGrassSoundId = a.value("rustleSoundId", std::string());
        }
        if (t == "shallow_water") {
            cell.isShallowWater = true;
            cell.shallowWaterColorHex = a.value("colorHex", std::string("#3A8EC2"));
            cell.shallowWaterFoamColorHex = a.value("foamColorHex", std::string("#BCE8FF"));
            cell.shallowWaterRipple = std::clamp(a.value("rippleStrength", 1.0f), 0.0f, 2.0f);
            cell.shallowWaterSoundId = a.value("splashSoundId", std::string());
        }
    }
}

bool setCellBlockedAttribute(MapCell& cell, bool setBlocked) {
    if (setBlocked) {
        for (const auto& a : cell.attributes) {
            if (attributeTypeOf(a) == "blocked") {
                const bool wasBlocked = cell.blocked;
                recomputeCellFlags(cell);
                return !wasBlocked;
            }
        }
        cell.attributes.insert(cell.attributes.begin(), nlohmann::json{{"_type", "blocked"}});
        recomputeCellFlags(cell);
        return true;
    } else {
        const std::size_t before = cell.attributes.size();
        cell.attributes.erase(
            std::remove_if(cell.attributes.begin(), cell.attributes.end(), [](const nlohmann::json& a) {
                return attributeTypeOf(a) == "blocked";
            }),
            cell.attributes.end()
        );
        const bool changed = (cell.attributes.size() != before) || cell.blocked;
        recomputeCellFlags(cell);
        return changed;
    }
}

void setCellLightAttribute(MapCell& cell, float radiusPixels, const std::string& colorHex, float intensity, bool flicker) {
    nlohmann::json lightAttr{
        {"_type", "light_source"},
        {"radiusPixels", radiusPixels},
        {"colorHex", colorHex},
        {"intensity", intensity},
        {"flicker", flicker}
    };
    for (auto& a : cell.attributes) {
        if (attributeTypeOf(a) == "light_source") {
            a = std::move(lightAttr);
            return;
        }
    }
    cell.attributes.push_back(std::move(lightAttr));
}

bool removeCellLightAttribute(MapCell& cell) {
    const std::size_t before = cell.attributes.size();
    cell.attributes.erase(
        std::remove_if(cell.attributes.begin(), cell.attributes.end(), [](const nlohmann::json& a) {
            return attributeTypeOf(a) == "light_source";
        }),
        cell.attributes.end()
    );
    return cell.attributes.size() != before;
}

void setCellTallGrassAttribute(
    MapCell& cell,
    const std::string& colorHex,
    const std::string& tipColorHex,
    float swayStrength,
    const std::string& rustleSoundId
) {
    nlohmann::json attr{
        {"_type", "tall_grass"},
        {"colorHex", colorHex},
        {"tipColorHex", tipColorHex},
        {"swayStrength", std::clamp(swayStrength, 0.0f, 2.0f)},
        {"rustleSoundId", rustleSoundId}
    };
    bool replaced = false;
    for (auto& a : cell.attributes) {
        if (attributeTypeOf(a) == "tall_grass") {
            a = std::move(attr);
            replaced = true;
            break;
        }
    }
    if (!replaced) {
        cell.attributes.push_back(std::move(attr));
    }
    recomputeCellFlags(cell);
}

bool removeCellTallGrassAttribute(MapCell& cell) {
    const std::size_t before = cell.attributes.size();
    cell.attributes.erase(
        std::remove_if(cell.attributes.begin(), cell.attributes.end(), [](const nlohmann::json& a) {
            return attributeTypeOf(a) == "tall_grass";
        }),
        cell.attributes.end()
    );
    const bool changed = (cell.attributes.size() != before) || cell.isTallGrass;
    recomputeCellFlags(cell);
    return changed;
}

void setCellShallowWaterAttribute(
    MapCell& cell,
    const std::string& colorHex,
    const std::string& foamColorHex,
    float rippleStrength,
    const std::string& splashSoundId
) {
    nlohmann::json attr{
        {"_type", "shallow_water"},
        {"colorHex", colorHex},
        {"foamColorHex", foamColorHex},
        {"rippleStrength", std::clamp(rippleStrength, 0.0f, 2.0f)},
        {"splashSoundId", splashSoundId}
    };
    bool replaced = false;
    for (auto& a : cell.attributes) {
        if (attributeTypeOf(a) == "shallow_water") {
            a = std::move(attr);
            replaced = true;
            break;
        }
    }
    if (!replaced) {
        cell.attributes.push_back(std::move(attr));
    }
    recomputeCellFlags(cell);
}

bool removeCellShallowWaterAttribute(MapCell& cell) {
    const std::size_t before = cell.attributes.size();
    cell.attributes.erase(
        std::remove_if(cell.attributes.begin(), cell.attributes.end(), [](const nlohmann::json& a) {
            return attributeTypeOf(a) == "shallow_water";
        }),
        cell.attributes.end()
    );
    const bool changed = (cell.attributes.size() != before) || cell.isShallowWater;
    recomputeCellFlags(cell);
    return changed;
}

static bool isBlockingAttribute(const nlohmann::json& attr) {
    const std::string type = attributeTypeOf(attr);
    return type == "blocked" || type == "resource_node";
}

static bool isWarpAttribute(const nlohmann::json& attr) {
    if (!attr.is_object()) return false;
    const std::string type = attr.value("pkt", attr.value("_type", attr.value("type", "none")));
    return type == "warp";
}

/**
 * The glow of a `light_source` tile attribute ([attr], on the tile at [x], [y]; its radius in pixels over [tileSize]),
 * or nothing for any other attribute. Missing fields take the server's defaults (the wire leaves defaults out).
 */
static std::optional<MapLight> lightFromAttribute(const nlohmann::json& attr, int x, int y, int tileSize) {
    if (!attr.is_object()) return std::nullopt;
    const std::string type = attr.value("pkt", attr.value("_type", attr.value("type", "none")));
    if (type != "light_source") return std::nullopt;
    MapLight ml;
    ml.tileX = static_cast<float>(x);
    ml.tileY = static_cast<float>(y);
    ml.radiusTiles = std::clamp(attr.value("radiusPixels", 128.0f) / static_cast<float>(std::max(1, tileSize)), 0.5f, 16.0f);
    ml.colorHex = attr.value("colorHex", std::string("#FFAA44"));
    ml.intensity = std::clamp(attr.value("intensity", 0.85f), 0.0f, 1.5f);
    ml.flicker = attr.value("flicker", true);
    return ml;
}

/** The light a cell's attributes carry ([cj] as on the wire or in a file), placed at [x], [y]. */
static std::optional<MapLight> cellLight(const nlohmann::json& cj, int x, int y, int tileSize) {
    if (!cj.is_object()) return std::nullopt;
    if (cj.contains("attribute")) {
        if (auto l = lightFromAttribute(cj["attribute"], x, y, tileSize)) return l;
    }
    if (cj.contains("extraAttributes") && cj["extraAttributes"].is_array()) {
        for (const auto& extra : cj["extraAttributes"]) {
            if (auto l = lightFromAttribute(extra, x, y, tileSize)) return l;
        }
    }
    return std::nullopt;
}

static MapCell parseCell(const nlohmann::json& cj) {
    MapCell cell;
    if (!cj.is_object()) return cell;
    if (cj.contains("layers") && cj["layers"].is_object()) {
        const auto& ls = cj["layers"];
        static constexpr const char* kLayers[5] = {"GROUND", "MASK_1", "MASK_2", "FRINGE_1", "FRINGE_2"};
        for (std::size_t i = 0; i < 5; ++i) {
            if (ls.contains(kLayers[i])) cell.layers[i] = parseTileRef(ls[kLayers[i]]);
        }
    }
    if (cj.contains("attribute") && cj["attribute"].is_object()) {
        if (attributeTypeOf(cj["attribute"]) != "none") {
            cell.attributes.push_back(normalizeAttribute(cj["attribute"], "_type"));
        }
    }
    if (cj.contains("extraAttributes") && cj["extraAttributes"].is_array()) {
        for (const auto& extra : cj["extraAttributes"]) {
            if (extra.is_object() && attributeTypeOf(extra) != "none") {
                cell.attributes.push_back(normalizeAttribute(extra, "_type"));
            }
        }
    }
    recomputeCellFlags(cell);
    return cell;
}

void MapCache::put(MapDefinition map) {
    if (map.id <= 0) return;
    const int id = map.id;
    maps_[id] = std::move(map);
}

const MapDefinition* MapCache::find(int mapId) const {
    const auto it = maps_.find(mapId);
    return it == maps_.end() ? nullptr : &it->second;
}

void MapCache::applyTileChanges(int mapId, const std::vector<protocol::TileChange>& changes) {
    const auto it = maps_.find(mapId);
    if (it == maps_.end()) return;
    for (const auto& change : changes) it->second.applyTileChange(change);
}

MapDefinition parseMapDefinition(const nlohmann::json& map) {
    const auto j = withoutNulls(map);
    MapDefinition out;
    out.id = j.value("id", 0);
    out.revision = j.value("revision", 0);
    out.name = j.value("name", "");
    out.width = j.value("width", 0);
    out.height = j.value("height", 0);
    out.tileSize = j.value("tileSize", 32);
    out.bgmTrackId = j.value("bgmTrackId", "");
    out.ambientTrackId = j.value("ambientTrackId", "");
    out.regions.clear();
    if (j.contains("regions") && j["regions"].is_array()) {
        for (const auto& rj : j["regions"]) {
            if (!rj.is_object()) continue;
            MapRegion reg;
            reg.id = rj.value("id", "");
            reg.name = rj.value("name", "");
            reg.x = rj.value("x", 0);
            reg.y = rj.value("y", 0);
            reg.width = rj.value("width", 0);
            reg.height = rj.value("height", 0);
            reg.bgmTrackId = rj.value("bgmTrackId", "");
            reg.ambientTrackId = rj.value("ambientTrackId", "");
            reg.weather = rj.value("weather", "");
            if (rj.contains("tags") && rj["tags"].is_array()) {
                for (const auto& t : rj["tags"]) if (t.is_string()) reg.tags.push_back(t.get<std::string>());
            }
            out.regions.push_back(std::move(reg));
        }
    }
    out.weather = j.value("weather", "NONE");
    out.weatherIntensity = j.value("weatherIntensity", 0.5f);
    out.ambientLightHex = j.value("ambientLightHex", "#FFFFFF");
    out.moral = j.value("moral", std::string("SAFE_ZONE"));
    out.indoors = j.value("isIndoors", false);
    for (const auto& [k, v] : j.items()) {
        if (k == "id" || k == "revision" || k == "name" || k == "width" || k == "height" || k == "tileSize" ||
            k == "bgmTrackId" || k == "ambientTrackId" || k == "regions" || k == "weather" || k == "weatherIntensity" || k == "ambientLightHex" ||
            k == "moral" || k == "walls" || k == "island" || k == "grade" || k == "motes" ||
            k == "isIndoors" || k == "lights" || k == "palette" || k == "runs" || k == "cells" || k == "tiles") {
            continue;
        }
        out.extraFields[k] = v;
    }
    if (j.contains("walls") && j["walls"].is_object()) out.wallFaceRows = std::clamp(j["walls"].value("faceRows", 2), 1, 3);
    if (j.contains("island") && j["island"].is_object()) {
        const auto& isl = j["island"];
        out.island = true;
        out.islandSoilHex = isl.value("soilHex", out.islandSoilHex);
        out.islandRockHex = isl.value("rockHex", out.islandRockHex);
        out.islandDepthTiles = std::clamp(isl.value("depthTiles", 4), 1, 12);
    }
    if (j.contains("grade") && j["grade"].is_object()) {
        const auto& gr = j["grade"];
        out.grade = true;
        out.gradeKeyHex = gr.value("keyHex", out.gradeKeyHex);
        out.gradeShadowHex = gr.value("shadowHex", out.gradeShadowHex);
        out.gradeStrength = std::clamp(gr.value("strength", 0.5f), 0.0f, 1.0f);
        out.gradeLightFrom = gr.value("lightFrom", out.gradeLightFrom);
        out.gradeVignette = std::clamp(gr.value("vignette", 0.3f), 0.0f, 1.0f);
        out.gradeShadows = std::clamp(gr.value("shadows", 0.0f), 0.0f, 1.0f);
        out.gradeShadowLength = std::clamp(gr.value("shadowLength", 0.6f), 0.1f, 3.0f);
    }
    if (j.contains("motes") && j["motes"].is_object()) {
        const auto& m = j["motes"];
        out.motesStyle = m.value("style", std::string("data"));
        out.motesColorHex = m.value("colorHex", out.motesColorHex);
        out.motesDensity = std::clamp(m.value("density", 0.5f), 0.0f, 1.0f);
    }
    if (j.contains("lights") && j["lights"].is_array()) {
        for (const auto& jl : j["lights"]) {
            if (!jl.is_object()) continue;
            MapLight ml;
            ml.tileX = jl.contains("tileX") ? jl.value("tileX", 0.0f) : jl.value("x", 0.0f);
            ml.tileY = jl.contains("tileY") ? jl.value("tileY", 0.0f) : jl.value("y", 0.0f);
            const float rawRad = jl.contains("radiusTiles") ? jl.value("radiusTiles", 3.5f) : jl.value("radius", 3.5f);
            ml.radiusTiles = std::clamp(rawRad, 0.5f, 16.0f);
            ml.colorHex = jl.contains("colorHex") ? jl.value("colorHex", std::string("#FFCC77"))
                                                  : jl.value("color", std::string("#FFCC77"));
            ml.intensity = std::clamp(jl.value("intensity", 0.85f), 0.0f, 1.5f);
            ml.flicker = jl.value("flicker", true);
            out.lights.push_back(std::move(ml));
        }
    }
    // Checked before allocating: the server's maps are at most 256 tiles a side.
    if (out.width < 0 || out.height < 0 || out.width > 256 || out.height > 256) {
        throw std::runtime_error("Map " + std::to_string(out.id) + " has an invalid size");
    }
    out.cells.resize(static_cast<std::size_t>(out.width * out.height));

    if (j.contains("runs") && j["runs"].is_array() && j.contains("palette") && j["palette"].is_array()) {
        std::vector<MapCell> palette;
        for (const auto& pj : j["palette"]) palette.push_back(parseCell(pj));
        // Palette entries holding a light (a torch, a shrine's glow): each cell that uses one gets that light.
        std::vector<char> paletteLit(palette.size(), 0);
        for (std::size_t k = 0; k < palette.size(); ++k) paletteLit[k] = cellLight(j["palette"][k], 0, 0, out.tileSize) ? 1 : 0;
        const auto& runs = j["runs"];
        std::size_t next = 0;
        for (std::size_t i = 0; i + 1 < runs.size(); i += 2) {
            const long long count = runs[i].get<long long>();
            const long long index = runs[i + 1].get<long long>();
            if (count <= 0 || index < 0 || index >= static_cast<long long>(palette.size()) ||
                count > static_cast<long long>(out.cells.size() - next)) {
                throw std::runtime_error("Map " + std::to_string(out.id) + " has invalid cell runs");
            }
            for (long long n = 0; n < count; ++n) {
                if (paletteLit[static_cast<std::size_t>(index)] && out.width > 0) {
                    const int x = static_cast<int>(next % static_cast<std::size_t>(out.width));
                    const int y = static_cast<int>(next / static_cast<std::size_t>(out.width));
                    if (auto l = cellLight(j["palette"][static_cast<std::size_t>(index)], x, y, out.tileSize)) out.lights.push_back(*l);
                }
                out.cells[next++] = palette[static_cast<std::size_t>(index)];
            }
        }
        if (next != out.cells.size()) throw std::runtime_error("Map " + std::to_string(out.id) + " has missing cells");
    } else if (j.contains("cells") && j["cells"].is_array()) {
        const auto& arr = j["cells"];
        const std::size_t count = std::min(arr.size(), out.cells.size());
        for (std::size_t i = 0; i < count; ++i) {
            out.cells[i] = parseCell(arr[i]);
            if (out.width > 0) {
                const int x = static_cast<int>(i % static_cast<std::size_t>(out.width));
                const int y = static_cast<int>(i / static_cast<std::size_t>(out.width));
                if (auto l = cellLight(arr[i], x, y, out.tileSize)) out.lights.push_back(*l);
            }
        }
    } else if (j.contains("tiles") && j["tiles"].is_object()) {
        const auto& tiles = j["tiles"];

        std::vector<std::optional<TileRef>> palette;
        if (tiles.contains("palette") && tiles["palette"].is_array()) {
            palette.reserve(tiles["palette"].size());
            for (const auto& tp : tiles["palette"]) {
                palette.push_back(parseTileRef(tp));
            }
        }

        if (tiles.contains("layers") && tiles["layers"].is_object()) {
            const auto& layers = tiles["layers"];
            struct LayerSpec { const char* name; MapLayer layer; };
            const LayerSpec specs[] = {
                {"GROUND", MapLayer::GROUND},
                {"MASK_1", MapLayer::MASK_1},
                {"MASK_2", MapLayer::MASK_2},
                {"FRINGE_1", MapLayer::FRINGE_1},
                {"FRINGE_2", MapLayer::FRINGE_2}
            };
            for (const auto& spec : specs) {
                if (!layers.contains(spec.name) || !layers[spec.name].is_array()) continue;
                const auto& rows = layers[spec.name];
                const int rowCount = std::min(out.height, static_cast<int>(rows.size()));
                const int layerIdx = static_cast<int>(spec.layer);
                for (int y = 0; y < rowCount; ++y) {
                    if (!rows[static_cast<std::size_t>(y)].is_string()) continue;
                    const std::string rowStr = rows[static_cast<std::size_t>(y)].get<std::string>();
                    int x = 0;
                    std::size_t pos = 0;
                    while (pos <= rowStr.size() && x < out.width) {
                        const std::size_t comma = rowStr.find(',', pos);
                        const std::size_t end = (comma == std::string::npos) ? rowStr.size() : comma;
                        const int idx = std::atoi(rowStr.substr(pos, end - pos).c_str());
                        if (idx >= 1 && static_cast<std::size_t>(idx) <= palette.size()) {
                            out.cells[static_cast<std::size_t>(y * out.width + x)].layers[layerIdx] =
                                palette[static_cast<std::size_t>(idx - 1)];
                        }
                        ++x;
                        if (comma == std::string::npos) break;
                        pos = comma + 1;
                    }
                }
            }
        }

        std::vector<std::optional<nlohmann::json>> attrObjects;
        if (tiles.contains("attributes") && tiles["attributes"].is_array()) {
            attrObjects.reserve(tiles["attributes"].size());
            for (const auto& attr : tiles["attributes"]) {
                if (attr.is_object() && attributeTypeOf(attr) != "none") {
                    attrObjects.push_back(normalizeAttribute(attr, "_type"));
                } else {
                    attrObjects.push_back(std::nullopt);
                }
            }
        }

        if (!attrObjects.empty() && tiles.contains("attributeRows") && tiles["attributeRows"].is_array()) {
            const auto& rows = tiles["attributeRows"];
            const int rowCount = std::min(out.height, static_cast<int>(rows.size()));
            for (int y = 0; y < rowCount; ++y) {
                if (!rows[static_cast<std::size_t>(y)].is_string()) continue;
                const std::string rowStr = rows[static_cast<std::size_t>(y)].get<std::string>();
                int x = 0;
                std::size_t pos = 0;
                while (pos <= rowStr.size() && x < out.width) {
                    const std::size_t comma = rowStr.find(',', pos);
                    const std::size_t end = (comma == std::string::npos) ? rowStr.size() : comma;
                    const std::string token = rowStr.substr(pos, end - pos);
                    auto& dstCell = out.cells[static_cast<std::size_t>(y * out.width + x)];
                    std::size_t tpos = 0;
                    while (tpos <= token.size()) {
                        const std::size_t plus = token.find('+', tpos);
                        const std::size_t tend = (plus == std::string::npos) ? token.size() : plus;
                        const int aIdx = std::atoi(token.substr(tpos, tend - tpos).c_str());
                        if (aIdx >= 1 && static_cast<std::size_t>(aIdx) <= attrObjects.size()) {
                            const auto& maybeAttr = attrObjects[static_cast<std::size_t>(aIdx - 1)];
                            if (maybeAttr.has_value()) {
                                dstCell.attributes.push_back(*maybeAttr);
                                if (auto l = lightFromAttribute(*maybeAttr, x, y, out.tileSize)) {
                                    out.lights.push_back(*l);
                                }
                            }
                        }
                        if (plus == std::string::npos) break;
                        tpos = plus + 1;
                    }
                    recomputeCellFlags(dstCell);
                    ++x;
                    if (comma == std::string::npos) break;
                    pos = comma + 1;
                }
            }
        }
    }
    return out;
}

nlohmann::json serializeMapDefinition(const MapDefinition& map, const char* attrDiscriminator) {
    static constexpr const char* kLayerNames[5] = {"GROUND", "MASK_1", "MASK_2", "FRINGE_1", "FRINGE_2"};

    nlohmann::json j = map.extraFields.is_object() ? map.extraFields : nlohmann::json::object();
    j["id"] = map.id;
    j["revision"] = map.revision;
    j["name"] = map.name;
    j["width"] = map.width;
    j["height"] = map.height;
    j["tileSize"] = map.tileSize;
    j["bgmTrackId"] = map.bgmTrackId;
    j["ambientTrackId"] = map.ambientTrackId;
    if (!map.regions.empty()) {
        nlohmann::json jr = nlohmann::json::array();
        for (const auto& reg : map.regions) {
            jr.push_back({
                {"id", reg.id},
                {"name", reg.name},
                {"x", reg.x},
                {"y", reg.y},
                {"width", reg.width},
                {"height", reg.height},
                {"tags", reg.tags},
                {"bgmTrackId", reg.bgmTrackId},
                {"ambientTrackId", reg.ambientTrackId},
                {"weather", reg.weather}
            });
        }
        j["regions"] = std::move(jr);
    }
    j["weather"] = map.weather;
    j["weatherIntensity"] = map.weatherIntensity;
    j["ambientLightHex"] = map.ambientLightHex;
    j["moral"] = map.moral;
    if (map.wallFaceRows > 0) j["walls"] = {{"faceRows", map.wallFaceRows}};
    if (map.island) {
        j["island"] = {{"soilHex", map.islandSoilHex}, {"rockHex", map.islandRockHex}, {"depthTiles", map.islandDepthTiles}};
    }
    if (map.grade) {
        j["grade"] = {{"keyHex", map.gradeKeyHex}, {"shadowHex", map.gradeShadowHex}, {"strength", map.gradeStrength},
                      {"lightFrom", map.gradeLightFrom}, {"vignette", map.gradeVignette}, {"shadows", map.gradeShadows},
                      {"shadowLength", map.gradeShadowLength}};
    }
    if (!map.motesStyle.empty()) {
        j["motes"] = {{"style", map.motesStyle}, {"colorHex", map.motesColorHex}, {"density", map.motesDensity}};
    }
    if (map.indoors) j["isIndoors"] = true;

    if (!map.lights.empty()) {
        nlohmann::json jLights = nlohmann::json::array();
        for (const auto& ml : map.lights) {
            bool backedByCellAttr = false;
            if (map.width > 0 && map.height > 0) {
                const int tx = static_cast<int>(std::round(ml.tileX));
                const int ty = static_cast<int>(std::round(ml.tileY));
                if (const auto* c = map.cellAt(tx, ty)) {
                    for (const auto& a : c->attributes) {
                        if (attributeTypeOf(a) == "light_source") {
                            backedByCellAttr = true;
                            break;
                        }
                    }
                }
            }
            if (backedByCellAttr) continue;
            jLights.push_back({
                {"tileX", ml.tileX},
                {"tileY", ml.tileY},
                {"radiusTiles", ml.radiusTiles},
                {"colorHex", ml.colorHex},
                {"intensity", ml.intensity},
                {"flicker", ml.flicker}
            });
        }
        if (!jLights.empty()) {
            j["lights"] = std::move(jLights);
        }
    }

    auto cellToJson = [&](const MapCell& c) -> nlohmann::json {
        nlohmann::json jc = nlohmann::json::object();
        std::vector<nlohmann::json> attrs = c.attributes;
        if (attrs.empty() && c.blocked) {
            attrs.push_back(nlohmann::json{{"_type", "blocked"}});
        }
        if (!attrs.empty()) {
            jc["attribute"] = normalizeAttribute(attrs[0], attrDiscriminator);
            if (attrs.size() > 1) {
                nlohmann::json extras = nlohmann::json::array();
                for (std::size_t ai = 1; ai < attrs.size(); ++ai) {
                    extras.push_back(normalizeAttribute(attrs[ai], attrDiscriminator));
                }
                jc["extraAttributes"] = std::move(extras);
            }
        }
        nlohmann::json jLayers = nlohmann::json::object();
        for (int li = 0; li < 5; ++li) {
            if (!c.layers[static_cast<std::size_t>(li)].has_value()) continue;
            const auto& t = *c.layers[static_cast<std::size_t>(li)];
            nlohmann::json jt{
                {"tilesetId", t.tilesetId},
                {"srcTileX", t.srcTileX},
                {"srcTileY", t.srcTileY}
            };
            if (t.animationFrames > 1) {
                jt["animationFrames"] = t.animationFrames;
                jt["animationSpeedMs"] = t.animationSpeedMs;
                jt["animationFrameStep"] = t.animationFrameStep;
            }
            jLayers[kLayerNames[li]] = std::move(jt);
        }
        if (!jLayers.empty()) {
            jc["layers"] = std::move(jLayers);
        }
        return jc;
    };

    std::vector<MapCell> palette;
    std::vector<int> indices;
    indices.reserve(map.cells.size());
    for (const auto& c : map.cells) {
        int found = -1;
        for (int pi = 0; pi < static_cast<int>(palette.size()); ++pi) {
            if (palette[static_cast<std::size_t>(pi)] == c) {
                found = pi;
                break;
            }
        }
        if (found < 0) {
            found = static_cast<int>(palette.size());
            palette.push_back(c);
        }
        indices.push_back(found);
    }

    nlohmann::json jPalette = nlohmann::json::array();
    for (const auto& pc : palette) {
        jPalette.push_back(cellToJson(pc));
    }
    j["palette"] = std::move(jPalette);

    nlohmann::json jRuns = nlohmann::json::array();
    std::size_t i = 0;
    while (i < indices.size()) {
        const int val = indices[i];
        std::size_t runLen = 1;
        while (i + runLen < indices.size() && indices[i + runLen] == val) {
            ++runLen;
        }
        jRuns.push_back(static_cast<int>(runLen));
        jRuns.push_back(val);
        i += runLen;
    }
    j["runs"] = std::move(jRuns);
    return j;
}

MapDefinition loadMapDefinition(const std::string& mapJsonPath) {
    return parseMapDefinition(readJsonFile(mapJsonPath));
}

static void addItem(std::unordered_map<int, ItemSummary>& catalog, const nlohmann::json& j) {
    ItemSummary item;
    item.id = j.value("id", 0);
    item.name = j.value("name", "");
    item.type = j.value("type", "");
    item.iconId = j.value("iconId", 0);
    item.price = j.value("price", 0);
    item.description = j.value("description", "");
    item.levelReq = j.value("levelReq", 1);
    if (j.contains("classReqIds") && j["classReqIds"].is_array()) {
        for (const auto& cid : j["classReqIds"]) {
            if (cid.is_number_integer()) item.classReqIds.push_back(cid.get<int>());
        }
    }
    item.attackDamage = j.value("attackDamage", 0);
    item.armorDefense = j.value("armorDefense", 0);
    if (j.contains("equipSlot") && j["equipSlot"].is_string()) {
        item.equipSlot = j["equipSlot"].get<std::string>();
    }
    if (item.equipSlot.empty() && j.contains("paperdollSlot") && j["paperdollSlot"].is_string()) {
        item.equipSlot = j["paperdollSlot"].get<std::string>();
    }
    if (j.contains("weaponType") && j["weaponType"].is_string()) {
        item.weaponType = j["weaponType"].get<std::string>();
    }
    if (j.contains("grantedActionSkillIds") && j["grantedActionSkillIds"].is_array()) {
        for (const auto& sid : j["grantedActionSkillIds"]) {
            if (sid.is_number_integer() && sid.get<int>() > 0) item.grantedActionSkillIds.push_back(sid.get<int>());
        }
    }
    if (j.contains("attributeBonuses") && j["attributeBonuses"].is_object()) {
        for (const auto& [k, v] : j["attributeBonuses"].items()) {
            if (v.is_number_integer()) item.attributeBonuses[k] = v.get<int>();
        }
    }
    if (j.contains("vitalMaxBonuses") && j["vitalMaxBonuses"].is_object()) {
        for (const auto& [k, v] : j["vitalMaxBonuses"].items()) {
            if (v.is_number_integer()) item.vitalMaxBonuses[k] = v.get<int>();
        }
    }
    item.unique = j.value("unique", false);
    item.boundOnPickup = j.value("boundOnPickup", false);
    if (j.contains("fixedAffixes") && j["fixedAffixes"].is_array()) {
        for (const auto& a : j["fixedAffixes"]) {
            if (!a.is_object()) continue;
            ItemSummary::FixedAffix fa;
            fa.stat = a.value("stat", "");
            fa.statId = a.value("statId", "");
            fa.value = a.value("value", 0);
            if (!fa.stat.empty() && fa.value != 0) item.fixedAffixes.push_back(std::move(fa));
        }
    }
    if (item.id > 0) {
        catalog[item.id] = std::move(item);
    }
}

static void addShop(std::unordered_map<int, ShopSummary>& catalog, const nlohmann::json& j) {
    ShopSummary shop;
    shop.id = j.value("id", 0);
    shop.name = j.value("name", "");
    shop.buyRatePercent = j.value("buyRatePercent", 100);
    shop.sellRatePercent = j.value("sellRatePercent", 50);
    shop.currencyItemId = j.value("currencyItemId", 5);
    if (j.contains("entries") && j["entries"].is_array()) {
        for (const auto& je : j["entries"]) {
            ShopEntry se;
            se.itemId = je.value("itemId", 0);
            se.amount = je.value("amount", 1);
            se.currencyItemId = je.value("currencyItemId", shop.currencyItemId);
            se.priceOverride = je.value("priceOverride", 0);
            shop.entries.push_back(se);
        }
    }
    if (shop.id > 0) {
        catalog[shop.id] = std::move(shop);
    }
}

static void addSpell(std::unordered_map<int, SpellSummary>& catalog, const nlohmann::json& j) {
    SpellSummary spell;
    spell.id = j.value("id", 0);
    spell.name = j.value("name", "");
    spell.iconId = j.value("iconId", 0);
    spell.mpCost = j.value("mpCost", 0);
    if (spell.id > 0) {
        catalog[spell.id] = std::move(spell);
    }
}

static void addQuest(std::unordered_map<int, QuestSummary>& catalog, const nlohmann::json& j) {
    QuestSummary q;
    q.id = j.value("id", 0);
    q.name = j.value("name", "");
    q.summary = j.value("summary", "");
    if (j.contains("objectives") && j["objectives"].is_array()) {
        for (const auto& jo : j["objectives"]) {
            QuestObjectiveSummary obj;
            obj.description = jo.value("description", "");
            obj.requiredCount = jo.value("requiredCount", 1);
            q.objectives.push_back(std::move(obj));
        }
    }
    if (q.id > 0) catalog[q.id] = std::move(q);
}

static void addRecipe(std::unordered_map<int, RecipeSummary>& catalog, const nlohmann::json& j) {
    RecipeSummary r;
    r.id = j.value("id", 0);
    r.name = j.value("name", "");
    r.stationType = j.value("stationType", "ANYWHERE");
    r.levelReq = j.value("levelReq", 1);
    r.outputItemId = j.value("outputItemId", 0);
    r.outputAmount = j.value("outputAmount", 1);
    if (j.contains("ingredients") && j["ingredients"].is_array()) {
        for (const auto& ji : j["ingredients"]) {
            RecipeIngredient ing;
            ing.itemId = ji.value("itemId", 0);
            ing.amount = ji.value("amount", 1);
            r.ingredients.push_back(ing);
        }
    }
    if (r.id > 0) catalog[r.id] = std::move(r);
}

static void addResource(std::unordered_map<int, ResourceSummary>& catalog, const nlohmann::json& j) {
    ResourceSummary r;
    r.id = j.value("id", 0);
    r.name = j.value("name", "");
    r.category = j.value("category", "");
    r.maxHealth = j.value("maxHealth", 3);
    if (r.id > 0) catalog[r.id] = std::move(r);
}

static void addAnimation(std::unordered_map<int, AnimationSummary>& catalog, const nlohmann::json& j) {
    AnimationSummary a;
    a.id = j.value("id", 0);
    a.name = j.value("name", "");
    a.spriteSheetId = j.value("spriteSheetId", 0);
    a.frameCount = std::max(1, j.value("frameCount", 1));
    a.frameDurationMs = std::max(16, j.value("frameDurationMs", 80));
    a.soundId = j.value("soundId", "");
    a.renderAboveEntities = j.value("renderAboveEntities", true);
    if (a.id > 0) catalog[a.id] = std::move(a);
}

std::string skillButtonLabel(const ActionSkillSummary& skill) {
    constexpr std::size_t kMax = 8;
    if (!skill.shortName.empty()) return skill.shortName.substr(0, kMax);
    if (skill.name.size() <= kMax) return skill.name;
    std::size_t start = 0;
    while (start < skill.name.size()) {
        std::size_t end = skill.name.find(' ', start);
        if (end == std::string::npos) end = skill.name.size();
        const std::size_t len = end - start;
        if (len >= 4 && len <= kMax) return skill.name.substr(start, len);
        start = end + 1;
    }
    return skill.name.substr(0, kMax);
}

static void addActionSkill(std::unordered_map<int, ActionSkillSummary>& catalog, const nlohmann::json& j) {
    ActionSkillSummary s;
    s.id = j.value("id", 0);
    s.name = j.value("name", "");
    s.shortName = j.value("shortName", "");
    s.iconId = j.value("iconId", 0);
    s.levelReq = j.value("levelReq", 1);
    s.weaponProficiencyLevelReq = j.value("weaponProficiencyLevelReq", 0);
    s.ultimateStyle = j.value("ultimateStyle", "");
    if (j.contains("costs") && j["costs"].is_object()) {
        for (const auto& [vital, amount] : j["costs"].items()) {
            if (amount.is_number_integer() && amount.get<int>() > 0) s.costs.emplace_back(vital, amount.get<int>());
        }
    }
    if (j.contains("hitboxes") && j["hitboxes"].is_array() && !j["hitboxes"].empty() && j["hitboxes"][0].is_object()) {
        const auto& hb = j["hitboxes"][0];
        s.groundTarget = hb.value("groundTarget", false);
        s.radiusPixels = hb.value("radiusPixels", 96.0f);
        s.maxRangePixels = hb.value("maxRangePixels", 280.0f);
    }
    if (s.id > 0) catalog[s.id] = std::move(s);
}

static void addWeaponSet(std::unordered_map<int, WeaponSetSummary>& catalog, const nlohmann::json& j) {
    WeaponSetSummary ws;
    ws.id = j.value("id", 0);
    ws.name = j.value("name", "");
    if (j.contains("classIds") && j["classIds"].is_array()) {
        for (const auto& cid : j["classIds"]) {
            if (cid.is_number_integer()) ws.classIds.push_back(cid.get<int>());
        }
    }
    if (j.contains("weaponTypes") && j["weaponTypes"].is_array()) {
        for (const auto& wt : j["weaponTypes"]) {
            if (wt.is_string()) ws.weaponTypes.push_back(wt.get<std::string>());
        }
    }
    if (j.contains("entries") && j["entries"].is_array()) {
        for (const auto& je : j["entries"]) {
            WeaponSetEntry e;
            e.input = je.value("input", "");
            e.skillId = je.value("skillId", 0);
            if (!e.input.empty() && e.skillId > 0) ws.entries.push_back(std::move(e));
        }
    }
    if (ws.id > 0) catalog[ws.id] = std::move(ws);
}

static void addNpc(std::unordered_map<int, NpcSummary>& catalog, const nlohmann::json& j) {
    NpcSummary ns;
    ns.id = j.value("id", 0);
    ns.name = j.value("name", "");
    ns.title = j.value("title", "");
    ns.spriteId = j.value("spriteId", 1);
    ns.behavior = j.value("behavior", "");
    ns.level = j.value("level", 1);
    if (j.contains("aura") && j["aura"].is_object()) {
        const auto& a = j["aura"];
        ns.aura.style = a.value("style", std::string("glyph_rings"));
        ns.aura.colorHex = a.value("colorHex", ns.aura.colorHex);
        ns.aura.radiusPixels = a.value("radiusPixels", ns.aura.radiusPixels);
        ns.aura.rings = a.value("rings", ns.aura.rings);
        ns.aura.glyphsPerRing = a.value("glyphsPerRing", ns.aura.glyphsPerRing);
        ns.aura.turnMillis = a.value("turnMillis", ns.aura.turnMillis);
    }
    if (ns.id > 0) catalog[ns.id] = std::move(ns);
}

template <typename Summary>
using AddDefinition = void (*)(std::unordered_map<int, Summary>&, const nlohmann::json&);

template <typename Summary>
static void addFromFiles(std::unordered_map<int, Summary>& catalog, const std::string& gameDir, const char* folder,
                         AddDefinition<Summary> add) {
    const std::filesystem::path dir = std::filesystem::path(gameDir) / "data" / folder;
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec)) return;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
        try {
            add(catalog, withoutNulls(readJsonFile(entry.path().string())));
        } catch (...) {}  // one bad file must not lose the rest
    }
}

template <typename Summary>
static void addFromWire(std::unordered_map<int, Summary>& catalog, const nlohmann::json& all, const char* key,
                        AddDefinition<Summary> add) {
    if (!all.contains(key) || !all[key].is_array()) return;
    for (const auto& definition : all[key]) {
        try {
            add(catalog, withoutNulls(definition));
        } catch (...) {}
    }
}

ContentCatalog loadContentCatalog(const std::string& gameDir) {
    ContentCatalog out;
    addFromFiles<ItemSummary>(out.items, gameDir, "items", addItem);
    addFromFiles<ShopSummary>(out.shops, gameDir, "shops", addShop);
    addFromFiles<SpellSummary>(out.spells, gameDir, "spells", addSpell);
    addFromFiles<QuestSummary>(out.quests, gameDir, "quests", addQuest);
    addFromFiles<RecipeSummary>(out.recipes, gameDir, "recipes", addRecipe);
    addFromFiles<ResourceSummary>(out.resources, gameDir, "resources", addResource);
    addFromFiles<AnimationSummary>(out.animations, gameDir, "animations", addAnimation);
    addFromFiles<ActionSkillSummary>(out.actionSkills, gameDir, "action_skills", addActionSkill);
    addFromFiles<WeaponSetSummary>(out.weaponSets, gameDir, "weapon_sets", addWeaponSet);
    addFromFiles<NpcSummary>(out.npcs, gameDir, "npcs", addNpc);

    auto loadRawNormalized = [&](std::unordered_map<int, nlohmann::json>& dst, const char* folder) {
        const std::filesystem::path dir = std::filesystem::path(gameDir) / "data" / folder;
        std::error_code ec;
        if (!std::filesystem::exists(dir, ec)) return;
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
            if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
            try {
                nlohmann::json normalized = rewriteCommandDiscriminator(readJsonFile(entry.path().string()), "_type", "pkt");
                const int id = normalized.value("id", 0);
                if (id > 0) dst[id] = std::move(normalized);
            } catch (...) {}
        }
    };
    loadRawNormalized(out.events, "events");
    loadRawNormalized(out.commonEvents, "common_events");
    static constexpr const char* kRawFolders[12] = {
        "items", "npcs", "spells", "shops", "resources", "recipes",
        "quests", "classes", "animations", "action_skills", "weapon_sets", "tilesets"
    };
    for (const char* folder : kRawFolders) {
        loadRawNormalized(out.rawByFolder[folder], folder);
    }
    return out;
}

ContentCatalog parseContentCatalog(const nlohmann::json& catalog) {
    ContentCatalog out;
    if (!catalog.is_object()) return out;
    addFromWire<ItemSummary>(out.items, catalog, "items", addItem);
    addFromWire<ShopSummary>(out.shops, catalog, "shops", addShop);
    addFromWire<SpellSummary>(out.spells, catalog, "spells", addSpell);
    addFromWire<QuestSummary>(out.quests, catalog, "quests", addQuest);
    addFromWire<RecipeSummary>(out.recipes, catalog, "recipes", addRecipe);
    addFromWire<ResourceSummary>(out.resources, catalog, "resources", addResource);
    addFromWire<AnimationSummary>(out.animations, catalog, "animations", addAnimation);
    addFromWire<ActionSkillSummary>(out.actionSkills, catalog, "actionSkills", addActionSkill);
    addFromWire<WeaponSetSummary>(out.weaponSets, catalog, "weaponSets", addWeaponSet);
    addFromWire<NpcSummary>(out.npcs, catalog, "npcs", addNpc);

    auto loadWireNormalized = [&](std::unordered_map<int, nlohmann::json>& dst, const char* key) {
        if (!catalog.contains(key) || !catalog[key].is_array()) return;
        for (const auto& item : catalog[key]) {
            try {
                nlohmann::json normalized = rewriteCommandDiscriminator(item, "_type", "pkt");
                const int id = normalized.value("id", 0);
                if (id > 0) dst[id] = std::move(normalized);
            } catch (...) {}
        }
    };
    loadWireNormalized(out.events, "events");
    loadWireNormalized(out.commonEvents, "commonEvents");
    struct WireToFolder { const char* wireKey; const char* folderKey; };
    static constexpr WireToFolder kWireMap[12] = {
        {"items", "items"},
        {"npcs", "npcs"},
        {"spells", "spells"},
        {"shops", "shops"},
        {"resources", "resources"},
        {"recipes", "recipes"},
        {"quests", "quests"},
        {"classes", "classes"},
        {"animations", "animations"},
        {"actionSkills", "action_skills"},
        {"weaponSets", "weapon_sets"},
        {"tilesets", "tilesets"}
    };
    for (const auto& m : kWireMap) {
        loadWireNormalized(out.rawByFolder[m.folderKey], m.wireKey);
    }
    return out;
}

int findFirstMapId(const std::string& gameDir) {
    const std::filesystem::path mapsDir = std::filesystem::path(gameDir) / "data" / "maps";
    std::error_code ec;
    if (!std::filesystem::exists(mapsDir, ec)) return 1;
    int bestId = 0;
    for (const auto& entry : std::filesystem::directory_iterator(mapsDir, ec)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
        const std::string stem = entry.path().stem().string();
        if (stem.rfind("map_", 0) == 0 && stem.size() > 4) {
            const int id = std::atoi(stem.c_str() + 4);
            if (id > 0 && (bestId == 0 || id < bestId)) bestId = id;
        }
    }
    return bestId > 0 ? bestId : 1;
}

std::pair<int, std::string> resolveCurrencyItem(const std::unordered_map<int, ItemSummary>& items) {
    int bestId = 0;
    std::string bestName = "Currency";
    for (const auto& [id, item] : items) {
        if (item.type == "CURRENCY" && (bestId == 0 || id < bestId)) {
            bestId = id;
            bestName = item.name.empty() ? "Currency" : item.name;
        }
    }
    return {bestId, bestName};
}

bool isReturnExitWarp(const MapCell& cell, int /*currentMapId*/, const std::unordered_set<int>* safeMapIds) {
    auto lowerHex = [](std::string s) {
        for (char& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return s;
    };
    bool hasAmber = false;
    bool hasCyan = false;
    int targetMapId = 0;
    for (const auto& a : cell.attributes) {
        if (!a.is_object()) continue;
        const std::string t = a.value("_type", "");
        if (t == "light_source") {
            const std::string hex = lowerHex(a.value("colorHex", ""));
            if (hex == "#f59e0b") hasAmber = true;
            else if (hex == "#38bdf8") hasCyan = true;
        } else if (t == "warp") {
            targetMapId = a.value("targetMapId", 0);
        }
    }
    if (hasAmber) return false;
    if (hasCyan) return true;
    if (safeMapIds && targetMapId > 0 && safeMapIds->contains(targetMapId)) return true;
    return targetMapId == 1;
}

} // namespace morgana::world
