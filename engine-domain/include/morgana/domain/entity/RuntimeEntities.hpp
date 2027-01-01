#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/access/AccessLevel.hpp"
#include "morgana/domain/content/ActionCombatModels.hpp"
#include "morgana/domain/entity/CharacterSubStates.hpp"
#include "morgana/domain/event/QuestModels.hpp"
#include "morgana/domain/game/GameDefinitionCore.hpp"
#include "morgana/domain/item/GearRules.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"
#include "morgana/domain/item/PaperdollComposition.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"
#include "morgana/domain/stats/StatsAndVitals.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace morgana::domain::entity {

inline std::vector<HotbarSlot> defaultHotbar() {
    std::vector<HotbarSlot> out;
    out.reserve(10);
    for (int i = 0; i < 10; ++i) out.push_back(HotbarSlot{i, HotbarBindingType::NONE, 0});
    return out;
}

inline int scalePercentHalfUp(int value, int percent) noexcept {
    if (percent == 0) return value;
    const int64_t num = static_cast<int64_t>(value) * static_cast<int64_t>(100 + percent) + 50LL;
    int64_t q = num / 100LL;
    int64_t r = num % 100LL;
    if (r != 0 && ((r < 0) != (100LL < 0))) --q;
    const int64_t minVal = (value >= 0) ? 0LL : static_cast<int64_t>(INT32_MIN);
    return static_cast<int>(std::max(minVal, q));
}

struct CharacterState {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.entity.CharacterState"; }

    std::string id;
    std::string accountId;
    std::string name;
    int classId = 1;
    int spriteId = 1;
    std::vector<item::PaperdollLayer> paperdollBaseLayers;
    access::AccessLevel accessLevel = access::AccessLevel::PLAYER;
    int level = 1;
    int64_t xp = 0;
    int unspentStatPoints = 0;
    std::map<std::string, int> attributes;
    std::map<std::string, stats::VitalState> vitals;
    spatial::WorldPosition position = spatial::WorldPosition::fromTile(1, 12, 9, spatial::Direction::DOWN);
    spatial::MovementMode movementMode = spatial::MovementMode::GRID_LOCKED;
    item::Inventory inventory = item::Inventory();
    item::Inventory bank = item::Inventory(item::Inventory::kDefaultBankSlots);
    item::EquipmentLoadout equipment;
    std::vector<int> knownSpellIds;
    std::map<int, int> spellLevels;
    std::map<int, int> spellUses;
    std::map<std::string, int> weaponProficiencyLevels;
    std::map<std::string, int> weaponProficiencyHits;
    std::map<std::string, int> equipmentProficiencyLevels;
    std::map<std::string, int> equipmentProficiencyHits;
    std::vector<int> learnedUltimateSkillIds;
    int equippedUltimateSkillId = 0;
    std::vector<int> learnedItemSkillIds;
    std::map<int, int> itemSkillUses;
    std::vector<HotbarSlot> hotbar = defaultHotbar();
    std::vector<stats::ActiveStatusEffect> statusEffects;
    std::map<int, int64_t> spellCooldowns;
    std::optional<int> castingSpellId = std::nullopt;
    int64_t castFinishTick = 0;
    int castTotalTicks = 0;
    std::optional<std::string> castTargetEntityId = std::nullopt;
    int castTargetTileX = 0;
    int castTargetTileY = 0;
    std::map<int, event::PlayerQuestState> quests;
    std::map<std::string, bool> switches;
    std::map<std::string, int> variables;
    std::map<std::string, std::string> stringVariables;
    std::optional<std::string> guildId = std::nullopt;
    std::string guildRank;
    std::optional<std::string> partyId = std::nullopt;
    std::optional<spatial::WorldPosition> instanceReturn = std::nullopt;
    std::map<int, PetState> pets;
    int activePetNpcId = 0;
    std::vector<int> companionNpcIds;
    std::map<int, int> bestiary;
    int arenaRating = 0;
    int arenaWins = 0;
    int arenaLosses = 0;
    std::map<int, int64_t> encounterLockouts;
    std::set<std::string> friendNames;
    std::set<std::string> ignoredNames;
    int pkPoints = 0;
    bool isRoguePk = false;
    PkMode pkMode = PkMode::PEACE;
    Stance stance = Stance::PVE;
    int64_t stanceArmsAtTick = -1;
    int64_t lastCombatTick = -1;
    int64_t lastMoveTick = 0;
    int64_t lastAttackTick = 0;
    bool isGhost = false;
    int64_t ghostSinceTick = 0;
    bool fallen = false;
    int64_t restedXp = 0;
    int64_t lastSeenWorldTick = 0;
    int upgradePityStacks = 0;
    std::map<int, int> skillMasteryLevels;
    std::map<int, int> skillMasteryProgress;
    CharacterTrainingState trainingState;
    CharacterLifeskillState lifeskillState;
    std::map<int, Friendship> friendships;
    int schemaVersion = 2;

    bool isAlive() const noexcept;
    bool isAlive(std::string_view lifeVitalId) const;
    bool isCasting() const noexcept { return castingSpellId.has_value(); }
    spatial::TileCoord tileCoord() const noexcept { return position.tileCoord(); }
    int spellLevel(int spellId) const;
    int weaponProficiencyLevel(std::string_view weaponType) const;
    int weaponProficiencyHitsFor(std::string_view weaponType) const;
    int equipmentProficiencyLevel(std::string_view categoryId) const;
    int equipmentProficiencyHitsFor(std::string_view categoryId) const;
    int skillMasteryLevel(int skillId) const;
    int skillMasteryProgressFor(int skillId) const;

    std::map<std::string, int> effectiveAttributes(
        const game::CompiledGameCore& game,
        const std::map<int, item::ItemDefinition>& itemCatalog,
        const item::GearRules& gearRules = item::GearRules::defaults(),
        const std::map<std::string, int>& buildBonuses = {}) const;

    CharacterState recalculateVitals(
        const game::CompiledGameCore& game,
        const std::map<int, item::ItemDefinition>& itemCatalog = {},
        bool refill = false,
        const item::GearRules& gearRules = item::GearRules::defaults(),
        const std::map<std::string, int>& vitalMaxPercentBonuses = {}) const;

    std::pair<CharacterState, int> gainExperience(
        const game::CompiledGameCore& game,
        int64_t amount,
        int statPointsPerLevel = 3,
        const std::map<int, item::ItemDefinition>& itemCatalog = {},
        const std::map<std::string, int>& autoStatGrowthPerLevel = {},
        const item::GearRules& gearRules = item::GearRules::defaults()) const;

    bool operator==(const CharacterState&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &CharacterState::id),
            schema::field("accountId", &CharacterState::accountId),
            schema::field("name", &CharacterState::name),
            schema::field("classId", &CharacterState::classId),
            schema::field("spriteId", &CharacterState::spriteId),
            schema::field("paperdollBaseLayers", &CharacterState::paperdollBaseLayers),
            schema::field("accessLevel", &CharacterState::accessLevel),
            schema::field("level", &CharacterState::level),
            schema::field("xp", &CharacterState::xp),
            schema::field("unspentStatPoints", &CharacterState::unspentStatPoints),
            schema::field("attributes", &CharacterState::attributes),
            schema::field("vitals", &CharacterState::vitals),
            schema::field("position", &CharacterState::position),
            schema::field("movementMode", &CharacterState::movementMode),
            schema::field("inventory", &CharacterState::inventory),
            schema::field("bank", &CharacterState::bank),
            schema::field("equipment", &CharacterState::equipment),
            schema::field("knownSpellIds", &CharacterState::knownSpellIds),
            schema::field("spellLevels", &CharacterState::spellLevels),
            schema::field("spellUses", &CharacterState::spellUses),
            schema::field("weaponProficiencyLevels", &CharacterState::weaponProficiencyLevels),
            schema::field("weaponProficiencyHits", &CharacterState::weaponProficiencyHits),
            schema::field("equipmentProficiencyLevels", &CharacterState::equipmentProficiencyLevels),
            schema::field("equipmentProficiencyHits", &CharacterState::equipmentProficiencyHits),
            schema::field("learnedUltimateSkillIds", &CharacterState::learnedUltimateSkillIds),
            schema::field("equippedUltimateSkillId", &CharacterState::equippedUltimateSkillId),
            schema::field("learnedItemSkillIds", &CharacterState::learnedItemSkillIds),
            schema::field("itemSkillUses", &CharacterState::itemSkillUses),
            schema::field("hotbar", &CharacterState::hotbar),
            schema::field("statusEffects", &CharacterState::statusEffects),
            schema::field("spellCooldowns", &CharacterState::spellCooldowns),
            schema::field("castingSpellId", &CharacterState::castingSpellId),
            schema::field("castFinishTick", &CharacterState::castFinishTick),
            schema::field("castTotalTicks", &CharacterState::castTotalTicks),
            schema::field("castTargetEntityId", &CharacterState::castTargetEntityId),
            schema::field("castTargetTileX", &CharacterState::castTargetTileX),
            schema::field("castTargetTileY", &CharacterState::castTargetTileY),
            schema::field("quests", &CharacterState::quests),
            schema::field("switches", &CharacterState::switches),
            schema::field("variables", &CharacterState::variables),
            schema::field("stringVariables", &CharacterState::stringVariables),
            schema::field("guildId", &CharacterState::guildId),
            schema::field("guildRank", &CharacterState::guildRank),
            schema::field("partyId", &CharacterState::partyId),
            schema::field("instanceReturn", &CharacterState::instanceReturn),
            schema::field("pets", &CharacterState::pets),
            schema::field("activePetNpcId", &CharacterState::activePetNpcId),
            schema::field("companionNpcIds", &CharacterState::companionNpcIds),
            schema::field("bestiary", &CharacterState::bestiary),
            schema::field("arenaRating", &CharacterState::arenaRating),
            schema::field("arenaWins", &CharacterState::arenaWins),
            schema::field("arenaLosses", &CharacterState::arenaLosses),
            schema::field("encounterLockouts", &CharacterState::encounterLockouts),
            schema::field("friendNames", &CharacterState::friendNames),
            schema::field("ignoredNames", &CharacterState::ignoredNames),
            schema::field("pkPoints", &CharacterState::pkPoints),
            schema::field("isRoguePk", &CharacterState::isRoguePk),
            schema::field("pkMode", &CharacterState::pkMode),
            schema::field("stance", &CharacterState::stance),
            schema::field("stanceArmsAtTick", &CharacterState::stanceArmsAtTick),
            schema::field("lastCombatTick", &CharacterState::lastCombatTick),
            schema::field("lastMoveTick", &CharacterState::lastMoveTick),
            schema::field("lastAttackTick", &CharacterState::lastAttackTick),
            schema::field("isGhost", &CharacterState::isGhost),
            schema::field("ghostSinceTick", &CharacterState::ghostSinceTick),
            schema::field("fallen", &CharacterState::fallen),
            schema::field("restedXp", &CharacterState::restedXp),
            schema::field("lastSeenWorldTick", &CharacterState::lastSeenWorldTick),
            schema::field("upgradePityStacks", &CharacterState::upgradePityStacks),
            schema::field("skillMasteryLevels", &CharacterState::skillMasteryLevels),
            schema::field("skillMasteryProgress", &CharacterState::skillMasteryProgress),
            schema::field("trainingState", &CharacterState::trainingState),
            schema::field("lifeskillState", &CharacterState::lifeskillState),
            schema::field("friendships", &CharacterState::friendships),
            schema::field("schemaVersion", &CharacterState::schemaVersion)
        );
    }
};

struct MapNpcInstance {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.entity.MapNpcInstance"; }

    std::string instanceId;
    int spawnSlotIndex = 0;
    int npcId = 0;
    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
    int homeX = 0;
    int homeY = 0;
    spatial::Direction direction = spatial::Direction::DOWN;
    std::map<std::string, stats::VitalState> vitals;
    std::optional<std::string> targetEntityId = std::nullopt;
    std::vector<stats::ActiveStatusEffect> statusEffects;
    int64_t lastMoveTick = 0;
    int64_t lastAttackTick = 0;
    int64_t lastSpellCastTick = 0;
    int64_t respawnAtTick = 0;
    std::optional<int> castingSpellId = std::nullopt;
    int64_t castFinishTick = 0;
    int64_t strikeReadyTick = 0;
    std::optional<std::string> variantId = std::nullopt;
    std::optional<std::string> ownerId = std::nullopt;
    std::string displayName;
    std::optional<NpcScale> scale = std::nullopt;
    std::map<std::string, int> threat;
    int phaseIndex = 0;
    std::optional<BossZone> zone = std::nullopt;
    std::map<int, int64_t> abilityReadyTicks;
    int64_t fightStartTick = -1;
    bool enraged = false;
    bool subPixel = false;
    float pixelX = 0.0f;
    float pixelY = 0.0f;
    int wanderX = -1;
    int wanderY = -1;
    int64_t windUpUntil = 0;
    float windUpX = 0.0f;
    float windUpY = 0.0f;
    float altitudePx = 0.0f;

    bool isAlive() const noexcept;
    bool isAlive(std::string_view lifeVitalId) const;
    float bodyX(int tileSize) const noexcept;
    float bodyY(int tileSize) const noexcept;
    spatial::TileCoord tileCoord() const noexcept { return {tileX, tileY}; }

    bool operator==(const MapNpcInstance&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("instanceId", &MapNpcInstance::instanceId),
            schema::field("spawnSlotIndex", &MapNpcInstance::spawnSlotIndex),
            schema::field("npcId", &MapNpcInstance::npcId),
            schema::field("mapId", &MapNpcInstance::mapId),
            schema::field("tileX", &MapNpcInstance::tileX),
            schema::field("tileY", &MapNpcInstance::tileY),
            schema::field("homeX", &MapNpcInstance::homeX),
            schema::field("homeY", &MapNpcInstance::homeY),
            schema::field("direction", &MapNpcInstance::direction),
            schema::field("vitals", &MapNpcInstance::vitals),
            schema::field("targetEntityId", &MapNpcInstance::targetEntityId),
            schema::field("statusEffects", &MapNpcInstance::statusEffects),
            schema::field("lastMoveTick", &MapNpcInstance::lastMoveTick),
            schema::field("lastAttackTick", &MapNpcInstance::lastAttackTick),
            schema::field("lastSpellCastTick", &MapNpcInstance::lastSpellCastTick),
            schema::field("respawnAtTick", &MapNpcInstance::respawnAtTick),
            schema::field("castingSpellId", &MapNpcInstance::castingSpellId),
            schema::field("castFinishTick", &MapNpcInstance::castFinishTick),
            schema::field("strikeReadyTick", &MapNpcInstance::strikeReadyTick),
            schema::field("variantId", &MapNpcInstance::variantId),
            schema::field("ownerId", &MapNpcInstance::ownerId),
            schema::field("displayName", &MapNpcInstance::displayName),
            schema::field("scale", &MapNpcInstance::scale),
            schema::field("threat", &MapNpcInstance::threat),
            schema::field("phaseIndex", &MapNpcInstance::phaseIndex),
            schema::field("zone", &MapNpcInstance::zone),
            schema::field("abilityReadyTicks", &MapNpcInstance::abilityReadyTicks),
            schema::field("fightStartTick", &MapNpcInstance::fightStartTick),
            schema::field("enraged", &MapNpcInstance::enraged),
            schema::field("subPixel", &MapNpcInstance::subPixel),
            schema::field("pixelX", &MapNpcInstance::pixelX),
            schema::field("pixelY", &MapNpcInstance::pixelY),
            schema::field("wanderX", &MapNpcInstance::wanderX),
            schema::field("wanderY", &MapNpcInstance::wanderY),
            schema::field("windUpUntil", &MapNpcInstance::windUpUntil),
            schema::field("windUpX", &MapNpcInstance::windUpX),
            schema::field("windUpY", &MapNpcInstance::windUpY),
            schema::field("altitudePx", &MapNpcInstance::altitudePx)
        );
    }
};

struct MapGroundItem {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.entity.MapGroundItem"; }

    std::string instanceId;
    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
    item::ItemStack stack;
    std::optional<std::string> ownerCharacterId = std::nullopt;
    int64_t ownerProtectedUntilTick = 0;
    int64_t despawnAtTick = 0;

    bool operator==(const MapGroundItem&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("instanceId", &MapGroundItem::instanceId),
            schema::field("mapId", &MapGroundItem::mapId),
            schema::field("tileX", &MapGroundItem::tileX),
            schema::field("tileY", &MapGroundItem::tileY),
            schema::field("stack", &MapGroundItem::stack),
            schema::field("ownerCharacterId", &MapGroundItem::ownerCharacterId),
            schema::field("ownerProtectedUntilTick", &MapGroundItem::ownerProtectedUntilTick),
            schema::field("despawnAtTick", &MapGroundItem::despawnAtTick)
        );
    }
};

struct HealthOrb {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.entity.HealthOrb"; }

    std::string id;
    float x = 0.0f;
    float y = 0.0f;
    int64_t expiresAt = 0;
    int healPercent = 0;

    bool operator==(const HealthOrb&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &HealthOrb::id),
            schema::field("x", &HealthOrb::x),
            schema::field("y", &HealthOrb::y),
            schema::field("expiresAt", &HealthOrb::expiresAt),
            schema::field("healPercent", &HealthOrb::healPercent)
        );
    }
};

struct MapProjectile {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.entity.MapProjectile"; }

    std::string projectileId;
    std::string sourceEntityId;
    bool isFromPlayer = true;
    int mapId = 0;
    int currentTileX = 0;
    int currentTileY = 0;
    spatial::Direction direction = spatial::Direction::DOWN;
    int remainingTiles = 0;
    int spriteId = 0;
    int damage = 0;
    int spellId = 0;
    std::string weaponType;
    int ticksPerTile = 1;
    int64_t nextStepTick = 0;
    bool pierce = false;
    std::set<std::string> hitEntityIds;
    bool free = false;
    float px = 0.0f;
    float py = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float remainingPixels = 0.0f;
    bool crit = false;
    int actionSkillId = 0;
    float accel = 0.0f;
    float turnRateRad = 0.0f;
    float waveAmp = 0.0f;
    float waveFreq = 0.0f;
    int ageTicks = 0;
    std::string homingTargetId;
    float homingTurnRad = 0.0f;
    float hitRadiusPx = 0.0f;
    std::optional<content::SkillHit> hit = std::nullopt;

    bool operator==(const MapProjectile&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("projectileId", &MapProjectile::projectileId),
            schema::field("sourceEntityId", &MapProjectile::sourceEntityId),
            schema::field("isFromPlayer", &MapProjectile::isFromPlayer),
            schema::field("mapId", &MapProjectile::mapId),
            schema::field("currentTileX", &MapProjectile::currentTileX),
            schema::field("currentTileY", &MapProjectile::currentTileY),
            schema::field("direction", &MapProjectile::direction),
            schema::field("remainingTiles", &MapProjectile::remainingTiles),
            schema::field("spriteId", &MapProjectile::spriteId),
            schema::field("damage", &MapProjectile::damage),
            schema::field("spellId", &MapProjectile::spellId),
            schema::field("weaponType", &MapProjectile::weaponType),
            schema::field("ticksPerTile", &MapProjectile::ticksPerTile),
            schema::field("nextStepTick", &MapProjectile::nextStepTick),
            schema::field("pierce", &MapProjectile::pierce),
            schema::field("hitEntityIds", &MapProjectile::hitEntityIds),
            schema::field("free", &MapProjectile::free),
            schema::field("px", &MapProjectile::px),
            schema::field("py", &MapProjectile::py),
            schema::field("vx", &MapProjectile::vx),
            schema::field("vy", &MapProjectile::vy),
            schema::field("remainingPixels", &MapProjectile::remainingPixels),
            schema::field("crit", &MapProjectile::crit),
            schema::field("actionSkillId", &MapProjectile::actionSkillId),
            schema::field("accel", &MapProjectile::accel),
            schema::field("turnRateRad", &MapProjectile::turnRateRad),
            schema::field("waveAmp", &MapProjectile::waveAmp),
            schema::field("waveFreq", &MapProjectile::waveFreq),
            schema::field("ageTicks", &MapProjectile::ageTicks),
            schema::field("homingTargetId", &MapProjectile::homingTargetId),
            schema::field("homingTurnRad", &MapProjectile::homingTurnRad),
            schema::field("hitRadiusPx", &MapProjectile::hitRadiusPx),
            schema::field("hit", &MapProjectile::hit)
        );
    }
};

struct MapResourceState {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.entity.MapResourceState"; }

    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
    int resourceId = 0;
    int currentHealth = 0;
    bool depleted = false;
    int64_t respawnAtTick = 0;

    bool operator==(const MapResourceState&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &MapResourceState::mapId),
            schema::field("tileX", &MapResourceState::tileX),
            schema::field("tileY", &MapResourceState::tileY),
            schema::field("resourceId", &MapResourceState::resourceId),
            schema::field("currentHealth", &MapResourceState::currentHealth),
            schema::field("depleted", &MapResourceState::depleted),
            schema::field("respawnAtTick", &MapResourceState::respawnAtTick)
        );
    }
};

struct PartyState {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.entity.PartyState"; }

    std::string partyId;
    std::string leaderCharacterId;
    std::vector<std::string> memberCharacterIds;
    bool shareXp = true;

    bool operator==(const PartyState&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("partyId", &PartyState::partyId),
            schema::field("leaderCharacterId", &PartyState::leaderCharacterId),
            schema::field("memberCharacterIds", &PartyState::memberCharacterIds),
            schema::field("shareXp", &PartyState::shareXp)
        );
    }
};

} // namespace morgana::domain::entity
