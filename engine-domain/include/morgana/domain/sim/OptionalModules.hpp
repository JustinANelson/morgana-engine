#pragma once

#include <array>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace morgana::domain::sim {

struct SystemTags {
    static constexpr std::string_view kRpg = "rpg";
    static constexpr std::string_view kRoguelike = "roguelike";
    static constexpr std::string_view kFarming = "farming";
    static constexpr std::string_view kRoleplay = "roleplay";
    static constexpr std::string_view kAction = "action";
    static constexpr std::string_view kSurvival = "survival";
    static constexpr std::string_view kStrategy = "strategy";

    static const std::vector<std::pair<std::string_view, std::string_view>>& titles();
    static bool isGenre(std::string_view tag) noexcept;
};

enum class OptionalModule {
    PARTIES,
    GUILDS,
    TRADING,
    CRAFTING,
    PROJECTILES,
    SUB_TILE_MOVEMENT,
    SOFT_SEAMS,
    INSTANCING,
    ROLE_PLAY_CHAT,
    FRIENDS,
    EXPLORATION,
    IGNORE,
    MARKET,
    MAIL,
    REBIRTH,
    PROMOTION,
    ARENA,
    GUILD_WAR,
    GUILD_BANK,
    GUILD_DONATIONS,
    PETS,
    COMPANIONS,
    STALLS,
    DURABILITY,
    GEAR_UPGRADES,
    RESPEC,
    THREAT,
    BOSS_ENCOUNTERS,
    LUA_PLUGINS,
    RUN_LIFECYCLE,
    BOONS,
    SKILL_TREES,
    WORLD_STATE,
    TERRITORY,
    FARMING,
    NPC_SCHEDULES,
    WORLD_FLAGS,
    RELATIONSHIPS,
    COMBAT_STANCE,
    SCHEDULER,
    Z_LEVELS,
    GRAPPLE,
    BOUNTIES,
    HOUSING,
    TURN_ENGINE,
    KINEMATIC_PHYSICS,
    SWARM,
    MASTERY_TRAINING,
    LIFESKILL_MASTERY
};

struct OptionalModuleInfo {
    OptionalModule module;
    std::string_view configKey;
    std::string_view displayName;
    std::string_view description;
    std::vector<std::string_view> tags;
    std::vector<std::string_view> requiresKeys;
};

const std::vector<OptionalModuleInfo>& allOptionalModules();
const OptionalModuleInfo& optionalModuleInfo(OptionalModule m);
std::string_view optionalModuleKey(OptionalModule m) noexcept;
std::optional<OptionalModule> optionalModuleFromConfigKey(std::string_view key);
std::vector<OptionalModule> optionalModulesWithTag(std::string_view tag);
std::vector<std::pair<OptionalModule, OptionalModule>> optionalModuleUnmetRequirements(
    const std::vector<std::string>& disabledKeys
);

struct ModuleFlags {
    std::set<OptionalModule> disabled;
    std::set<std::string> disabledCustom;

    bool isEnabled(OptionalModule module) const noexcept;
    bool isEnabled(std::string_view moduleId) const;
    std::vector<std::string> disabledKeys() const;

    static ModuleFlags allEnabled() { return {}; }
    static ModuleFlags fromDisabledKeys(const std::vector<std::string>& keys);
};

struct ModuleDescriptor {
    std::string id;
    std::string displayName;
    std::string description;
    bool builtIn = false;
    std::set<std::string> tags;
    std::set<std::string> requiresKeys;
};

class ModuleRegistry {
public:
    ModuleRegistry();

    const ModuleDescriptor& registerModule(
        std::string_view pluginId,
        std::string_view name,
        std::string_view displayName,
        std::string_view description = ""
    );
    bool unregisterModule(std::string_view id);
    const ModuleDescriptor* get(std::string_view id) const;
    std::vector<ModuleDescriptor> all() const;

    static bool isCustomId(std::string_view id) noexcept;
    static bool isValidPluginId(std::string_view id) noexcept;
    static bool isValidModuleName(std::string_view name) noexcept;

private:
    std::map<std::string, ModuleDescriptor> modules_;
    std::vector<std::string> order_;
};

struct SystemGroup {
    std::string tag;
    std::string title;
    std::vector<OptionalModule> systems;
};

struct SystemGroups {
    static constexpr std::string_view kGeneral = "general";

    static std::vector<SystemGroup> grouped(const std::vector<OptionalModule>& modules = {});
    static bool isGenre(std::string_view tag) noexcept { return SystemTags::isGenre(tag); }
    static std::set<std::string> disabledKeysFor(
        std::string_view genre,
        const std::vector<OptionalModule>& modules = {}
    );
};

} // namespace morgana::domain::sim
