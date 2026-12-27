#include "world/UiRules.hpp"
#include "world/MapData.hpp"

#include <algorithm>
#include <functional>

namespace morgana::world {

namespace {

std::string text(const nlohmann::json& j, const char* key, const std::string& fallback = "") {
    return j.contains(key) && j[key].is_string() ? j[key].get<std::string>() : fallback;
}

bool flag(const nlohmann::json& j, const char* key, bool fallback) {
    return j.contains(key) && j[key].is_boolean() ? j[key].get<bool>() : fallback;
}

int whole(const nlohmann::json& j, const char* key, int fallback) {
    return j.contains(key) && j[key].is_number_integer() ? j[key].get<int>() : fallback;
}

void words(const nlohmann::json& j, const char* key, std::map<std::string, std::string>& into) {
    if (!j.contains(key) || !j[key].is_object()) return;
    for (const auto& [k, v] : j[key].items()) if (v.is_string()) into[k] = v.get<std::string>();
}

int zoomSetting(const std::string& name) {
    if (name == "fit") return -2;
    if (name == "half") return -1;
    if (name == "0.75x") return 75;
    if (name == "1x") return 1;
    if (name == "1.5x") return 150;
    if (name == "2x") return 2;
    if (name == "2.5x") return 250;
    if (name == "3x") return 3;
    return 0;
}

std::string lookup(const std::map<std::string, std::string>& from, const std::string& id, const std::string& fallback) {
    const auto it = from.find(id);
    return it != from.end() && !it->second.empty() ? it->second : fallback;
}

} // namespace

std::string UiCommandWheelDef::badge(int value) const {
    if (badgeVariable.empty() || value < 0 || value >= static_cast<int>(badges.size())) return key;
    return badges[static_cast<std::size_t>(value)];
}

int UiRules::buttonIcon(const std::string& id) const {
    const auto it = buttonIcons.find(id);
    return it == buttonIcons.end() ? 0 : it->second;
}

std::string UiRules::buttonLabel(const std::string& id, const std::string& fallback) const {
    return lookup(buttonLabels, id, fallback);
}

std::string UiRules::menuLabel(const std::string& id, const std::string& fallback) const {
    return lookup(menuLabels, id, fallback);
}

bool UiRules::menuShows(const std::string& id) const {
    if (menuHide.count(id) > 0) return false;
    if (id == "social") return party;
    if (id == "skills") return combat && spells;
    if (id == "chat") return chat;
    if (id == "commands") return commandWheel.present();
    return true;
}

UiRules parseUiRules(const nlohmann::json& ui) {
    UiRules out;
    if (!ui.is_object()) return out;
    out.combat = flag(ui, "combat", out.combat);
    out.spells = flag(ui, "spells", out.spells);
    out.hotbar = flag(ui, "hotbar", out.hotbar);
    out.minimap = flag(ui, "minimap", out.minimap);
    out.chat = flag(ui, "chat", out.chat);
    out.party = flag(ui, "party", out.party);
    out.sceneMode = text(ui, "sceneMode", out.sceneMode);
    if (out.sceneMode != "ui_only") out.sceneMode = "world";
    out.cameraMode = text(ui, "cameraMode", out.cameraMode);
    if (out.cameraMode != "free_pan") out.cameraMode = "follow";
    if (ui.contains("freePanSpeedTilesPerSec") && ui["freePanSpeedTilesPerSec"].is_number()) {
        out.freePanSpeedTilesPerSec = std::clamp(ui["freePanSpeedTilesPerSec"].get<float>(), 1.0f, 64.0f);
    }
    out.multiSelect = flag(ui, "multiSelect", out.multiSelect);
    out.twinStickAim = flag(ui, "twinStickAim", out.twinStickAim);
    out.cameraYawFollow = text(ui, "cameraYawFollow", out.cameraYawFollow);
    if (out.cameraYawFollow != "move" && out.cameraYawFollow != "aim" && out.cameraYawFollow != "hybrid") {
        out.cameraYawFollow = "none";
    }
    if (ui.contains("cameraYawFollowSpeed") && ui["cameraYawFollowSpeed"].is_number()) {
        out.cameraYawFollowSpeed = std::clamp(ui["cameraYawFollowSpeed"].get<float>(), 0.2f, 10.0f);
    }
    out.defaultZoom = zoomSetting(text(ui, "zoom", "auto"));
    out.fightOn = text(ui, "fightOn", out.fightOn);
    out.fightRangeTiles = std::clamp(whole(ui, "fightRangeTiles", out.fightRangeTiles), 1, 32);
    out.chatOn = text(ui, "chatOn", out.chatOn);
    out.tapToWalkOn = text(ui, "tapToWalkOn", out.tapToWalkOn);
    out.minimapSightTiles = std::clamp(whole(ui, "minimapSightTiles", 0), 0, 64);
    out.minimapRevealVariable = text(ui, "minimapRevealVariable");
    out.townLabel = text(ui, "townLabel");
    out.wildsLabel = text(ui, "wildsLabel");
    out.ghostTitle = text(ui, "ghostTitle");
    out.ghostText = text(ui, "ghostText");
    out.ghostReturnButton = text(ui, "ghostReturnButton");
    words(ui, "buttonLabels", out.buttonLabels);
    if (ui.contains("buttonIcons") && ui["buttonIcons"].is_object()) {
        for (const auto& [k, v] : ui["buttonIcons"].items()) {
            if (v.is_number_integer() && v.get<int>() > 0) out.buttonIcons[k] = v.get<int>();
        }
    }
    if (ui.contains("menu") && ui["menu"].is_object()) {
        const auto& m = ui["menu"];
        if (m.contains("hide") && m["hide"].is_array()) {
            for (const auto& h : m["hide"]) if (h.is_string()) out.menuHide.insert(h.get<std::string>());
        }
        words(m, "labels", out.menuLabels);
        out.marketOn = text(m, "marketOn", out.marketOn);
    }
    if (ui.contains("commandWheel") && ui["commandWheel"].is_object()) {
        const auto& w = ui["commandWheel"];
        auto& wheel = out.commandWheel;
        wheel.label = text(w, "label", wheel.label);
        wheel.key = text(w, "key");
        wheel.showWhen = text(w, "showWhen");
        wheel.needsCompanion = flag(w, "needsCompanion", false);
        wheel.badgeVariable = text(w, "badgeVariable");
        if (w.contains("badges") && w["badges"].is_array()) {
            for (const auto& b : w["badges"]) if (b.is_string()) wheel.badges.push_back(b.get<std::string>());
        }
        if (w.contains("commands") && w["commands"].is_array()) {
            for (const auto& c : w["commands"]) {
                if (!c.is_object() || wheel.commands.size() >= UiCommandWheelDef::kMax) continue;
                UiCommandDef d{text(c, "label"), text(c, "command"), text(c, "short"), text(c, "color")};
                if (d.shortLabel.empty()) d.shortLabel = d.label;
                if (!d.command.empty()) wheel.commands.push_back(std::move(d));
            }
        }
    }
    if (ui.contains("desktop") && ui["desktop"].is_object()) out.desktop = ui["desktop"];
    return out;
}

bool areaAllows(const std::string& area, bool wilds, bool enemyNear) {
    if (area == "everywhere") return true;
    if (area == "town") return !wilds;
    if (area == "wilds") return wilds;
    if (area == "near_enemies") return wilds || enemyNear;
    return false;
}

void forEachDesktopText(nlohmann::json& desktop, const std::function<void(std::string&)>& visit) {
    static const std::set<std::string> kRead = {
        "watermark", "enterLabel", "objectives", "title", "body", "category", "text", "label", "labels"
    };
    std::function<void(nlohmann::json&, bool)> walk = [&](nlohmann::json& j, bool readable) {
        if (j.is_string()) {
            if (!readable) return;
            auto s = j.get<std::string>();
            visit(s);
            j = s;
        } else if (j.is_array()) {
            for (auto& e : j) walk(e, readable);
        } else if (j.is_object()) {
            for (auto it = j.begin(); it != j.end(); ++it) walk(it.value(), readable || kRead.count(it.key()) > 0);
        }
    };
    walk(desktop, false);
}


void parseGearDisplay(const nlohmann::json& j, GameMetadata& out) {
    if (j.contains("loot") && j["loot"].is_object() && j["loot"].contains("rarities") && j["loot"]["rarities"].is_array()) {
        for (const auto& jr : j["loot"]["rarities"]) {
            RarityDef r;
            r.id = jr.value("id", "");
            r.name = jr.value("name", r.id);
            r.colorHex = jr.value("color", "");
            r.plain = jr.value("unlabeled", false) || out.rarities.empty();
            r.statPercent = whole(jr, "statPercent", 0);
            if (!r.id.empty()) out.rarities.push_back(std::move(r));
        }
    }
    if (j.contains("tuning") && j["tuning"].is_object()) {
        const auto& t = j["tuning"];
        auto& g = out.gearRules;
        g.plusWeaponDamage = whole(t, "plusWeaponDamage", g.plusWeaponDamage);
        g.plusArmorDefense = whole(t, "plusArmorDefense", g.plusArmorDefense);
        g.plusRingHp = whole(t, "plusRingHp", g.plusRingHp);
        g.plusPercentPerLevel = whole(t, "plusPercentPerLevel", g.plusPercentPerLevel);
        g.plusMinPerLevel = whole(t, "plusMinPerLevel", g.plusMinPerLevel);
        g.plusAllStats = flag(t, "plusAllStats", g.plusAllStats);
    }
    if (j.contains("gearUpgrade") && j["gearUpgrade"].is_object()) {
        const auto& gu = j["gearUpgrade"];
        out.gearComposition = gu.value("enabled", true) && gu.contains("composition") && gu["composition"].is_object();
    }
}

namespace {

int scaledPlus(const GearRules& g, int base, int plus) {
    return std::max(base * plus * g.plusPercentPerLevel / 100, base > 0 ? plus * g.plusMinPerLevel : 0);
}

int qualityBonus(const GameMetadata& game, int base, const std::string& rarity) {
    for (const auto& r : game.rarities) if (r.id == rarity) return base * r.statPercent / 100;
    return 0;
}

} // namespace

GearTotals gearTotals(const GameMetadata& game, const ItemSummary& def, const protocol::InventorySlot& stack) {
    const auto& g = game.gearRules;
    GearTotals t;
    const bool armour = def.type == "ARMOR" || def.type == "SHIELD" || def.type == "HELMET" || def.type == "BOOTS";
    if (def.type == "WEAPON" || def.attackDamage > 0) t.plusAttack = stack.plus * g.plusWeaponDamage + scaledPlus(g, def.attackDamage, stack.plus);
    if (armour || def.armorDefense > 0) t.plusDefense = stack.plus * g.plusArmorDefense + scaledPlus(g, def.armorDefense, stack.plus);
    if (def.type == "RING" || def.type == "AMULET") t.plusHp = stack.plus * g.plusRingHp;
    t.attack = def.attackDamage + qualityBonus(game, def.attackDamage, stack.rarity) + t.plusAttack;
    t.defense = def.armorDefense + qualityBonus(game, def.armorDefense, stack.rarity) + t.plusDefense;
    const auto roll = [&t](const std::string& stat, int value) {
        if (stat == "ATTACK_DAMAGE") t.attack += value;
        else if (stat == "ARMOR_DEFENSE") t.defense += value;
    };
    for (const auto& a : def.fixedAffixes) roll(a.stat, a.value);
    for (const auto& a : stack.affixes) roll(a.stat, a.value);
    return t;
}

int gearBonus(const GameMetadata& game, int base, const protocol::InventorySlot& stack) {
    return base + qualityBonus(game, base, stack.rarity) + (game.gearRules.plusAllStats ? scaledPlus(game.gearRules, base, stack.plus) : 0);
}

} // namespace morgana::world
