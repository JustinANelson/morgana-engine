#include "morgana/domain/validation/ValidationInternal.hpp"

#include <cctype>
#include <cstdio>

namespace morgana::domain::validation {

const char* contentCollectionDirectory(ContentCollection c) noexcept {
    switch (c) {
        case ContentCollection::MAPS: return "maps";
        case ContentCollection::CLASSES: return "classes";
        case ContentCollection::ITEMS: return "items";
        case ContentCollection::NPCS: return "npcs";
        case ContentCollection::SPELLS: return "spells";
        case ContentCollection::SHOPS: return "shops";
        case ContentCollection::RESOURCES: return "resources";
        case ContentCollection::RECIPES: return "recipes";
        case ContentCollection::QUESTS: return "quests";
        case ContentCollection::EVENTS: return "events";
        case ContentCollection::COMMON_EVENTS: return "common_events";
        case ContentCollection::ANIMATIONS: return "animations";
        case ContentCollection::ACTION_SKILLS: return "action_skills";
        case ContentCollection::WEAPON_SETS: return "weapon_sets";
        case ContentCollection::TILESETS: return "tilesets";
    }
    return "maps";
}

const char* contentCollectionPrefix(ContentCollection c) noexcept {
    switch (c) {
        case ContentCollection::MAPS: return "map";
        case ContentCollection::CLASSES: return "class";
        case ContentCollection::ITEMS: return "item";
        case ContentCollection::NPCS: return "npc";
        case ContentCollection::SPELLS: return "spell";
        case ContentCollection::SHOPS: return "shop";
        case ContentCollection::RESOURCES: return "resource";
        case ContentCollection::RECIPES: return "recipe";
        case ContentCollection::QUESTS: return "quest";
        case ContentCollection::EVENTS: return "event";
        case ContentCollection::COMMON_EVENTS: return "common_event";
        case ContentCollection::ANIMATIONS: return "anim";
        case ContentCollection::ACTION_SKILLS: return "action_skill";
        case ContentCollection::WEAPON_SETS: return "weapon_set";
        case ContentCollection::TILESETS: return "tileset";
    }
    return "map";
}

std::string contentCollectionFileStem(ContentCollection c, int id) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%s_%03d", contentCollectionPrefix(c), id);
    return std::string(buf);
}

std::string ContentIssue::toString() const {
    const std::string where = detail::isBlank(file)
        ? std::string(contentCollectionDirectory(collection)) + "/" + contentCollectionFileStem(collection, id) + ".json"
        : file;
    const char* sev = (severity == IssueSeverity::ERROR) ? "ERROR" : "WARNING";
    return std::string(sev) + " " + where + pointer + " [" + code + "] " + message;
}

std::vector<ContentIssue> ContentReport::errors() const {
    std::vector<ContentIssue> out;
    for (const auto& i : issues) if (i.severity == IssueSeverity::ERROR) out.push_back(i);
    return out;
}

std::vector<ContentIssue> ContentReport::warnings() const {
    std::vector<ContentIssue> out;
    for (const auto& i : issues) if (i.severity == IssueSeverity::WARNING) out.push_back(i);
    return out;
}

bool ContentReport::isValid() const noexcept {
    for (const auto& i : issues) if (i.severity == IssueSeverity::ERROR) return false;
    return true;
}

ContentReport ContentReport::forDocument(ContentCollection collection, int id) const {
    ContentReport out;
    for (const auto& i : issues) {
        if (i.collection == collection && i.id == id) out.issues.push_back(i);
    }
    return out;
}

namespace detail {

namespace {
bool isLower(char c) noexcept { return c >= 'a' && c <= 'z'; }
bool isUpper(char c) noexcept { return c >= 'A' && c <= 'Z'; }
bool isDigit(char c) noexcept { return c >= '0' && c <= '9'; }
bool isHex(char c) noexcept {
    return isDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}
} // namespace

bool isBlank(std::string_view sv) noexcept {
    for (char c : sv) {
        if (!std::isspace(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

bool matchesHexColor6(std::string_view sv) noexcept {
    if (sv.size() != 7 || sv[0] != '#') return false;
    for (size_t i = 1; i < 7; ++i) if (!isHex(sv[i])) return false;
    return true;
}

bool matchesHexColor6Or8(std::string_view sv) noexcept {
    if ((sv.size() != 7 && sv.size() != 9) || sv[0] != '#') return false;
    for (size_t i = 1; i < sv.size(); ++i) if (!isHex(sv[i])) return false;
    return true;
}

bool matchesTrackId(std::string_view sv) noexcept {
    if (sv.empty() || sv.size() > 48) return false;
    for (char c : sv) if (!isLower(c) && !isDigit(c) && c != '_') return false;
    return true;
}

bool matchesTileName(std::string_view sv) noexcept {
    if (sv.empty() || sv.size() > 32) return false;
    for (char c : sv) if (!isLower(c) && !isDigit(c) && c != '_') return false;
    return true;
}

bool matchesSlotId(std::string_view sv) noexcept {
    if (sv.empty() || sv.size() > 24 || !isUpper(sv[0])) return false;
    for (size_t i = 1; i < sv.size(); ++i) {
        if (!isUpper(sv[i]) && !isDigit(sv[i]) && sv[i] != '_') return false;
    }
    return true;
}

const map::WorldLayout& Collector::worldLayout() {
    if (!worldLayout_.has_value()) {
        std::vector<map::MapDefinition> allMaps;
        allMaps.reserve(cat.maps.size());
        for (const auto& [id, m] : cat.maps) {
            (void)id;
            allMaps.push_back(m);
        }
        worldLayout_.emplace(allMaps);
    }
    return *worldLayout_;
}

void Collector::error(ContentCollection col, int id, const std::string& pointer, const std::string& code, const std::string& msg) {
    issues.push_back(ContentIssue{IssueSeverity::ERROR, col, id, pointer, code, msg, ""});
}

void Collector::warn(ContentCollection col, int id, const std::string& pointer, const std::string& code, const std::string& msg) {
    issues.push_back(ContentIssue{IssueSeverity::WARNING, col, id, pointer, code, msg, ""});
}

void Collector::ref(ContentCollection col, int id, const std::string& pointer,
                    ContentCollection target, int targetId, bool exists, bool optional) {
    if (optional && targetId == 0) return;
    if (!exists) {
        error(col, id, pointer, "missing_reference",
              std::string("References ") + contentCollectionDirectory(target) + " id " + std::to_string(targetId) + " which does not exist");
    }
}

void Collector::mapLink(ContentCollection col, int id, const std::string& pointer,
                        int targetMapId, const std::string& what) {
    if (!cat.maps.contains(targetMapId)) {
        warn(col, id, pointer, "missing_map_link",
             what + " targets maps id " + std::to_string(targetMapId) + " which does not exist yet (the link is ignored until it does)");
    }
}

void Collector::itemRef(ContentCollection col, int id, const std::string& pointer,
                        int itemId, bool optional) {
    ref(col, id, pointer, ContentCollection::ITEMS, itemId, cat.items.contains(itemId), optional);
}

void Collector::common(ContentCollection col, int id, const std::string& name, int schemaVersion) {
    if (id <= 0) error(col, id, "/id", "invalid_id", "id must be a positive integer (got " + std::to_string(id) + ")");
    if (isBlank(name)) error(col, id, "/name", "blank_name", "name must not be blank");
    if (schemaVersion > kContentSchemaCurrentVersion) {
        error(col, id, "/schemaVersion", "newer_schema",
              "Document schemaVersion " + std::to_string(schemaVersion) + " is newer than supported " + std::to_string(kContentSchemaCurrentVersion));
    }
}

bool Collector::hasAttribute(std::string_view attrId) const noexcept {
    for (const auto& a : game.attributes) if (a.id == attrId) return true;
    return false;
}

bool Collector::hasVital(std::string_view vitalId) const noexcept {
    for (const auto& v : game.vitals) if (v.id == vitalId) return true;
    return false;
}

const game::VitalDefinition* Collector::lifeVital() const noexcept {
    for (const auto& v : game.vitals) if (v.role == game::VitalRole::Life) return &v;
    return nullptr;
}

} // namespace detail

ContentReport ContentValidator::validate(const ContentCatalog& catalog, const game::GameDefinition& game) {
    detail::Collector c(catalog, game);
    for (const auto& [id, m] : catalog.maps) { (void)id; detail::validateMap(c, m); }
    for (const auto& [id, cls] : catalog.classes) { (void)id; detail::validateClass(c, cls); }
    for (const auto& [id, it] : catalog.items) { (void)id; detail::validateItem(c, it); }
    for (const auto& [id, npc] : catalog.npcs) { (void)id; detail::validateNpc(c, npc); }
    for (const auto& [id, sp] : catalog.spells) { (void)id; detail::validateSpell(c, sp); }
    for (const auto& [id, sh] : catalog.shops) { (void)id; detail::validateShop(c, sh); }
    for (const auto& [id, res] : catalog.resources) { (void)id; detail::validateResource(c, res); }
    for (const auto& [id, rec] : catalog.recipes) { (void)id; detail::validateRecipe(c, rec); }
    for (const auto& [id, q] : catalog.quests) { (void)id; detail::validateQuest(c, q); }
    for (const auto& [id, ev] : catalog.events) { (void)id; detail::validateEvent(c, ev); }
    for (const auto& [id, ce] : catalog.commonEvents) { (void)id; detail::validateCommonEvent(c, ce); }
    for (const auto& [id, a] : catalog.animations) { (void)id; detail::validateAnimation(c, a); }
    for (const auto& [id, s] : catalog.actionSkills) { (void)id; detail::validateActionSkill(c, s); }
    for (const auto& [id, w] : catalog.weaponSets) { (void)id; detail::validateWeaponSet(c, w); }
    for (const auto& [id, t] : catalog.tilesets) { (void)id; detail::validateTileset(c, t); }

    if (game.gearUpgrade.has_value() && game.gearUpgrade->enhancement.has_value()) {
        for (const auto& t : game.gearUpgrade->enhancement->tiers) {
            if (!catalog.items.contains(t.materialItemId)) {
                c.error(ContentCollection::ITEMS, t.materialItemId,
                        "/gearUpgrade/enhancement/tiers/" + std::to_string(t.plus - 1) + "/materialItemId",
                        "missing_reference",
                        "Enhancement to +" + std::to_string(t.plus) + " uses item " + std::to_string(t.materialItemId) + " which does not exist");
            }
        }
    }
    if (game.promotion.has_value()) {
        const auto& tiers = game.promotion->tiers;
        for (size_t i = 0; i < tiers.size(); ++i) {
            const auto& t = tiers[i];
            const std::string at = "/promotion/tiers/" + std::to_string(i);
            for (const auto& [classId, name] : t.classNames) {
                if (!catalog.classes.contains(classId)) {
                    c.error(ContentCollection::CLASSES, classId, at + "/classNames", "missing_reference",
                            "Promotion tier " + t.name + " names class " + std::to_string(classId) + " which does not exist");
                }
                if (detail::isBlank(name)) {
                    c.error(ContentCollection::CLASSES, classId, at + "/classNames", "invalid_value",
                            "Promotion tier " + t.name + " gives class " + std::to_string(classId) + " a blank title");
                }
            }
            for (const auto& [classId, spellIds] : t.classGrantSpellIds) {
                if (!catalog.classes.contains(classId)) {
                    c.error(ContentCollection::CLASSES, classId, at + "/classGrantSpellIds", "missing_reference",
                            "Promotion tier " + t.name + " grants spells to class " + std::to_string(classId) + " which does not exist");
                }
                for (int sid : spellIds) {
                    if (!catalog.spells.contains(sid)) {
                        c.error(ContentCollection::SPELLS, sid, at + "/classGrantSpellIds", "missing_reference",
                                "Promotion tier " + t.name + " grants spell " + std::to_string(sid) + " which does not exist");
                    }
                }
            }
            for (int sid : t.grantSpellIds) {
                if (!catalog.spells.contains(sid)) {
                    c.error(ContentCollection::SPELLS, sid, at + "/grantSpellIds", "missing_reference",
                            "Promotion tier " + t.name + " grants spell " + std::to_string(sid) + " which does not exist");
                }
            }
        }
    }
    if (game.farming.has_value()) {
        const auto& f = *game.farming;
        auto checkItem = [&](int id, const std::string& ptr, const std::string& what) {
            if (id > 0 && !catalog.items.contains(id)) {
                c.error(ContentCollection::ITEMS, id, ptr, "missing_reference", what + " uses item " + std::to_string(id) + " which does not exist");
            }
        };
        for (size_t i = 0; i < f.tillToolItemIds.size(); ++i) checkItem(f.tillToolItemIds[i], "/farming/tillToolItemIds/" + std::to_string(i), "Farming's till tools");
        for (size_t i = 0; i < f.waterToolItemIds.size(); ++i) checkItem(f.waterToolItemIds[i], "/farming/waterToolItemIds/" + std::to_string(i), "Farming's watering tools");
        for (size_t i = 0; i < f.crops.size(); ++i) {
            const auto& crop = f.crops[i];
            const std::string cp = "/farming/crops/" + std::to_string(i);
            checkItem(crop.seedItemId, cp + "/seedItemId", "Crop " + crop.id);
            checkItem(crop.produceItemId, cp + "/produceItemId", "Crop " + crop.id);
            if (crop.silverProduceItemId > 0) checkItem(crop.silverProduceItemId, cp + "/silverProduceItemId", "Crop " + crop.id + " silver");
            if (crop.goldProduceItemId > 0) checkItem(crop.goldProduceItemId, cp + "/goldProduceItemId", "Crop " + crop.id + " gold");
            auto sit = catalog.items.find(crop.seedItemId);
            if (sit != catalog.items.end() && sit->second.equipmentSlotOrNull().has_value()) {
                c.error(ContentCollection::ITEMS, sit->second.id, cp + "/seedItemId", "invalid_value",
                        "Crop " + crop.id + "'s seed " + sit->second.name + " is equipment, so using it equips it instead of planting it");
            }
        }
        for (size_t i = 0; i < f.fertilizers.size(); ++i) {
            checkItem(f.fertilizers[i].itemId, "/farming/fertilizers/" + std::to_string(i) + "/itemId", "Fertilizer " + f.fertilizers[i].id);
        }
        for (size_t i = 0; i < f.tillableMapIds.size(); ++i) {
            const int id = f.tillableMapIds[i];
            if (!catalog.maps.contains(id)) c.warn(ContentCollection::MAPS, id, "/farming/tillableMapIds/" + std::to_string(i), "missing_map_link", "Farming lets map " + std::to_string(id) + " be tilled, but it does not exist");
        }
        for (size_t i = 0; i < f.greenhouseMapIds.size(); ++i) {
            const int id = f.greenhouseMapIds[i];
            if (!catalog.maps.contains(id)) c.warn(ContentCollection::MAPS, id, "/farming/greenhouseMapIds/" + std::to_string(i), "missing_map_link", "Farming marks map " + std::to_string(id) + " as a greenhouse, but it does not exist");
        }
    }
    if (game.npcSchedules.has_value()) {
        const auto& ns = *game.npcSchedules;
        for (size_t i = 0; i < ns.routines.size(); ++i) {
            const auto& r = ns.routines[i];
            const std::string at = "/npcSchedules/routines/" + std::to_string(i);
            if (!catalog.npcs.contains(r.npcId)) {
                c.error(ContentCollection::NPCS, r.npcId, at + "/npcId", "missing_reference",
                        "A routine is for NPC " + std::to_string(r.npcId) + ", which does not exist");
            }
            for (size_t j = 0; j < r.stops.size(); ++j) {
                const auto& st = r.stops[j];
                const std::string sp = at + "/stops/" + std::to_string(j);
                auto mit = catalog.maps.find(st.mapId);
                if (mit == catalog.maps.end()) {
                    c.error(ContentCollection::MAPS, st.mapId, sp + "/mapId", "missing_reference",
                            "A stop of NPC " + std::to_string(r.npcId) + " is on map " + std::to_string(st.mapId) + ", which does not exist");
                } else if (!mit->second.isInBounds(st.x, st.y)) {
                    c.error(ContentCollection::MAPS, st.mapId, sp, "invalid_value",
                            "A stop of NPC " + std::to_string(r.npcId) + " at (" + std::to_string(st.x) + ", " + std::to_string(st.y) + ") is off map " + std::to_string(st.mapId));
                } else if (const auto* cell = mit->second.getCell(st.x, st.y); cell && cell->isBlocked()) {
                    c.warn(ContentCollection::MAPS, st.mapId, sp, "invalid_value",
                           "A stop of NPC " + std::to_string(r.npcId) + " at (" + std::to_string(st.x) + ", " + std::to_string(st.y) + ") is a blocked tile");
                }
            }
        }
        for (int npcId : ns.npcIds()) {
            for (const auto& [mid, m] : catalog.maps) {
                bool spawned = false;
                for (const auto& s : m.npcSpawns) if (s.npcId == npcId) { spawned = true; break; }
                if (spawned) {
                    c.error(ContentCollection::MAPS, mid, "/npcSpawns", "invalid_value",
                            "NPC " + std::to_string(npcId) + " keeps a routine in npcSchedules, so it must not also be spawned by map " + std::to_string(mid));
                }
            }
        }
    }
    if (game.worldFlags.has_value()) {
        for (size_t i = 0; i < game.worldFlags->areas.size(); ++i) {
            const auto& a = game.worldFlags->areas[i];
            const std::string at = "/worldFlags/areas/" + std::to_string(i);
            auto mit = catalog.maps.find(a.mapId);
            if (mit == catalog.maps.end()) {
                c.error(ContentCollection::MAPS, a.mapId, at + "/mapId", "missing_reference",
                        "World flag area for '" + a.flag + "' is on map " + std::to_string(a.mapId) + ", which does not exist");
            } else if (!mit->second.isInBounds(a.x, a.y) || !mit->second.isInBounds(a.x + a.width - 1, a.y + a.height - 1)) {
                c.error(ContentCollection::MAPS, a.mapId, at, "invalid_value",
                        "World flag area for '" + a.flag + "' (" + std::to_string(a.x) + ", " + std::to_string(a.y) + ", " +
                        std::to_string(a.width) + " x " + std::to_string(a.height) + ") does not fit on map " + std::to_string(a.mapId));
            }
        }
    }
    if (game.relationships.has_value()) {
        for (size_t i = 0; i < game.relationships->villagers.size(); ++i) {
            const auto& v = game.relationships->villagers[i];
            const std::string at = "/relationships/villagers/" + std::to_string(i);
            if (!catalog.npcs.contains(v.npcId)) {
                c.error(ContentCollection::NPCS, v.npcId, at + "/npcId", "missing_reference",
                        "Villager " + std::to_string(v.npcId) + " is not an NPC");
            }
            auto checkTaste = [&](const char* taste, const std::vector<int>& ids) {
                for (size_t j = 0; j < ids.size(); ++j) {
                    if (!catalog.items.contains(ids[j])) {
                        c.error(ContentCollection::ITEMS, ids[j], at + "/" + taste + "/" + std::to_string(j), "missing_reference",
                                "Villager " + std::to_string(v.npcId) + " has a taste for item " + std::to_string(ids[j]) + ", which does not exist");
                    }
                }
            };
            checkTaste("loved", v.loved);
            checkTaste("liked", v.liked);
            checkTaste("disliked", v.disliked);
            checkTaste("hated", v.hated);
        }
    }
    if (game.housing.has_value()) {
        for (size_t i = 0; i < game.housing->tiers.size(); ++i) {
            const auto& t = game.housing->tiers[i];
            const std::string at = "/housing/tiers/" + std::to_string(i);
            auto mit = catalog.maps.find(t.templateMapId);
            if (mit == catalog.maps.end()) {
                c.error(ContentCollection::MAPS, t.templateMapId, at + "/templateMapId", "missing_reference",
                        "Housing tier " + std::to_string(t.tier) + " uses map " + std::to_string(t.templateMapId) + ", which does not exist");
            } else {
                if (!mit->second.instanced) {
                    c.error(ContentCollection::MAPS, t.templateMapId, at + "/templateMapId", "invalid_value",
                            "Housing tier " + std::to_string(t.tier) + " map " + std::to_string(t.templateMapId) + " must have instanced = true");
                }
                if (!mit->second.isInBounds(t.entryX, t.entryY)) {
                    c.error(ContentCollection::MAPS, t.templateMapId, at, "invalid_value",
                            "Housing tier " + std::to_string(t.tier) + " entry (" + std::to_string(t.entryX) + ", " + std::to_string(t.entryY) + ") is off map " + std::to_string(t.templateMapId));
                }
            }
        }
    }
    return ContentReport{std::move(c.issues)};
}

} // namespace morgana::domain::validation
