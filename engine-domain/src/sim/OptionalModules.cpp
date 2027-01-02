#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <stdexcept>

namespace morgana::domain::sim {

namespace {

bool isAsciiLower(char c) noexcept { return c >= 'a' && c <= 'z'; }
bool isAsciiUpper(char c) noexcept { return c >= 'A' && c <= 'Z'; }
bool isAsciiDigit(char c) noexcept { return c >= '0' && c <= '9'; }

std::vector<std::string_view> allGenreTags() {
    return {
        SystemTags::kRpg, SystemTags::kRoguelike, SystemTags::kFarming,
        SystemTags::kRoleplay, SystemTags::kAction, SystemTags::kSurvival,
        SystemTags::kStrategy
    };
}

} // namespace

const std::vector<std::pair<std::string_view, std::string_view>>& SystemTags::titles() {
    static const std::vector<std::pair<std::string_view, std::string_view>> kTitles = {
        {kRpg, "Online RPG"},
        {kRoguelike, "Roguelike and dungeon crawler"},
        {kFarming, "Farming and life sim"},
        {kRoleplay, "Role-play"},
        {kAction, "Action"},
        {kSurvival, "Survival and crafting"},
        {kStrategy, "Strategy and tactics"},
    };
    return kTitles;
}

bool SystemTags::isGenre(std::string_view tag) noexcept {
    for (const auto& [k, _] : titles()) {
        if (k == tag) return true;
    }
    return false;
}

const std::vector<OptionalModuleInfo>& allOptionalModules() {
    static const std::vector<OptionalModuleInfo> kAll = {
        {OptionalModule::PARTIES, "parties", "Parties", "Group up with friends, share XP and chat privately.", {"rpg", "roguelike"}, {}},
        {OptionalModule::GUILDS, "guilds", "Guilds", "Player-run communities with ranks, tags and guild chat.", {"rpg"}, {}},
        {OptionalModule::TRADING, "trading", "Player trading", "Safe two-sided item and gold trades between players.", {"rpg"}, {}},
        {OptionalModule::CRAFTING, "crafting", "Crafting", "Recipes, crafting stations and gathering-to-gear progression.", {"rpg", "roguelike", "farming"}, {}},
        {OptionalModule::PROJECTILES, "projectiles", "Projectiles (bows and bolt spells)", "Ranged weapons and spells that fly across the map.", {"rpg", "roguelike", "action"}, {}},
        {OptionalModule::SUB_TILE_MOVEMENT, "subTileMovement", "Free pixel movement", "Smooth pixel movement instead of stepping tile by tile.", {"roguelike", "farming", "action"}, {}},
        {OptionalModule::SOFT_SEAMS, "softSeams", "Soft map seams", "Show monsters, players and loot across shared map borders, and glide smoothly when crossing them.", {"rpg", "roleplay"}, {}},
        {OptionalModule::INSTANCING, "instancing", "Instanced maps", "Maps marked instanced become a private copy for each party or solo player, closed once empty.", {"roguelike", "farming"}, {}},
        {OptionalModule::ROLE_PLAY_CHAT, "rolePlayChat", "Role-play chat", "/me actions, out-of-character talk, shouts, quiet speech and staff narration, with optional speech range.", {"roleplay", "rpg"}, {}},
        {OptionalModule::FRIENDS, "friends", "Friends list", "Keep a list of friends and see when they come online or go offline.", {"rpg", "roleplay"}, {}},
        {OptionalModule::EXPLORATION, "exploration", "World map and fog of war", "Characters reveal the minimap as they explore, and a world map shows every area they have found.", {"rpg", "roguelike"}, {}},
        {OptionalModule::IGNORE, "ignore", "Ignore list", "Silence chat, whispers, mail and invitations from chosen players (staff cannot be ignored).", {"rpg", "roleplay"}, {}},
        {OptionalModule::MARKET, "market", "Player market", "List items for sale for the world currency and buy what other players list; sellers are paid by mail (needs the mail module).", {"rpg"}, {"mail"}},
        {OptionalModule::MAIL, "mail", "Mail", "Send letters with an item attached to any character, online or not, and collect them from a mailbox.", {"rpg"}, {}},
        {OptionalModule::REBIRTH, "rebirth", "Rebirth", "Reset a character to a lower level for lasting rewards (needs a rebirth section in the game rules).", {"rpg"}, {}},
        {OptionalModule::PROMOTION, "promotion", "Promotion ranks", "Class ranks earned at set levels that unlock spells and gear (needs a promotion section in the game rules).", {"rpg"}, {}},
        {OptionalModule::ARENA, "arena", "Arena", "Queue for rated team fights with no death penalty (needs an arena section in the game rules).", {"rpg", "action"}, {}},
        {OptionalModule::GUILD_WAR, "guildWar", "Guild War", "Scheduled wars where guilds fight for an area (needs a guildWar section in the game rules).", {"rpg"}, {"guilds"}},
        {OptionalModule::GUILD_BANK, "guildBank", "Guild bank", "A shared vault for each guild (needs a guildBank section in the game rules).", {"rpg"}, {"guilds"}},
        {OptionalModule::GUILD_DONATIONS, "guildDonations", "Guild donations", "Members donate materials to raise their guild's level and perks (needs a guildDonations section in the game rules).", {"rpg"}, {"guilds"}},
        {OptionalModule::PETS, "pets", "Pets", "Followers that fight beside their owner and level up (needs pet monsters in the content).", {"rpg", "farming"}, {}},
        {OptionalModule::COMPANIONS, "companions", "Companions", "Allies that scripts bring along with a character; they follow and fight beside them (needs companion NPCs in the content).", {"rpg", "roguelike"}, {}},
        {OptionalModule::STALLS, "stalls", "Player stalls", "Players set up a stall and sell from it while they stand still.", {"rpg"}, {}},
        {OptionalModule::DURABILITY, "durability", "Gear wear", "Weapons and armour wear out with use and can be repaired (needs a durability section in the game rules).", {"rpg", "roguelike"}, {}},
        {OptionalModule::GEAR_UPGRADES, "gearUpgrades", "Gear upgrades", "Sockets, gems, tier and quality upgrades on worn gear (needs a gearUpgrade section in the game rules).", {"rpg"}, {}},
        {OptionalModule::RESPEC, "respec", "Attribute respec", "Take back spent attribute points from an NPC.", {"rpg"}, {}},
        {OptionalModule::THREAT, "threat", "Threat table", "Monsters follow whoever has done the most, not whoever hit last (needs threat settings in combat.npcs).", {"rpg", "roguelike"}, {}},
        {OptionalModule::BOSS_ENCOUNTERS, "bossEncounters", "Boss encounters", "Scripted boss fights with phases, ground attacks and called adds.", {"roguelike", "rpg"}, {}},
        {OptionalModule::LUA_PLUGINS, "luaPlugins", "Lua plugins", "Lua plugins in the game's scripts that add to or replace the engine's systems.", allGenreTags(), {}},
        {OptionalModule::RUN_LIFECYCLE, "runLifecycle", "Dungeon runs", "Track dungeon runs with timers, custom seeds, extraction or ephemeral runs, and optional permadeath (needs a runs section in the game rules).", {"roguelike"}, {"instancing"}},
        {OptionalModule::BOONS, "boons", "Roguelike boons", "Offer and stack roguelike boon upgrades (/boon) that can clear when a run ends (needs boons in the game rules).", {"roguelike"}, {}},
        {OptionalModule::SKILL_TREES, "skillTrees", "Skill trees", "Per-class skill and talent trees (/skills) spending points earned on level-up (needs skillTree in the game rules).", {"roguelike", "rpg"}, {}},
        {OptionalModule::WORLD_STATE, "worldState", "World state", "Things placed on a map that stay there: walls, chests, signs, the base of base building and claims (needs worldObjects in the game rules).", {"survival", "farming", "rpg", "roleplay"}, {}},
        {OptionalModule::TERRITORY, "territory", "Territory", "Claim land: only owners (and their guild or friends) build on it, claims keep apart and hold a limited number of pieces, safe zones and timed attack windows (needs territory and worldObjects in the game rules).", {"survival", "farming", "rpg"}, {"worldState"}},
        {OptionalModule::FARMING, "farming", "Farming", "Till the ground, sow seeds, water and harvest crops that grow through the seasons, even while nobody is near (needs farming and worldObjects in the game rules).", {"farming"}, {"worldState"}},
        {OptionalModule::NPC_SCHEDULES, "npcSchedules", "Villager schedules", "Townsfolk who keep a daily routine on the clock, walking between places and maps (needs npcSchedules and a clock in the game rules).", {"farming", "rpg", "roleplay"}, {}},
        {OptionalModule::WORLD_FLAGS, "worldFlags", "World flags", "Server-wide flags that open or close parts of maps for everyone at once, such as a bridge the town rebuilds (needs worldFlags in the game rules).", {"farming", "rpg", "roleplay", "survival"}, {}},
        {OptionalModule::RELATIONSHIPS, "relationships", "Relationships", "Friendship with villagers: a daily talk and gifts they love or hate earn hearts (needs relationships in the game rules).", {"farming", "rpg", "roleplay"}, {}},
        {OptionalModule::COMBAT_STANCE, "combatStance", "Combat stance", "A SAFE / PvE / PvP stance each character chooses (/stance), with per-map permission, arming and disarming times, and forced PvP in an attack window (needs combatStance in the game rules).", {"survival", "rpg"}, {}},
        {OptionalModule::SCHEDULER, "scheduler", "Scheduler", "Real-world-time events: weekly resets, daily bonuses, timed windows with advance warnings in chat and for Lua plugins (needs schedules in the game rules).", {"survival", "rpg", "roleplay"}, {}},
        {OptionalModule::Z_LEVELS, "zLevels", "Z-levels and bridges", "Walkable height layers so characters can cross both over and under bridges.", {"rpg", "roguelike", "roleplay"}, {}},
        {OptionalModule::GRAPPLE, "grapple", "Grapple and hookshot", "Pulls characters across gaps of blocked tiles to grapple anchor tiles.", {"rpg", "roguelike"}, {}},
        {OptionalModule::BOUNTIES, "bounties", "Player bounties", "Place and claim currency bounties on players in PvP (/bounty).", {"rpg", "survival"}, {}},
        {OptionalModule::HOUSING, "housing", "Housing", "Per-owner persisted interior instances with access policies, upgrades and furniture.", {"farming", "rpg", "roleplay"}, {"worldState", "instancing"}},
        {OptionalModule::TURN_ENGINE, "turnEngine", "Turn & phase engine", "Deterministic turn order, named phases, and action gating per map (needs turns in game rules).", {"strategy", "rpg", "roguelike"}, {}},
        {OptionalModule::KINEMATIC_PHYSICS, "kinematicPhysics", "2D Kinematic Physics", "Deterministic side-view platformer (gravity, coyote time, jump buffer, one-way platforms, ladders) and belt-scroller Z-altitude/juggle physics (needs physics in game rules).", {"action"}, {}},
        {OptionalModule::SWARM, "swarm", "Swarm & horde engine", "Lightweight high-density horde enemies with steering, separation, projectile hits and contact damage (needs swarm in game rules).", {"action", "roguelike"}, {}},
        {OptionalModule::MASTERY_TRAINING, "masteryTraining", "Mastery & offline training", "Weapon proficiency, action-skill mastery, equipment passives, and online-AFK or offline training catch-up (needs weaponProficiency, skillMastery or offlineTraining in game rules).", {"rpg", "action"}, {}},
        {OptionalModule::LIFESKILL_MASTERY, "lifeskillMastery", "Lifeskill mastery", "Three-tier gathering and crafting specialization (Apprentice, Journeyman, Grandmaster) with yield and power perks (needs lifeskillMastery in game rules).", {"rpg", "farming", "survival"}, {}},
    };
    return kAll;
}

const OptionalModuleInfo& optionalModuleInfo(OptionalModule m) {
    return allOptionalModules().at(static_cast<size_t>(m));
}

std::string_view optionalModuleKey(OptionalModule m) noexcept {
    const auto idx = static_cast<size_t>(m);
    const auto& all = allOptionalModules();
    return idx < all.size() ? all[idx].configKey : std::string_view{};
}

std::optional<OptionalModule> optionalModuleFromConfigKey(std::string_view key) {
    for (const auto& info : allOptionalModules()) {
        if (info.configKey == key) return info.module;
    }
    return std::nullopt;
}

std::vector<OptionalModule> optionalModulesWithTag(std::string_view tag) {
    std::vector<OptionalModule> out;
    for (const auto& info : allOptionalModules()) {
        if (std::find(info.tags.begin(), info.tags.end(), tag) != info.tags.end()) {
            out.push_back(info.module);
        }
    }
    return out;
}

std::vector<std::pair<OptionalModule, OptionalModule>> optionalModuleUnmetRequirements(
    const std::vector<std::string>& disabledKeys
) {
    std::set<std::string> off(disabledKeys.begin(), disabledKeys.end());
    std::vector<std::pair<OptionalModule, OptionalModule>> out;
    for (const auto& info : allOptionalModules()) {
        if (off.contains(std::string(info.configKey))) continue;
        for (std::string_view req : info.requiresKeys) {
            if (off.contains(std::string(req))) {
                if (auto dep = optionalModuleFromConfigKey(req); dep.has_value()) {
                    out.emplace_back(info.module, *dep);
                }
            }
        }
    }
    return out;
}

bool ModuleFlags::isEnabled(OptionalModule module) const noexcept {
    return !disabled.contains(module);
}

bool ModuleFlags::isEnabled(std::string_view moduleId) const {
    if (auto builtIn = optionalModuleFromConfigKey(moduleId); builtIn.has_value()) {
        return isEnabled(*builtIn);
    }
    return !disabledCustom.contains(std::string(moduleId));
}

std::vector<std::string> ModuleFlags::disabledKeys() const {
    std::vector<std::string> out;
    out.reserve(disabled.size() + disabledCustom.size());
    for (OptionalModule m : disabled) out.emplace_back(optionalModuleKey(m));
    for (const auto& c : disabledCustom) out.push_back(c);
    std::sort(out.begin(), out.end());
    return out;
}

ModuleFlags ModuleFlags::fromDisabledKeys(const std::vector<std::string>& keys) {
    ModuleFlags flags;
    for (const auto& k : keys) {
        if (auto builtIn = optionalModuleFromConfigKey(k); builtIn.has_value()) {
            flags.disabled.insert(*builtIn);
        } else if (ModuleRegistry::isCustomId(k)) {
            flags.disabledCustom.insert(k);
        }
    }
    return flags;
}

bool ModuleRegistry::isValidPluginId(std::string_view id) noexcept {
    if (id.size() < 2 || id.size() > 32 || !isAsciiLower(id[0])) return false;
    for (size_t i = 1; i < id.size(); ++i) {
        const char c = id[i];
        if (!isAsciiLower(c) && !isAsciiDigit(c) && c != '_' && c != '-') return false;
    }
    return true;
}

bool ModuleRegistry::isValidModuleName(std::string_view name) noexcept {
    if (name.empty() || name.size() > 48 || !isAsciiLower(name[0])) return false;
    for (size_t i = 1; i < name.size(); ++i) {
        const char c = name[i];
        if (!isAsciiLower(c) && !isAsciiUpper(c) && !isAsciiDigit(c) && c != '_' && c != '.' && c != '-') return false;
    }
    return true;
}

bool ModuleRegistry::isCustomId(std::string_view id) noexcept {
    const size_t colon = id.find(':');
    if (colon == std::string_view::npos) return false;
    if (id.find(':', colon + 1) != std::string_view::npos) return false;
    return isValidPluginId(id.substr(0, colon)) && isValidModuleName(id.substr(colon + 1));
}

ModuleRegistry::ModuleRegistry() {
    for (const auto& info : allOptionalModules()) {
        std::string id(info.configKey);
        ModuleDescriptor desc;
        desc.id = id;
        desc.displayName = std::string(info.displayName);
        desc.description = std::string(info.description);
        desc.builtIn = true;
        for (std::string_view t : info.tags) desc.tags.emplace(t);
        for (std::string_view r : info.requiresKeys) desc.requiresKeys.emplace(r);
        modules_[id] = std::move(desc);
        order_.push_back(std::move(id));
    }
}

const ModuleDescriptor& ModuleRegistry::registerModule(
    std::string_view pluginId,
    std::string_view name,
    std::string_view displayName,
    std::string_view description
) {
    if (!isValidPluginId(pluginId)) {
        throw std::invalid_argument("Invalid plugin id: " + std::string(pluginId));
    }
    if (!isValidModuleName(name)) {
        throw std::invalid_argument("Invalid module name: " + std::string(name));
    }
    std::string id = std::string(pluginId) + ":" + std::string(name);
    if (modules_.contains(id)) {
        throw std::invalid_argument("Module '" + id + "' is already registered");
    }
    ModuleDescriptor desc;
    desc.id = id;
    desc.displayName = displayName.empty() ? id : std::string(displayName);
    desc.description = std::string(description);
    auto [it, _] = modules_.emplace(id, std::move(desc));
    order_.push_back(id);
    return it->second;
}

bool ModuleRegistry::unregisterModule(std::string_view id) {
    std::string key(id);
    auto it = modules_.find(key);
    if (it == modules_.end() || it->second.builtIn) return false;
    modules_.erase(it);
    order_.erase(std::remove(order_.begin(), order_.end(), key), order_.end());
    return true;
}

const ModuleDescriptor* ModuleRegistry::get(std::string_view id) const {
    auto it = modules_.find(std::string(id));
    return it == modules_.end() ? nullptr : &it->second;
}

std::vector<ModuleDescriptor> ModuleRegistry::all() const {
    std::vector<ModuleDescriptor> out;
    out.reserve(order_.size());
    for (const auto& id : order_) {
        if (auto it = modules_.find(id); it != modules_.end()) out.push_back(it->second);
    }
    return out;
}

std::vector<SystemGroup> SystemGroups::grouped(const std::vector<OptionalModule>& modules) {
    std::vector<OptionalModule> input = modules;
    if (input.empty()) {
        for (const auto& info : allOptionalModules()) input.push_back(info.module);
    }
    std::map<std::string_view, std::vector<OptionalModule>> byHome;
    for (OptionalModule m : input) {
        const auto& info = optionalModuleInfo(m);
        bool hasAll = true;
        for (const auto& [tag, _] : SystemTags::titles()) {
            if (std::find(info.tags.begin(), info.tags.end(), tag) == info.tags.end()) {
                hasAll = false;
                break;
            }
        }
        std::string_view home = hasAll ? kGeneral : (info.tags.empty() ? kGeneral : info.tags.front());
        byHome[home].push_back(m);
    }
    std::vector<SystemGroup> out;
    for (const auto& [tag, title] : SystemTags::titles()) {
        if (auto it = byHome.find(tag); it != byHome.end()) {
            out.push_back(SystemGroup{std::string(tag), std::string(title), std::move(it->second)});
        }
    }
    if (auto it = byHome.find(kGeneral); it != byHome.end()) {
        out.push_back(SystemGroup{std::string(kGeneral), "Works with every genre", std::move(it->second)});
    }
    return out;
}

std::set<std::string> SystemGroups::disabledKeysFor(
    std::string_view genre,
    const std::vector<OptionalModule>& modules
) {
    if (!isGenre(genre)) {
        throw std::invalid_argument("Not a genre: " + std::string(genre));
    }
    std::vector<OptionalModule> input = modules;
    if (input.empty()) {
        for (const auto& info : allOptionalModules()) input.push_back(info.module);
    }
    std::set<std::string> out;
    for (OptionalModule m : input) {
        const auto& info = optionalModuleInfo(m);
        if (std::find(info.tags.begin(), info.tags.end(), genre) == info.tags.end()) {
            out.emplace(info.configKey);
        }
    }
    return out;
}

} // namespace morgana::domain::sim
