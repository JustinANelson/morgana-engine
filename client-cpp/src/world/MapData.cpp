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

static nlohmann::json readJsonFile(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) throw std::runtime_error("Failed to open JSON file: " + path);
    nlohmann::json j;
    in >> j;
    return j;
}

GameMetadata loadGameMetadata(const std::string& gameJsonPath) {
    const auto j = readJsonFile(gameJsonPath);
    GameMetadata out;
    out.id = j.value("id", "");
    out.name = j.value("name", "");
    if (j.contains("sprites") && j["sprites"].is_object()) {
        const auto& s = j["sprites"];
        out.sprites.cellWidth = s.value("cellWidth", 64);
        out.sprites.cellHeight = s.value("cellHeight", 64);
        out.sprites.paperdollingV2 = s.value("paperdollingV2", false);
        if (s.contains("stateFrames") && s["stateFrames"].is_object()) {
            const auto& sf = s["stateFrames"];
            out.sprites.idleFrames = sf.value("idle", 2);
            out.sprites.walkFrames = sf.value("walk", 4);
            out.sprites.attackFrames = sf.value("attack", 6);
            out.sprites.castFrames = sf.value("cast", 4);
            out.sprites.harvestFrames = sf.value("harvest", 4);
            out.sprites.jumpFrames = sf.value("jump", 3);
            out.sprites.hurtFrames = sf.value("hurt", 2);
            out.sprites.pickupFrames = sf.value("pickup", 4);
        }
    }
    if (j.contains("combat") && j["combat"].is_object()) {
        out.actionCombat = (j["combat"].value("module", "") == "action");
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

MapDefinition loadMapDefinition(const std::string& mapJsonPath) {
    const auto j = readJsonFile(mapJsonPath);
    MapDefinition out;
    out.id = j.value("id", 0);
    out.name = j.value("name", "");
    out.width = j.value("width", 0);
    out.height = j.value("height", 0);
    out.tileSize = j.value("tileSize", 32);
    out.bgmTrackId = j.value("bgmTrackId", "");
    out.weather = j.value("weather", "NONE");
    out.weatherIntensity = j.value("weatherIntensity", 0.5f);
    out.ambientLightHex = j.value("ambientLightHex", "#FFFFFF");
    out.cells.resize(static_cast<std::size_t>(out.width * out.height));

    if (j.contains("cells") && j["cells"].is_array()) {
        const auto& arr = j["cells"];
        const std::size_t count = std::min(arr.size(), out.cells.size());
        for (std::size_t i = 0; i < count; ++i) {
            const auto& cj = arr[i];
            auto& cell = out.cells[i];
            if (cj.contains("layers") && cj["layers"].is_object()) {
                const auto& ls = cj["layers"];
                auto setIf = [&](const char* key, MapLayer layer) {
                    if (ls.contains(key)) cell.layers[static_cast<int>(layer)] = parseTileRef(ls[key]);
                };
                setIf("GROUND", MapLayer::GROUND);
                setIf("MASK_1", MapLayer::MASK_1);
                setIf("MASK_2", MapLayer::MASK_2);
                setIf("FRINGE_1", MapLayer::FRINGE_1);
                setIf("FRINGE_2", MapLayer::FRINGE_2);
            }
            if (cj.contains("attribute") && cj["attribute"].is_object()) {
                const std::string type = cj["attribute"].value("_type", cj["attribute"].value("type", "none"));
                cell.blocked = (type == "blocked" || type == "resource_node");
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

        std::vector<bool> attrBlocked;
        if (tiles.contains("attributes") && tiles["attributes"].is_array()) {
            attrBlocked.reserve(tiles["attributes"].size());
            for (const auto& attr : tiles["attributes"]) {
                bool blk = false;
                if (attr.is_object()) {
                    const std::string type = attr.value("_type", attr.value("type", "none"));
                    blk = (type == "blocked" || type == "resource_node");
                }
                attrBlocked.push_back(blk);
            }
        }

        if (!attrBlocked.empty() && tiles.contains("attributeRows") && tiles["attributeRows"].is_array()) {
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
                    bool cellBlocked = false;
                    std::size_t tpos = 0;
                    while (tpos <= token.size()) {
                        const std::size_t plus = token.find('+', tpos);
                        const std::size_t tend = (plus == std::string::npos) ? token.size() : plus;
                        const int aIdx = std::atoi(token.substr(tpos, tend - tpos).c_str());
                        if (aIdx >= 1 && static_cast<std::size_t>(aIdx) <= attrBlocked.size() &&
                            attrBlocked[static_cast<std::size_t>(aIdx - 1)]) {
                            cellBlocked = true;
                            break;
                        }
                        if (plus == std::string::npos) break;
                        tpos = plus + 1;
                    }
                    if (cellBlocked) {
                        out.cells[static_cast<std::size_t>(y * out.width + x)].blocked = true;
                    }
                    ++x;
                    if (comma == std::string::npos) break;
                    pos = comma + 1;
                }
            }
        }
    }
    return out;
}

std::unordered_map<int, ItemSummary> loadItemCatalog(const std::string& gameDir) {
    std::unordered_map<int, ItemSummary> catalog;
    const std::filesystem::path itemsDir = std::filesystem::path(gameDir) / "data" / "items";
    std::error_code ec;
    if (!std::filesystem::exists(itemsDir, ec)) return catalog;
    for (const auto& entry : std::filesystem::directory_iterator(itemsDir, ec)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
        try {
            const auto j = readJsonFile(entry.path().string());
            ItemSummary item;
            item.id = j.value("id", 0);
            item.name = j.value("name", "");
            item.type = j.value("type", "");
            item.iconId = j.value("iconId", 0);
            item.price = j.value("price", 0);
            item.description = j.value("description", "");
            if (item.id > 0) {
                catalog[item.id] = std::move(item);
            }
        } catch (...) {}
    }
    return catalog;
}

std::unordered_map<int, ShopSummary> loadShopCatalog(const std::string& gameDir) {
    std::unordered_map<int, ShopSummary> catalog;
    const std::filesystem::path shopsDir = std::filesystem::path(gameDir) / "data" / "shops";
    std::error_code ec;
    if (!std::filesystem::exists(shopsDir, ec)) return catalog;
    for (const auto& entry : std::filesystem::directory_iterator(shopsDir, ec)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
        try {
            const auto j = readJsonFile(entry.path().string());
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
        } catch (...) {}
    }
    return catalog;
}

std::unordered_map<int, SpellSummary> loadSpellCatalog(const std::string& gameDir) {
    std::unordered_map<int, SpellSummary> catalog;
    const std::filesystem::path spellsDir = std::filesystem::path(gameDir) / "data" / "spells";
    std::error_code ec;
    if (!std::filesystem::exists(spellsDir, ec)) return catalog;
    for (const auto& entry : std::filesystem::directory_iterator(spellsDir, ec)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
        try {
            const auto j = readJsonFile(entry.path().string());
            SpellSummary spell;
            spell.id = j.value("id", 0);
            spell.name = j.value("name", "");
            spell.iconId = j.value("iconId", 0);
            spell.mpCost = j.value("mpCost", 0);
            if (spell.id > 0) {
                catalog[spell.id] = std::move(spell);
            }
        } catch (...) {}
    }
    return catalog;
}

std::unordered_map<int, QuestSummary> loadQuestCatalog(const std::string& gameDir) {
    std::unordered_map<int, QuestSummary> catalog;
    const std::filesystem::path questsDir = std::filesystem::path(gameDir) / "data" / "quests";
    std::error_code ec;
    if (!std::filesystem::exists(questsDir, ec)) return catalog;
    for (const auto& entry : std::filesystem::directory_iterator(questsDir, ec)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
        try {
            const auto j = readJsonFile(entry.path().string());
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
        } catch (...) {}
    }
    return catalog;
}

std::unordered_map<int, RecipeSummary> loadRecipeCatalog(const std::string& gameDir) {
    std::unordered_map<int, RecipeSummary> catalog;
    const std::filesystem::path recipesDir = std::filesystem::path(gameDir) / "data" / "recipes";
    std::error_code ec;
    if (!std::filesystem::exists(recipesDir, ec)) return catalog;
    for (const auto& entry : std::filesystem::directory_iterator(recipesDir, ec)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
        try {
            const auto j = readJsonFile(entry.path().string());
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
        } catch (...) {}
    }
    return catalog;
}

std::unordered_map<int, ResourceSummary> loadResourceCatalog(const std::string& gameDir) {
    std::unordered_map<int, ResourceSummary> catalog;
    const std::filesystem::path resDir = std::filesystem::path(gameDir) / "data" / "resources";
    std::error_code ec;
    if (!std::filesystem::exists(resDir, ec)) return catalog;
    for (const auto& entry : std::filesystem::directory_iterator(resDir, ec)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
        try {
            const auto j = readJsonFile(entry.path().string());
            ResourceSummary r;
            r.id = j.value("id", 0);
            r.name = j.value("name", "");
            r.category = j.value("category", "");
            r.maxHealth = j.value("maxHealth", 3);
            if (r.id > 0) catalog[r.id] = std::move(r);
        } catch (...) {}
    }
    return catalog;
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

std::unordered_map<int, AnimationSummary> loadAnimationCatalog(const std::string& gameDir) {
    std::unordered_map<int, AnimationSummary> catalog;
    const std::filesystem::path animDir = std::filesystem::path(gameDir) / "data" / "animations";
    std::error_code ec;
    if (!std::filesystem::exists(animDir, ec)) return catalog;
    for (const auto& entry : std::filesystem::directory_iterator(animDir, ec)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
        try {
            const auto j = readJsonFile(entry.path().string());
            AnimationSummary a;
            a.id = j.value("id", 0);
            a.name = j.value("name", "");
            a.spriteSheetId = j.value("spriteSheetId", 0);
            a.frameCount = std::max(1, j.value("frameCount", 1));
            a.frameDurationMs = std::max(16, j.value("frameDurationMs", 80));
            a.soundId = j.value("soundId", "");
            a.renderAboveEntities = j.value("renderAboveEntities", true);
            if (a.id > 0) catalog[a.id] = std::move(a);
        } catch (...) {}
    }
    return catalog;
}

std::unordered_map<int, ActionSkillSummary> loadActionSkillCatalog(const std::string& gameDir) {
    std::unordered_map<int, ActionSkillSummary> catalog;
    const std::filesystem::path dir = std::filesystem::path(gameDir) / "data" / "action_skills";
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec)) return catalog;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
        try {
            const auto j = readJsonFile(entry.path().string());
            ActionSkillSummary s;
            s.id = j.value("id", 0);
            s.name = j.value("name", "");
            s.iconId = j.value("iconId", 0);
            s.levelReq = j.value("levelReq", 1);
            if (j.contains("hitboxes") && j["hitboxes"].is_array() && !j["hitboxes"].empty() && j["hitboxes"][0].is_object()) {
                const auto& hb = j["hitboxes"][0];
                s.groundTarget = hb.value("groundTarget", false);
                s.radiusPixels = hb.value("radiusPixels", 96.0f);
                s.maxRangePixels = hb.value("maxRangePixels", 280.0f);
            }
            if (s.id > 0) catalog[s.id] = std::move(s);
        } catch (...) {}
    }
    return catalog;
}

std::unordered_map<int, WeaponSetSummary> loadWeaponSetCatalog(const std::string& gameDir) {
    std::unordered_map<int, WeaponSetSummary> catalog;
    const std::filesystem::path dir = std::filesystem::path(gameDir) / "data" / "weapon_sets";
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec)) return catalog;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
        try {
            const auto j = readJsonFile(entry.path().string());
            WeaponSetSummary ws;
            ws.id = j.value("id", 0);
            ws.name = j.value("name", "");
            if (j.contains("classIds") && j["classIds"].is_array()) {
                for (const auto& cid : j["classIds"]) {
                    if (cid.is_number_integer()) ws.classIds.push_back(cid.get<int>());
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
        } catch (...) {}
    }
    return catalog;
}

std::unordered_map<int, NpcSummary> loadNpcCatalog(const std::string& gameDir) {
    std::unordered_map<int, NpcSummary> catalog;
    const std::filesystem::path dir = std::filesystem::path(gameDir) / "data" / "npcs";
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec)) return catalog;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
        try {
            const auto j = readJsonFile(entry.path().string());
            NpcSummary ns;
            ns.id = j.value("id", 0);
            ns.name = j.value("name", "");
            ns.title = j.value("title", "");
            ns.spriteId = j.value("spriteId", 1);
            ns.behavior = j.value("behavior", "");
            ns.level = j.value("level", 1);
            if (ns.id > 0) catalog[ns.id] = std::move(ns);
        } catch (...) {}
    }
    return catalog;
}

} // namespace morgana::world
