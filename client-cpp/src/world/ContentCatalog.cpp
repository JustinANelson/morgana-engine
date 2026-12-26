#include "world/MapData.hpp"
#include "world/MapDataHelpers.hpp"

namespace morgana::world {

using namespace detail;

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
    if (j.contains("restore") && j["restore"].is_object()) {
        for (const auto& [k, v] : j["restore"].items()) {
            if (v.is_number_integer() && v.get<int>() > 0) item.restores.emplace_back(k, v.get<int>());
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
    spell.description = j.value("description", "");
    if (j.contains("costs") && j["costs"].is_object()) {
        for (const auto& [vital, amount] : j["costs"].items()) {
            if (amount.is_number_integer() && amount.get<int>() > 0) spell.costs.emplace_back(vital, amount.get<int>());
        }
    }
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
    s.description = j.value("description", "");
    s.iconId = j.value("iconId", 0);
    s.levelReq = j.value("levelReq", 1);
    s.weaponProficiencyLevelReq = j.value("weaponProficiencyLevelReq", 0);
    s.ultimateStyle = j.value("ultimateStyle", "");
    const int fallbackEnd = j.value("startupTicks", 0) + j.value("activeTicks", 1) + j.value("recoveryTicks", 1);
    s.cancelTicks = j.value("cancelFromTick", fallbackEnd);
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
    ns.footprintWidth = std::clamp(j.value("footprintWidth", 1), 1, 8);
    ns.footprintHeight = std::clamp(j.value("footprintHeight", 1), 1, 8);
    if (j.contains("aura") && j["aura"].is_object()) {
        const auto& a = j["aura"];
        ns.aura.style = a.value("style", std::string("glyph_rings"));
        ns.aura.colorHex = a.value("colorHex", ns.aura.colorHex);
        ns.aura.radiusPixels = a.value("radiusPixels", ns.aura.radiusPixels);
        ns.aura.rings = a.value("rings", ns.aura.rings);
        ns.aura.glyphsPerRing = a.value("glyphsPerRing", ns.aura.glyphsPerRing);
        ns.aura.turnMillis = a.value("turnMillis", ns.aura.turnMillis);
    }
    if (j.contains("encounter") && j["encounter"].is_object()) {
        ns.boss = true;
        const auto& enc = j["encounter"];
        if (enc.contains("phases") && enc["phases"].is_array()) {
            for (const auto& ph : enc["phases"]) {
                if (!ph.is_object()) continue;
                const int at = ph.value("fromLifePercent", 100);
                if (at > 0 && at < 100) ns.bossPhases.push_back(at);
            }
        }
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

static void addClassName(std::unordered_map<int, std::string>& catalog, const nlohmann::json& j) {
    if (const int id = j.value("id", 0); id > 0) catalog[id] = j.value("name", "");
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
    addFromFiles<std::string>(out.classNames, gameDir, "classes", addClassName);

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
    addFromWire<std::string>(out.classNames, catalog, "classes", addClassName);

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

} // namespace morgana::world
