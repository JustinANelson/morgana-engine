#include "world/MapData.hpp"
#include "world/MapDataHelpers.hpp"

namespace morgana::world {

using namespace detail;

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

SpriteProfile parseSpriteProfile(const nlohmann::json& sprites) {
    SpriteProfile profile;
    if (sprites.is_object()) {
        const auto s = withoutNulls(sprites);
        // A missing size means the engine's default cell (SpriteProfile.CLASSIC_CELL_SIZE, 32 px): the server leaves out
        // fields that hold their default, so a 32 px game's character list arrives without cellWidth.
        profile.cellWidth = s.value("cellWidth", 32);
        profile.cellHeight = s.value("cellHeight", 32);
        profile.paperdollingV2 = s.value("paperdollingV2", false);
        const int dirs = s.value("directions", 4);
        profile.directions = (dirs == 8) ? 8 : 4;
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
    if (j.contains("simulation") && j["simulation"].is_object()) {
        const int hz = j["simulation"].value("tickRateHz", 20);
        if (hz == 20 || hz == 30 || hz == 60) out.tickRateHz = hz;
    }
    if (j.contains("physics")) out.physics = parsePhysicsMetadata(j["physics"]);
    if (j.contains("lighting")) out.lighting = parseLightingProfile(j["lighting"]);
    if (j.contains("hud")) out.hud = ui::parseHud(j["hud"]);
    if (j.contains("ui") && j["ui"].is_object()) {
        const std::string cam = j["ui"].value("camera", "flat");
        out.defaultCameraTilt = cam == "tilted" ? 1 : (cam == "steep" ? 2 : 0);
        const float yawDeg = std::clamp(j["ui"].value("cameraYawDeg", 0.0f), -180.0f, 180.0f);
        out.defaultCameraYawRad = yawDeg * 0.017453292519943295f;
        out.cameraYawSnapRad = std::clamp(j["ui"].value("cameraYawSnapDeg", 0.0f), 0.0f, 180.0f) * 0.017453292519943295f;
        out.cameraPerspective = static_cast<float>(std::clamp(j["ui"].value("cameraPerspective", 100), 0, 100)) / 100.0f;
        out.backdropHex = j["ui"].value("backdropHex", std::string());
        out.cameraLock = j["ui"].value("cameraLock", false);
        out.mapTransition = j["ui"].value("mapTransition", std::string("none"));
        out.nameRangeTiles = std::clamp(j["ui"].value("nameRangeTiles", 0), 0, 64);
        out.uiSkin = j["ui"].value("skin", std::string("classic"));
        out.ui = parseUiRules(j["ui"]);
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
            a.description = ja.value("description", "");
            if (!a.id.empty()) out.attributes.push_back(std::move(a));
        }
    }
    parseGearDisplay(j, out);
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
    if (j.contains("exploration") && j["exploration"].is_object()) {
        const auto& ex = j["exploration"];
        out.losFogEnabled = ex.value("lineOfSightFog", false);
        out.losVisionRadius = std::clamp(ex.value("visionRadiusTiles", 8), 2, 32);
        out.losHideEntities = ex.value("hideEntitiesOutsideLos", false);
        out.losShroudMemory = ex.value("shroudMemory", true);
        out.losSafeZonesFullVision = ex.value("safeZonesFullVision", true);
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
    t.tilesetId = j.value("tilesetId", 1);
    if (t.tilesetId <= 0) return std::nullopt;
    t.srcTileX = j.value("srcTileX", 0);
    t.srcTileY = j.value("srcTileY", 0);
    t.animationFrames = std::max(1, j.value("animationFrames", 1));
    t.animationSpeedMs = std::max(1, j.value("animationSpeedMs", 250));
    t.animationFrameStep = std::max(1, j.value("animationFrameStep", 1));
    return t;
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
    cell.isOneWayPlatform = false;
    cell.isLadder = false;
    cell.shallowWaterColorHex = "#3A8EC2";
    cell.shallowWaterFoamColorHex = "#BCE8FF";
    cell.shallowWaterRipple = 1.0f;
    cell.shallowWaterSoundId.clear();
    for (const auto& a : cell.attributes) {
        const std::string t = attributeTypeOf(a);
        if (t == "blocked" || t == "resource_node") cell.blocked = true;
        if (t == "warp") cell.isWarp = true;
        if (t == "one_way_platform") cell.isOneWayPlatform = true;
        if (t == "ladder") cell.isLadder = true;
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
    cell.elevation = std::clamp(cj.value("elevation", 0), 0, 8);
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
            k == "moral" || k == "walls" || k == "island" || k == "grade" || k == "motes" || k == "parallax" || k == "projection" ||
            k == "isIndoors" || k == "lights" || k == "palette" || k == "runs" || k == "cells" || k == "tiles") {
            continue;
        }
        out.extraFields[k] = v;
    }
    if (j.contains("walls") && j["walls"].is_object()) out.wallFaceRows = std::clamp(j["walls"].value("faceRows", 2), 1, 3);
    parseParallaxLayers(j, out.parallax);
    out.projection = j.value("projection", std::string("orthogonal"));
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

MapDefinition loadMapDefinition(const std::string& mapJsonPath) {
    return parseMapDefinition(readJsonFile(mapJsonPath));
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
