#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/game/GameDefinitionCore.hpp"
#include "morgana/domain/item/GearRules.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"
#include "morgana/domain/map/WorldLayoutAndTownGates.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace morgana::domain::game {

struct EngineApiVersion {
    static constexpr int kCurrent = 1;
    static bool isCompatible(std::string_view versionString) noexcept;
};

struct ClassPassive {
    static constexpr int kMinPercent = -90;
    static constexpr int kMaxPercent = 500;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.ClassPassive"; }

    std::map<std::string, int> vitalMaxPercent;
    int damagePercent = 0;
    int armorPercent = 0;
    int healingPercent = 0;
    int moveSpeedPercent = 0;

    static int scale(int value, int percent) noexcept;
    static const ClassPassive& none() noexcept;

    bool operator==(const ClassPassive&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("vitalMaxPercent", &ClassPassive::vitalMaxPercent),
            schema::field("damagePercent", &ClassPassive::damagePercent),
            schema::field("armorPercent", &ClassPassive::armorPercent),
            schema::field("healingPercent", &ClassPassive::healingPercent),
            schema::field("moveSpeedPercent", &ClassPassive::moveSpeedPercent)
        );
    }
};

struct MasteryCurve {
    static int toNext(int perLevel, double exponent, int level) noexcept;
    static int bonusPermille(int level, int percentPerLevel, int softCapLevel, int tailPermillePerLevel) noexcept;
};

struct GameplayTuning {
    static constexpr int kDefaultHarvestCooldownTicks = 10;
    static constexpr int kDefaultShopRangeTiles = 6;
    static constexpr int kDefaultPickupRangeTiles = 2;
    static constexpr int kDefaultMaxGuildMembers = 50;
    static constexpr int kDefaultActionTargetRadiusPixels = 12;
    static constexpr int kDefaultGatherSweetSpotTicks = 6;
    static constexpr int kDefaultGatherSweetSpotPowerBonus = 1;
    static constexpr int kDefaultGatherSweetSpotXpPercent = 150;
    static constexpr int kDefaultActionComboGraceTicks = 20;
    static constexpr int kDefaultMaxFriends = 100;
    static constexpr int kDefaultMaxIgnored = 100;
    static constexpr int kDefaultMaxMailboxSize = 50;
    static constexpr int kMaxHarvestCooldownTicks = 1200;
    static constexpr int kMaxRangeTiles = 50;
    static constexpr int kMaxDamage = 100'000;
    static constexpr int kMaxPlusPercent = 100;
    static constexpr int kMaxGuildMembers = 1000;
    static constexpr int kMaxPartySize = 1000;
    static constexpr int kMaxTargetRadiusPixels = 200;
    static constexpr int kMaxGatherSweetSpotTicks = 120;
    static constexpr int kMaxGatherSweetSpotPowerBonus = 100;
    static constexpr int kMaxGatherSweetSpotXpPercent = 500;
    static constexpr int kMaxActionComboGraceTicks = 60;
    static constexpr int kMaxFriendsLimit = 1000;
    static constexpr int kMaxIgnoredLimit = 1000;
    static constexpr int kMaxMailboxSizeLimit = 500;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.GameplayTuning"; }

    int harvestCooldownTicks = kDefaultHarvestCooldownTicks;
    int shopRangeTiles = kDefaultShopRangeTiles;
    int pickupRangeTiles = kDefaultPickupRangeTiles;
    int unarmedDamage = item::GearRules::kDefaultUnarmedDamage;
    int plusWeaponDamage = item::GearRules::kDefaultPlusWeaponDamage;
    int plusArmorDefense = item::GearRules::kDefaultPlusArmorDefense;
    int plusRingHp = item::GearRules::kDefaultPlusRingHp;
    int plusPercentPerLevel = 0;
    int plusMinPerLevel = 0;
    bool plusAllStats = false;
    bool shieldStatusBlocksPercent = false;
    int maxGuildMembers = kDefaultMaxGuildMembers;
    int maxPartySize = 0;
    int actionTargetRadiusPixels = kDefaultActionTargetRadiusPixels;
    int healthOrbChancePercent = 0;
    int healthOrbHealPercent = 12;
    int healthOrbLifeTicks = 600;
    int gatherSweetSpotTicks = kDefaultGatherSweetSpotTicks;
    int gatherSweetSpotPowerBonus = kDefaultGatherSweetSpotPowerBonus;
    int gatherSweetSpotXpPercent = kDefaultGatherSweetSpotXpPercent;
    int actionComboGraceTicks = kDefaultActionComboGraceTicks;
    int maxFriends = kDefaultMaxFriends;
    int maxIgnored = kDefaultMaxIgnored;
    int maxMailboxSize = kDefaultMaxMailboxSize;

    bool operator==(const GameplayTuning&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("harvestCooldownTicks", &GameplayTuning::harvestCooldownTicks),
            schema::field("shopRangeTiles", &GameplayTuning::shopRangeTiles),
            schema::field("pickupRangeTiles", &GameplayTuning::pickupRangeTiles),
            schema::field("unarmedDamage", &GameplayTuning::unarmedDamage),
            schema::field("plusWeaponDamage", &GameplayTuning::plusWeaponDamage),
            schema::field("plusArmorDefense", &GameplayTuning::plusArmorDefense),
            schema::field("plusRingHp", &GameplayTuning::plusRingHp),
            schema::field("plusPercentPerLevel", &GameplayTuning::plusPercentPerLevel),
            schema::field("plusMinPerLevel", &GameplayTuning::plusMinPerLevel),
            schema::field("plusAllStats", &GameplayTuning::plusAllStats),
            schema::field("shieldStatusBlocksPercent", &GameplayTuning::shieldStatusBlocksPercent),
            schema::field("maxGuildMembers", &GameplayTuning::maxGuildMembers),
            schema::field("maxPartySize", &GameplayTuning::maxPartySize),
            schema::field("actionTargetRadiusPixels", &GameplayTuning::actionTargetRadiusPixels),
            schema::field("healthOrbChancePercent", &GameplayTuning::healthOrbChancePercent),
            schema::field("healthOrbHealPercent", &GameplayTuning::healthOrbHealPercent),
            schema::field("healthOrbLifeTicks", &GameplayTuning::healthOrbLifeTicks),
            schema::field("gatherSweetSpotTicks", &GameplayTuning::gatherSweetSpotTicks),
            schema::field("gatherSweetSpotPowerBonus", &GameplayTuning::gatherSweetSpotPowerBonus),
            schema::field("gatherSweetSpotXpPercent", &GameplayTuning::gatherSweetSpotXpPercent),
            schema::field("actionComboGraceTicks", &GameplayTuning::actionComboGraceTicks),
            schema::field("maxFriends", &GameplayTuning::maxFriends),
            schema::field("maxIgnored", &GameplayTuning::maxIgnored),
            schema::field("maxMailboxSize", &GameplayTuning::maxMailboxSize)
        );
    }
};

struct DualWieldDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.DualWieldDefinition"; }
    bool enabled = true;
    std::set<int> classIds;
    int strikeChancePercent = 65;
    int damagePercent = 80;
    bool allows(int classId) const noexcept { return enabled && (classIds.empty() || classIds.contains(classId)); }
    bool operator==(const DualWieldDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &DualWieldDefinition::enabled),
            schema::field("classIds", &DualWieldDefinition::classIds),
            schema::field("strikeChancePercent", &DualWieldDefinition::strikeChancePercent),
            schema::field("damagePercent", &DualWieldDefinition::damagePercent)
        );
    }
};

struct DurabilityDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.DurabilityDefinition"; }
    bool enabled = true;
    int weaponWearChancePercent = 10;
    int armorWearChancePercent = 10;
    int wearPerHit = 1;
    int repairPricePercent = 20;
    int brokenStatPercent = 0;
    int repairCost(int itemPrice, int missing) const noexcept;
    bool operator==(const DurabilityDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &DurabilityDefinition::enabled),
            schema::field("weaponWearChancePercent", &DurabilityDefinition::weaponWearChancePercent),
            schema::field("armorWearChancePercent", &DurabilityDefinition::armorWearChancePercent),
            schema::field("wearPerHit", &DurabilityDefinition::wearPerHit),
            schema::field("repairPricePercent", &DurabilityDefinition::repairPricePercent),
            schema::field("brokenStatPercent", &DurabilityDefinition::brokenStatPercent)
        );
    }
};

struct EquipmentSlotDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.EquipmentSlotDefinition"; }
    std::string id;
    std::string name;
    static const std::vector<EquipmentSlotDefinition>& classic();
    bool operator==(const EquipmentSlotDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("id", &EquipmentSlotDefinition::id), schema::field("name", &EquipmentSlotDefinition::name));
    }
};

struct GhostDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.GhostDefinition"; }
    bool enabled = true;
    int autoReleaseTicks = 1200;
    int deathWearPoints = 0;
    int selfReviveAfterTicks = 0;
    int selfRevivePercent = 30;
    bool wipeEndsRun = false;
    bool operator==(const GhostDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &GhostDefinition::enabled),
            schema::field("autoReleaseTicks", &GhostDefinition::autoReleaseTicks),
            schema::field("deathWearPoints", &GhostDefinition::deathWearPoints),
            schema::field("selfReviveAfterTicks", &GhostDefinition::selfReviveAfterTicks),
            schema::field("selfRevivePercent", &GhostDefinition::selfRevivePercent),
            schema::field("wipeEndsRun", &GhostDefinition::wipeEndsRun)
        );
    }
};

struct RestedDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.RestedDefinition"; }
    bool enabled = true;
    int poolPercentPerOfflineHour = 10;
    int poolCapPercent = 150;
    int bonusPercent = 100;
    int catchUpBelowLevel = 0;
    int catchUpPercent = 0;
    bool operator==(const RestedDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &RestedDefinition::enabled),
            schema::field("poolPercentPerOfflineHour", &RestedDefinition::poolPercentPerOfflineHour),
            schema::field("poolCapPercent", &RestedDefinition::poolCapPercent),
            schema::field("bonusPercent", &RestedDefinition::bonusPercent),
            schema::field("catchUpBelowLevel", &RestedDefinition::catchUpBelowLevel),
            schema::field("catchUpPercent", &RestedDefinition::catchUpPercent)
        );
    }
};

struct XpGaugeDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.XpGaugeDefinition"; }
    bool enabled = true;
    std::string vitalId = "xp_gauge";
    int gainPerKill = 5;
    bool operator==(const XpGaugeDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &XpGaugeDefinition::enabled),
            schema::field("vitalId", &XpGaugeDefinition::vitalId),
            schema::field("gainPerKill", &XpGaugeDefinition::gainPerKill)
        );
    }
};

struct TurnRulesDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.TurnRulesDefinition"; }
    bool enabled = false;
    int turnDurationTicks = 200;
    std::vector<std::string> phases = {"player", "enemy"};
    bool blockActionsOffTurn = true;
    bool autoAdvance = false;
    bool operator==(const TurnRulesDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &TurnRulesDefinition::enabled),
            schema::field("turnDurationTicks", &TurnRulesDefinition::turnDurationTicks),
            schema::field("phases", &TurnRulesDefinition::phases),
            schema::field("blockActionsOffTurn", &TurnRulesDefinition::blockActionsOffTurn),
            schema::field("autoAdvance", &TurnRulesDefinition::autoAdvance)
        );
    }
};

struct TileHighlight {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.TileHighlight"; }
    int x = 0;
    int y = 0;
    std::string colorHex = "#38bdf8";
    float alpha = 0.35f;
    std::string label;
    bool operator==(const TileHighlight&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("x", &TileHighlight::x),
            schema::field("y", &TileHighlight::y),
            schema::field("colorHex", &TileHighlight::colorHex),
            schema::field("alpha", &TileHighlight::alpha),
            schema::field("label", &TileHighlight::label)
        );
    }
};

struct TurnState {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.TurnState"; }
    int mapId = 0;
    int round = 1;
    int phaseIndex = 0;
    std::string phase = "player";
    std::string activeParticipantId;
    std::vector<std::string> participants;
    int ticksRemaining = 0;
    bool operator==(const TurnState&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &TurnState::mapId),
            schema::field("round", &TurnState::round),
            schema::field("phaseIndex", &TurnState::phaseIndex),
            schema::field("phase", &TurnState::phase),
            schema::field("activeParticipantId", &TurnState::activeParticipantId),
            schema::field("participants", &TurnState::participants),
            schema::field("ticksRemaining", &TurnState::ticksRemaining)
        );
    }
};

struct SwarmRulesDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.SwarmRulesDefinition"; }
    bool enabled = false;
    int maxEntitiesPerMap = 512;
    int contactDamageCooldownTicks = 10;
    float separationRadiusTiles = 0.6f;
    float defaultSpeedTilesPerSec = 3.0f;
    bool operator==(const SwarmRulesDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &SwarmRulesDefinition::enabled),
            schema::field("maxEntitiesPerMap", &SwarmRulesDefinition::maxEntitiesPerMap),
            schema::field("contactDamageCooldownTicks", &SwarmRulesDefinition::contactDamageCooldownTicks),
            schema::field("separationRadiusTiles", &SwarmRulesDefinition::separationRadiusTiles),
            schema::field("defaultSpeedTilesPerSec", &SwarmRulesDefinition::defaultSpeedTilesPerSec)
        );
    }
};

enum class PhysicsMode { TOP_DOWN, SIDE_VIEW, BELT_Z };

struct PhysicsDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.PhysicsDefinition"; }
    PhysicsMode mode = PhysicsMode::TOP_DOWN;
    float gravityPxPerSec2 = 980.0f;
    float maxFallSpeedPxPerSec = 520.0f;
    float jumpVelocityPxPerSec = 340.0f;
    float maxRunSpeedPxPerSec = 180.0f;
    float groundAccelPxPerSec2 = 1600.0f;
    float airAccelPxPerSec2 = 900.0f;
    float groundFrictionPxPerSec2 = 1800.0f;
    int coyoteTicks = 3;
    int jumpBufferTicks = 3;
    int maxAirJumps = 0;
    float ladderSpeedPxPerSec = 120.0f;
    int bouncePercent = 0;
    bool operator==(const PhysicsDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mode", &PhysicsDefinition::mode),
            schema::field("gravityPxPerSec2", &PhysicsDefinition::gravityPxPerSec2),
            schema::field("maxFallSpeedPxPerSec", &PhysicsDefinition::maxFallSpeedPxPerSec),
            schema::field("jumpVelocityPxPerSec", &PhysicsDefinition::jumpVelocityPxPerSec),
            schema::field("maxRunSpeedPxPerSec", &PhysicsDefinition::maxRunSpeedPxPerSec),
            schema::field("groundAccelPxPerSec2", &PhysicsDefinition::groundAccelPxPerSec2),
            schema::field("airAccelPxPerSec2", &PhysicsDefinition::airAccelPxPerSec2),
            schema::field("groundFrictionPxPerSec2", &PhysicsDefinition::groundFrictionPxPerSec2),
            schema::field("coyoteTicks", &PhysicsDefinition::coyoteTicks),
            schema::field("jumpBufferTicks", &PhysicsDefinition::jumpBufferTicks),
            schema::field("maxAirJumps", &PhysicsDefinition::maxAirJumps),
            schema::field("ladderSpeedPxPerSec", &PhysicsDefinition::ladderSpeedPxPerSec),
            schema::field("bouncePercent", &PhysicsDefinition::bouncePercent)
        );
    }
};

struct PopulationScalingDefinition {
    static constexpr int kDefaultPlayersForFull = 10;
    static constexpr int kDefaultFloorPercent = 25;
    static constexpr int kMaxPlayersForFull = 1000;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.PopulationScalingDefinition"; }
    int playersForFull = kDefaultPlayersForFull;
    int floorPercent = kDefaultFloorPercent;
    bool scaleMonsters = true;
    bool scaleResources = true;
    std::vector<int> exemptMapIds;
    std::vector<int> exemptNpcIds;
    int densityPercent(int players) const noexcept;
    bool operator==(const PopulationScalingDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("playersForFull", &PopulationScalingDefinition::playersForFull),
            schema::field("floorPercent", &PopulationScalingDefinition::floorPercent),
            schema::field("scaleMonsters", &PopulationScalingDefinition::scaleMonsters),
            schema::field("scaleResources", &PopulationScalingDefinition::scaleResources),
            schema::field("exemptMapIds", &PopulationScalingDefinition::exemptMapIds),
            schema::field("exemptNpcIds", &PopulationScalingDefinition::exemptNpcIds)
        );
    }
};

struct SimulationDefinition {
    static constexpr int kDefaultTickRateHz = 20;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.SimulationDefinition"; }
    int tickRateHz = kDefaultTickRateHz;
    static bool isValidTickRate(int hz) noexcept { return hz == 20 || hz == 30 || hz == 60; }
    bool operator==(const SimulationDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("tickRateHz", &SimulationDefinition::tickRateHz));
    }
};

struct GuildBankUpgrade {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.GuildBankUpgrade"; }
    int cost = 0;
    int extraSlots = 0;
    bool operator==(const GuildBankUpgrade&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("cost", &GuildBankUpgrade::cost), schema::field("extraSlots", &GuildBankUpgrade::extraSlots));
    }
};

struct GuildBankDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.GuildBankDefinition"; }
    bool enabled = true;
    std::string defaultWithdrawRank = "Officer";
    int logEntries = 40;
    int reachTiles = 4;
    int tabSlots = 24;
    std::map<std::string, int> withdrawLimits;
    int64_t limitDayTicks = 1'728'000;
    int currencyItemId = 1;
    std::vector<GuildBankUpgrade> upgrades;
    bool operator==(const GuildBankDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &GuildBankDefinition::enabled),
            schema::field("defaultWithdrawRank", &GuildBankDefinition::defaultWithdrawRank),
            schema::field("logEntries", &GuildBankDefinition::logEntries),
            schema::field("reachTiles", &GuildBankDefinition::reachTiles),
            schema::field("tabSlots", &GuildBankDefinition::tabSlots),
            schema::field("withdrawLimits", &GuildBankDefinition::withdrawLimits),
            schema::field("limitDayTicks", &GuildBankDefinition::limitDayTicks),
            schema::field("currencyItemId", &GuildBankDefinition::currencyItemId),
            schema::field("upgrades", &GuildBankDefinition::upgrades)
        );
    }
};

struct GuildLevelDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.GuildLevelDefinition"; }
    int64_t points = 0;
    std::string name;
    int xpPercent = 0;
    int masteryPercent = 0;
    bool operator==(const GuildLevelDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("points", &GuildLevelDefinition::points),
            schema::field("name", &GuildLevelDefinition::name),
            schema::field("xpPercent", &GuildLevelDefinition::xpPercent),
            schema::field("masteryPercent", &GuildLevelDefinition::masteryPercent)
        );
    }
};

struct GuildDonationsDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.GuildDonationsDefinition"; }
    bool enabled = true;
    std::map<int, int> itemPoints;
    int materialPricePercent = 0;
    std::set<int> excludedItemIds;
    int rewardItemId = 0;
    int pointsPerReward = 0;
    std::vector<GuildLevelDefinition> levels;
    int leaderboardSize = 5;
    int pointsFor(const item::ItemDefinition& item) const;
    int levelFor(int64_t points) const noexcept;
    const GuildLevelDefinition* level(int levelNumber) const noexcept;
    bool operator==(const GuildDonationsDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &GuildDonationsDefinition::enabled),
            schema::field("itemPoints", &GuildDonationsDefinition::itemPoints),
            schema::field("materialPricePercent", &GuildDonationsDefinition::materialPricePercent),
            schema::field("excludedItemIds", &GuildDonationsDefinition::excludedItemIds),
            schema::field("rewardItemId", &GuildDonationsDefinition::rewardItemId),
            schema::field("pointsPerReward", &GuildDonationsDefinition::pointsPerReward),
            schema::field("levels", &GuildDonationsDefinition::levels),
            schema::field("leaderboardSize", &GuildDonationsDefinition::leaderboardSize)
        );
    }
};

struct TownGateDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.TownGateDefinition"; }
    bool enabled = true;
    std::vector<map::TownGateTown> towns;
    std::set<int> disabledMapIds;
    bool leaveReturnPortal = false;
    bool operator==(const TownGateDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &TownGateDefinition::enabled),
            schema::field("towns", &TownGateDefinition::towns),
            schema::field("disabledMapIds", &TownGateDefinition::disabledMapIds),
            schema::field("leaveReturnPortal", &TownGateDefinition::leaveReturnPortal)
        );
    }
};

struct SprintDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.SprintDefinition"; }
    bool enabled = true;
    int speedPercent = 150;
    std::string staminaVitalId = "stamina";
    int stepsPerStamina = 2;
    bool operator==(const SprintDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &SprintDefinition::enabled),
            schema::field("speedPercent", &SprintDefinition::speedPercent),
            schema::field("staminaVitalId", &SprintDefinition::staminaVitalId),
            schema::field("stepsPerStamina", &SprintDefinition::stepsPerStamina)
        );
    }
};

struct JumpDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.JumpDefinition"; }
    bool enabled = true;
    int maxRangeTiles = 8;
    int staminaCost = 15;
    std::string staminaVitalId = "stamina";
    int cooldownTicks = 12;
    std::set<int> disabledMapIds;
    bool operator==(const JumpDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &JumpDefinition::enabled),
            schema::field("maxRangeTiles", &JumpDefinition::maxRangeTiles),
            schema::field("staminaCost", &JumpDefinition::staminaCost),
            schema::field("staminaVitalId", &JumpDefinition::staminaVitalId),
            schema::field("cooldownTicks", &JumpDefinition::cooldownTicks),
            schema::field("disabledMapIds", &JumpDefinition::disabledMapIds)
        );
    }
};

struct WeaponTypeDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.WeaponTypeDefinition"; }
    std::string id;
    std::string name;
    bool operator==(const WeaponTypeDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("id", &WeaponTypeDefinition::id), schema::field("name", &WeaponTypeDefinition::name));
    }
};

struct WeaponProficiencyConfig {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.WeaponProficiencyConfig"; }
    bool enabled = true;
    int maxLevel = 20;
    int hitsPerLevel = 25;
    double levelCurveExponent = 1.0;
    int damageBonusPercentPerLevel = 5;
    int softCapLevel = 0;
    int tailDamagePermillePerLevel = 0;
    std::vector<WeaponTypeDefinition> weaponTypes;
    std::string progressMode = "HITS";
    int trainingProgressPerHit = 100;
    bool isDamageMode() const noexcept;
    int toNext(int level) const noexcept { return MasteryCurve::toNext(hitsPerLevel, levelCurveExponent, level); }
    int bonusPermille(int level) const noexcept { return MasteryCurve::bonusPermille(level, damageBonusPercentPerLevel, softCapLevel, tailDamagePermillePerLevel); }
    bool operator==(const WeaponProficiencyConfig&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &WeaponProficiencyConfig::enabled),
            schema::field("maxLevel", &WeaponProficiencyConfig::maxLevel),
            schema::field("hitsPerLevel", &WeaponProficiencyConfig::hitsPerLevel),
            schema::field("levelCurveExponent", &WeaponProficiencyConfig::levelCurveExponent),
            schema::field("damageBonusPercentPerLevel", &WeaponProficiencyConfig::damageBonusPercentPerLevel),
            schema::field("softCapLevel", &WeaponProficiencyConfig::softCapLevel),
            schema::field("tailDamagePermillePerLevel", &WeaponProficiencyConfig::tailDamagePermillePerLevel),
            schema::field("weaponTypes", &WeaponProficiencyConfig::weaponTypes),
            schema::field("progressMode", &WeaponProficiencyConfig::progressMode),
            schema::field("trainingProgressPerHit", &WeaponProficiencyConfig::trainingProgressPerHit)
        );
    }
};

struct FullAttributeDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.AttributeDefinition"; }
    std::string id;
    std::string name;
    std::string shortName;
    int base = 0;
    int floor = 0;
    std::optional<int> cap = std::nullopt;
    bool allocatable = false;
    std::string description;
    int effectiveCap() const noexcept { return cap.value_or(1'000'000); }
    bool operator==(const FullAttributeDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &FullAttributeDefinition::id),
            schema::field("name", &FullAttributeDefinition::name),
            schema::field("short", &FullAttributeDefinition::shortName),
            schema::field("base", &FullAttributeDefinition::base),
            schema::field("floor", &FullAttributeDefinition::floor),
            schema::field("cap", &FullAttributeDefinition::cap),
            schema::field("allocatable", &FullAttributeDefinition::allocatable),
            schema::field("description", &FullAttributeDefinition::description)
        );
    }
};

struct EnemyVariantDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.EnemyVariantDefinition"; }
    std::string id;
    std::string label;
    int spawnBasisPoints = 0;
    bool forceAggro = false;
    int hpPercent = 100;
    int attackPercent = 100;
    int moveSpeedPercent = 100;
    int xpPercent = 100;
    int dropRatePercent = 100;
    int bonusDropRolls = 0;
    int levelBonus = 1;
    std::string colorHex = "FBBF24";
    int effectiveLevel(int baseLevel) const noexcept { return baseLevel + std::max(1, levelBonus); }
    bool operator==(const EnemyVariantDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &EnemyVariantDefinition::id),
            schema::field("label", &EnemyVariantDefinition::label),
            schema::field("spawnBasisPoints", &EnemyVariantDefinition::spawnBasisPoints),
            schema::field("forceAggro", &EnemyVariantDefinition::forceAggro),
            schema::field("hpPercent", &EnemyVariantDefinition::hpPercent),
            schema::field("attackPercent", &EnemyVariantDefinition::attackPercent),
            schema::field("moveSpeedPercent", &EnemyVariantDefinition::moveSpeedPercent),
            schema::field("xpPercent", &EnemyVariantDefinition::xpPercent),
            schema::field("dropRatePercent", &EnemyVariantDefinition::dropRatePercent),
            schema::field("bonusDropRolls", &EnemyVariantDefinition::bonusDropRolls),
            schema::field("levelBonus", &EnemyVariantDefinition::levelBonus),
            schema::field("colorHex", &EnemyVariantDefinition::colorHex)
        );
    }
};

struct PkRulesDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.PkRulesDefinition"; }
    int pointsPerKill = 10;
    int redNameThreshold = 30;
    int blackNameThreshold = 100;
    int decayIntervalTicks = 600;
    int redEquipDropChanceBp = 1500;
    int blackEquipDropChanceBp = 5000;
    int jailMapId = 0;
    int jailX = 18;
    int jailY = 15;
    bool operator==(const PkRulesDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("pointsPerKill", &PkRulesDefinition::pointsPerKill),
            schema::field("redNameThreshold", &PkRulesDefinition::redNameThreshold),
            schema::field("blackNameThreshold", &PkRulesDefinition::blackNameThreshold),
            schema::field("decayIntervalTicks", &PkRulesDefinition::decayIntervalTicks),
            schema::field("redEquipDropChanceBp", &PkRulesDefinition::redEquipDropChanceBp),
            schema::field("blackEquipDropChanceBp", &PkRulesDefinition::blackEquipDropChanceBp),
            schema::field("jailMapId", &PkRulesDefinition::jailMapId),
            schema::field("jailX", &PkRulesDefinition::jailX),
            schema::field("jailY", &PkRulesDefinition::jailY)
        );
    }
};

struct NpcCombatDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.NpcCombatDefinition"; }
    int maxAttackersPerTarget = 0;
    int firstStrikeDelayTicks = 0;
    int spellWindUpTicks = 0;
    bool casterKeepsDistance = false;
    int threatSwitchPercent = 0;
    int tauntThreatPercent = 120;
    int healThreatPercent = 50;
    bool pathfinding = false;
    int pathfindMaxNodes = 256;
    int pathfindRepathTicks = 8;
    bool requireLineOfSightAggro = false;
    bool operator==(const NpcCombatDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("maxAttackersPerTarget", &NpcCombatDefinition::maxAttackersPerTarget),
            schema::field("firstStrikeDelayTicks", &NpcCombatDefinition::firstStrikeDelayTicks),
            schema::field("spellWindUpTicks", &NpcCombatDefinition::spellWindUpTicks),
            schema::field("casterKeepsDistance", &NpcCombatDefinition::casterKeepsDistance),
            schema::field("threatSwitchPercent", &NpcCombatDefinition::threatSwitchPercent),
            schema::field("tauntThreatPercent", &NpcCombatDefinition::tauntThreatPercent),
            schema::field("healThreatPercent", &NpcCombatDefinition::healThreatPercent),
            schema::field("pathfinding", &NpcCombatDefinition::pathfinding),
            schema::field("pathfindMaxNodes", &NpcCombatDefinition::pathfindMaxNodes),
            schema::field("pathfindRepathTicks", &NpcCombatDefinition::pathfindRepathTicks),
            schema::field("requireLineOfSightAggro", &NpcCombatDefinition::requireLineOfSightAggro)
        );
    }
};

struct FullCombatDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.CombatDefinition"; }
    std::string melee = "1";
    std::string ranged = "1";
    std::string spell = "1";
    std::string critChanceBp = "0";
    std::string dodgeChanceBp = "0";
    std::string damageTaken = "damage";
    std::string module = "realtime";
    int defaultAttackSpeedTicks = 12;
    int defaultNpcRespawnTicks = 100;
    int lootOwnerProtectionTicks = 600;
    int groundItemDespawnTicks = 2400;
    int partyXpBonusPercent = 20;
    bool levelOffsetXpScaling = false;
    bool levelGapDamageScaling = false;
    bool projectilesUseTargetDefence = false;
    bool areaSkillsHitPlayers = false;
    int pvpDamagePercent = 100;
    std::vector<EnemyVariantDefinition> enemyVariants;
    std::optional<PkRulesDefinition> pk = std::nullopt;
    NpcCombatDefinition npcs;
    bool operator==(const FullCombatDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("melee", &FullCombatDefinition::melee),
            schema::field("ranged", &FullCombatDefinition::ranged),
            schema::field("spell", &FullCombatDefinition::spell),
            schema::field("critChanceBp", &FullCombatDefinition::critChanceBp),
            schema::field("dodgeChanceBp", &FullCombatDefinition::dodgeChanceBp),
            schema::field("damageTaken", &FullCombatDefinition::damageTaken),
            schema::field("module", &FullCombatDefinition::module),
            schema::field("defaultAttackSpeedTicks", &FullCombatDefinition::defaultAttackSpeedTicks),
            schema::field("defaultNpcRespawnTicks", &FullCombatDefinition::defaultNpcRespawnTicks),
            schema::field("lootOwnerProtectionTicks", &FullCombatDefinition::lootOwnerProtectionTicks),
            schema::field("groundItemDespawnTicks", &FullCombatDefinition::groundItemDespawnTicks),
            schema::field("partyXpBonusPercent", &FullCombatDefinition::partyXpBonusPercent),
            schema::field("levelOffsetXpScaling", &FullCombatDefinition::levelOffsetXpScaling),
            schema::field("levelGapDamageScaling", &FullCombatDefinition::levelGapDamageScaling),
            schema::field("projectilesUseTargetDefence", &FullCombatDefinition::projectilesUseTargetDefence),
            schema::field("areaSkillsHitPlayers", &FullCombatDefinition::areaSkillsHitPlayers),
            schema::field("pvpDamagePercent", &FullCombatDefinition::pvpDamagePercent),
            schema::field("enemyVariants", &FullCombatDefinition::enemyVariants),
            schema::field("pk", &FullCombatDefinition::pk),
            schema::field("npcs", &FullCombatDefinition::npcs)
        );
    }
};

} // namespace morgana::domain::game

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::game::PhysicsMode> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.game.PhysicsMode"; }
    struct Entry { const char* name; morgana::domain::game::PhysicsMode value; };
    static constexpr std::array<Entry, 3> entries() noexcept {
        using P = morgana::domain::game::PhysicsMode;
        return {{{"TOP_DOWN", P::TOP_DOWN}, {"SIDE_VIEW", P::SIDE_VIEW}, {"BELT_Z", P::BELT_Z}}};
    }
};

} // namespace morgana::domain::schema
