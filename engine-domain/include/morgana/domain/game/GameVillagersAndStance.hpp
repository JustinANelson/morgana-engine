#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/entity/CharacterSubStates.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace morgana::domain::game {

struct ClockTime;

struct WorldObjectBehaviorKind {
    static constexpr const char* kTurret = "turret";
    static constexpr const char* kAura = "aura";
    static constexpr const char* kProducer = "producer";
    static constexpr const char* kDecay = "decay";
};

struct WorldObjectBehaviorTarget {
    static constexpr const char* kOwner = "owner";
    static constexpr const char* kAllies = "allies";
    static constexpr const char* kPlayers = "players";
    static constexpr const char* kEnemies = "enemies";
};

struct WorldObjectBehavior {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.WorldObjectBehavior"; }
    std::string kind;
    int rangeTiles = 5;
    int damage = 10;
    int amount = 5;
    std::string vitalId = "hp";
    std::string target = WorldObjectBehaviorTarget::kAllies;
    int animationId = 0;
    std::string outputKey = "stock";
    int outputAmount = 1;
    int outputCap = 10;
    std::string readyLook = "ready";
    bool operator==(const WorldObjectBehavior&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("kind", &WorldObjectBehavior::kind),
            schema::field("rangeTiles", &WorldObjectBehavior::rangeTiles),
            schema::field("damage", &WorldObjectBehavior::damage),
            schema::field("amount", &WorldObjectBehavior::amount),
            schema::field("vitalId", &WorldObjectBehavior::vitalId),
            schema::field("target", &WorldObjectBehavior::target),
            schema::field("animationId", &WorldObjectBehavior::animationId),
            schema::field("outputKey", &WorldObjectBehavior::outputKey),
            schema::field("outputAmount", &WorldObjectBehavior::outputAmount),
            schema::field("outputCap", &WorldObjectBehavior::outputCap),
            schema::field("readyLook", &WorldObjectBehavior::readyLook)
        );
    }
};

struct WorldObjectKindLook {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.WorldObjectKindLook"; }
    std::string id;
    int spriteTilesetId = 0;
    int spriteTileX = 0;
    int spriteTileY = 0;
    bool operator==(const WorldObjectKindLook&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &WorldObjectKindLook::id),
            schema::field("spriteTilesetId", &WorldObjectKindLook::spriteTilesetId),
            schema::field("spriteTileX", &WorldObjectKindLook::spriteTileX),
            schema::field("spriteTileY", &WorldObjectKindLook::spriteTileY)
        );
    }
};

struct WorldObjectKind {
    static constexpr int kDefaultMaxHp = 100;
    static constexpr int kMaxHp = 10'000'000;
    static constexpr int kMaxDamagePercent = 1000;
    static constexpr int kMaxLooks = 16;
    static constexpr int kMaxFootprintTiles = 16;
    static constexpr int kMaxTickInterval = 72'000;
    static constexpr const char* kLookKey = "look";
    static constexpr const char* kLookAtKey = "lookAt";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.WorldObjectKind"; }

    std::string id;
    std::string name;
    bool blocksMovement = true;
    int maxHp = kDefaultMaxHp;
    bool attackable = false;
    int weaponDamagePercent = 100;
    int siegeDamagePercent = 100;
    std::vector<std::string> tags;
    int spriteTilesetId = 0;
    int spriteTileX = 0;
    int spriteTileY = 0;
    std::vector<WorldObjectKindLook> looks;
    int widthTiles = 1;
    int heightTiles = 1;
    int tickIntervalTicks = 0;
    std::optional<WorldObjectBehavior> behavior = std::nullopt;

    std::string displayName() const { return name.empty() ? id : name; }
    const WorldObjectKindLook* look(std::string_view lookId) const noexcept;
    std::vector<spatial::TileCoord> footprintTiles(int anchorX, int anchorY) const;
    static std::string lookIdAt(const std::map<std::string, std::string>& data, int64_t tick);

    bool operator==(const WorldObjectKind&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &WorldObjectKind::id),
            schema::field("name", &WorldObjectKind::name),
            schema::field("blocksMovement", &WorldObjectKind::blocksMovement),
            schema::field("maxHp", &WorldObjectKind::maxHp),
            schema::field("attackable", &WorldObjectKind::attackable),
            schema::field("weaponDamagePercent", &WorldObjectKind::weaponDamagePercent),
            schema::field("siegeDamagePercent", &WorldObjectKind::siegeDamagePercent),
            schema::field("tags", &WorldObjectKind::tags),
            schema::field("spriteTilesetId", &WorldObjectKind::spriteTilesetId),
            schema::field("spriteTileX", &WorldObjectKind::spriteTileX),
            schema::field("spriteTileY", &WorldObjectKind::spriteTileY),
            schema::field("looks", &WorldObjectKind::looks),
            schema::field("widthTiles", &WorldObjectKind::widthTiles),
            schema::field("heightTiles", &WorldObjectKind::heightTiles),
            schema::field("tickIntervalTicks", &WorldObjectKind::tickIntervalTicks),
            schema::field("behavior", &WorldObjectKind::behavior)
        );
    }
};

struct WorldObjectsDefinition {
    static constexpr int kDefaultMaxPerMap = 20'000;
    static constexpr int kMaxPerMap = 500'000;
    static constexpr int kMaxKinds = 512;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.WorldObjectsDefinition"; }
    std::vector<WorldObjectKind> kinds;
    int maxPerMap = kDefaultMaxPerMap;
    std::vector<std::string> siegeWeaponTypes;
    const WorldObjectKind* kind(std::string_view id) const noexcept;
    bool operator==(const WorldObjectsDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("kinds", &WorldObjectsDefinition::kinds),
            schema::field("maxPerMap", &WorldObjectsDefinition::maxPerMap),
            schema::field("siegeWeaponTypes", &WorldObjectsDefinition::siegeWeaponTypes)
        );
    }
};

enum class StancePermission { NONE, OPTIONAL, FORCED };

struct StanceMapRule {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.StanceMapRule"; }
    std::vector<int> mapIds;
    StancePermission permission = StancePermission::NONE;
    bool operator==(const StanceMapRule&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("mapIds", &StanceMapRule::mapIds), schema::field("permission", &StanceMapRule::permission));
    }
};

struct CombatStanceDefinition {
    static constexpr int kDefaultArmTicks = 200;
    static constexpr int kDefaultDisarmTicks = 2400;
    static constexpr int kDefaultSwitchTicks = 100;
    static constexpr int kMaxTicks = 1'728'000;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.CombatStanceDefinition"; }
    StancePermission defaultPermission = StancePermission::NONE;
    std::vector<StanceMapRule> maps;
    entity::Stance defaultStance = entity::Stance::PVE;
    int armTicks = kDefaultArmTicks;
    int disarmTicks = kDefaultDisarmTicks;
    int switchTicks = kDefaultSwitchTicks;
    StancePermission permissionOn(int mapId) const noexcept;
    bool operator==(const CombatStanceDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("defaultPermission", &CombatStanceDefinition::defaultPermission),
            schema::field("maps", &CombatStanceDefinition::maps),
            schema::field("defaultStance", &CombatStanceDefinition::defaultStance),
            schema::field("armTicks", &CombatStanceDefinition::armTicks),
            schema::field("disarmTicks", &CombatStanceDefinition::disarmTicks),
            schema::field("switchTicks", &CombatStanceDefinition::switchTicks)
        );
    }
};

struct NpcStop {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.NpcStop"; }
    std::string at;
    int mapId = 0;
    int x = 0;
    int y = 0;
    std::optional<spatial::Direction> facing = std::nullopt;
    int minuteOfDay() const noexcept;
    static int minuteAt(int timeOfDayPermille) noexcept;
    bool operator==(const NpcStop&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("at", &NpcStop::at),
            schema::field("mapId", &NpcStop::mapId),
            schema::field("x", &NpcStop::x),
            schema::field("y", &NpcStop::y),
            schema::field("facing", &NpcStop::facing)
        );
    }
};

struct NpcRoutine {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.NpcRoutine"; }
    int npcId = 0;
    std::vector<NpcStop> stops;
    std::vector<std::string> seasons;
    std::vector<int> weekdays;
    std::string requiresFlag;
    bool appliesOn(const ClockTime& time) const;
    std::optional<NpcStop> stopAt(int minuteOfDay) const;
    static int weekdayOf(const ClockTime& time) noexcept;
    bool operator==(const NpcRoutine&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("npcId", &NpcRoutine::npcId),
            schema::field("stops", &NpcRoutine::stops),
            schema::field("seasons", &NpcRoutine::seasons),
            schema::field("weekdays", &NpcRoutine::weekdays),
            schema::field("requiresFlag", &NpcRoutine::requiresFlag)
        );
    }
};

struct NpcSchedulesDefinition {
    static constexpr int kMaxRoutines = 256;
    static constexpr int kMaxStops = 32;
    static constexpr int kMaxStuckTicks = 72'000;
    static constexpr int kMaxPathNodes = 65'536;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.NpcSchedulesDefinition"; }
    std::vector<NpcRoutine> routines;
    int stuckTicks = 100;
    int maxPathNodes = 4096;
    std::set<int> npcIds() const;
    const NpcRoutine* routineFor(int npcId, const ClockTime& time, const std::function<bool(std::string_view)>& isFlagSet = {}) const;
    bool operator==(const NpcSchedulesDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("routines", &NpcSchedulesDefinition::routines),
            schema::field("stuckTicks", &NpcSchedulesDefinition::stuckTicks),
            schema::field("maxPathNodes", &NpcSchedulesDefinition::maxPathNodes)
        );
    }
};

enum class GiftTaste { LOVED, LIKED, NEUTRAL, DISLIKED, HATED };

struct GiftTastePoints {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.GiftTastePoints"; }
    int loved = 80;
    int liked = 45;
    int neutral = 20;
    int disliked = -20;
    int hated = -40;
    int of(GiftTaste taste) const noexcept;
    bool operator==(const GiftTastePoints&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("loved", &GiftTastePoints::loved),
            schema::field("liked", &GiftTastePoints::liked),
            schema::field("neutral", &GiftTastePoints::neutral),
            schema::field("disliked", &GiftTastePoints::disliked),
            schema::field("hated", &GiftTastePoints::hated)
        );
    }
};

struct VillagerDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.VillagerDefinition"; }
    int npcId = 0;
    std::vector<int> loved;
    std::vector<int> liked;
    std::vector<int> disliked;
    std::vector<int> hated;
    GiftTaste otherwise = GiftTaste::NEUTRAL;
    std::string birthdaySeason;
    int birthdayDay = 0;
    GiftTaste tasteOf(int itemId) const noexcept;
    bool isBirthday(const ClockTime* time) const noexcept;
    bool operator==(const VillagerDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("npcId", &VillagerDefinition::npcId),
            schema::field("loved", &VillagerDefinition::loved),
            schema::field("liked", &VillagerDefinition::liked),
            schema::field("disliked", &VillagerDefinition::disliked),
            schema::field("hated", &VillagerDefinition::hated),
            schema::field("otherwise", &VillagerDefinition::otherwise),
            schema::field("birthdaySeason", &VillagerDefinition::birthdaySeason),
            schema::field("birthdayDay", &VillagerDefinition::birthdayDay)
        );
    }
};

struct RelationshipsDefinition {
    static constexpr int kMaxVillagers = 256;
    static constexpr int kMaxPointsPerHeart = 100'000;
    static constexpr int kMaxHearts = 100;
    static constexpr int kMaxGifts = 100;
    static constexpr int kMaxTastePoints = 100'000;
    static constexpr int kMaxBirthdayPercent = 10'000;
    static constexpr int kMaxTasteItems = 512;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.RelationshipsDefinition"; }
    std::vector<VillagerDefinition> villagers;
    int pointsPerHeart = 250;
    int maxHearts = 10;
    int talkPoints = 20;
    int giftsPerDay = 1;
    int giftsPerWeek = 2;
    GiftTastePoints tastePoints;
    int birthdayPercent = 800;
    const VillagerDefinition* villager(int npcId) const noexcept;
    int maxPoints() const noexcept { return pointsPerHeart * maxHearts; }
    int heartsFor(int points) const noexcept;
    bool operator==(const RelationshipsDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("villagers", &RelationshipsDefinition::villagers),
            schema::field("pointsPerHeart", &RelationshipsDefinition::pointsPerHeart),
            schema::field("maxHearts", &RelationshipsDefinition::maxHearts),
            schema::field("talkPoints", &RelationshipsDefinition::talkPoints),
            schema::field("giftsPerDay", &RelationshipsDefinition::giftsPerDay),
            schema::field("giftsPerWeek", &RelationshipsDefinition::giftsPerWeek),
            schema::field("tastePoints", &RelationshipsDefinition::tastePoints),
            schema::field("birthdayPercent", &RelationshipsDefinition::birthdayPercent)
        );
    }
};

} // namespace morgana::domain::game

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::game::StancePermission> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.game.StancePermission"; }
    struct Entry { const char* name; morgana::domain::game::StancePermission value; };
    static constexpr std::array<Entry, 3> entries() noexcept {
        using P = morgana::domain::game::StancePermission;
        return {{{"NONE", P::NONE}, {"OPTIONAL", P::OPTIONAL}, {"FORCED", P::FORCED}}};
    }
};

template <>
struct EnumTraits<morgana::domain::game::GiftTaste> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.game.GiftTaste"; }
    struct Entry { const char* name; morgana::domain::game::GiftTaste value; };
    static constexpr std::array<Entry, 5> entries() noexcept {
        using T = morgana::domain::game::GiftTaste;
        return {{{"LOVED", T::LOVED}, {"LIKED", T::LIKED}, {"NEUTRAL", T::NEUTRAL}, {"DISLIKED", T::DISLIKED}, {"HATED", T::HATED}}};
    }
};

} // namespace morgana::domain::schema
