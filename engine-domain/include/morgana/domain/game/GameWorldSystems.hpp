#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/entity/WorldDocuments.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"
#include "morgana/domain/map/TileModels.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace morgana::domain::game {

struct ArenaSpawn {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.ArenaSpawn"; }
    int x = 0;
    int y = 0;
    bool operator==(const ArenaSpawn&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("x", &ArenaSpawn::x), schema::field("y", &ArenaSpawn::y));
    }
};

struct ArenaDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.ArenaDefinition"; }
    bool enabled = true;
    int mapId = 0;
    std::vector<int> teamSizes = {1, 2, 3};
    std::vector<ArenaSpawn> teamASpawns;
    std::vector<ArenaSpawn> teamBSpawns;
    int countdownTicks = 100;
    int matchTicks = 3600;
    int startRating = 1000;
    int ratingK = 24;
    int maxRatingGap = 200;
    int gapGrowth = 100;
    int gapGrowthTicks = 600;
    std::map<int, int> winnerRewards;
    std::map<int, int> loserRewards;
    bool operator==(const ArenaDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &ArenaDefinition::enabled),
            schema::field("mapId", &ArenaDefinition::mapId),
            schema::field("teamSizes", &ArenaDefinition::teamSizes),
            schema::field("teamASpawns", &ArenaDefinition::teamASpawns),
            schema::field("teamBSpawns", &ArenaDefinition::teamBSpawns),
            schema::field("countdownTicks", &ArenaDefinition::countdownTicks),
            schema::field("matchTicks", &ArenaDefinition::matchTicks),
            schema::field("startRating", &ArenaDefinition::startRating),
            schema::field("ratingK", &ArenaDefinition::ratingK),
            schema::field("maxRatingGap", &ArenaDefinition::maxRatingGap),
            schema::field("gapGrowth", &ArenaDefinition::gapGrowth),
            schema::field("gapGrowthTicks", &ArenaDefinition::gapGrowthTicks),
            schema::field("winnerRewards", &ArenaDefinition::winnerRewards),
            schema::field("loserRewards", &ArenaDefinition::loserRewards)
        );
    }
};

struct BestiaryDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.BestiaryDefinition"; }
    bool enabled = true;
    int statsAfterKills = 5;
    int dropsAfterKills = 10;
    bool operator==(const BestiaryDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &BestiaryDefinition::enabled),
            schema::field("statsAfterKills", &BestiaryDefinition::statsAfterKills),
            schema::field("dropsAfterKills", &BestiaryDefinition::dropsAfterKills)
        );
    }
};

struct RevealAreaDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.RevealAreaDefinition"; }
    std::string name;
    int mapId = 0;
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    bool contains(int onMapId, int tileX, int tileY) const noexcept {
        return onMapId == mapId && tileX >= x && tileY >= y && tileX < x + width && tileY < y + height;
    }
    bool operator==(const RevealAreaDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("name", &RevealAreaDefinition::name),
            schema::field("mapId", &RevealAreaDefinition::mapId),
            schema::field("x", &RevealAreaDefinition::x),
            schema::field("y", &RevealAreaDefinition::y),
            schema::field("width", &RevealAreaDefinition::width),
            schema::field("height", &RevealAreaDefinition::height)
        );
    }
};

struct ExplorationDefinition {
    static constexpr int kMinVisionRadius = 2;
    static constexpr int kMaxVisionRadius = 32;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.ExplorationDefinition"; }
    std::vector<RevealAreaDefinition> revealAreas;
    bool lineOfSightFog = false;
    int visionRadiusTiles = 8;
    bool hideEntitiesOutsideLos = false;
    bool shroudMemory = true;
    bool safeZonesFullVision = true;
    bool operator==(const ExplorationDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("revealAreas", &ExplorationDefinition::revealAreas),
            schema::field("lineOfSightFog", &ExplorationDefinition::lineOfSightFog),
            schema::field("visionRadiusTiles", &ExplorationDefinition::visionRadiusTiles),
            schema::field("hideEntitiesOutsideLos", &ExplorationDefinition::hideEntitiesOutsideLos),
            schema::field("shroudMemory", &ExplorationDefinition::shroudMemory),
            schema::field("safeZonesFullVision", &ExplorationDefinition::safeZonesFullVision)
        );
    }
};

struct GuildWarDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.GuildWarDefinition"; }
    bool enabled = true;
    int mapId = 0;
    int intervalTicks = 72'000;
    int durationTicks = 12'000;
    int minDamage = 1;
    std::map<int, int> rewardItems;
    static bool isValidRole(std::string_view r) noexcept { return r == "POLE" || r == "GATE"; }
    bool operator==(const GuildWarDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &GuildWarDefinition::enabled),
            schema::field("mapId", &GuildWarDefinition::mapId),
            schema::field("intervalTicks", &GuildWarDefinition::intervalTicks),
            schema::field("durationTicks", &GuildWarDefinition::durationTicks),
            schema::field("minDamage", &GuildWarDefinition::minDamage),
            schema::field("rewardItems", &GuildWarDefinition::rewardItems)
        );
    }
};

struct HousingTierDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.HousingTierDefinition"; }
    int tier = 1;
    std::string name;
    int templateMapId = 0;
    int entryX = 0;
    int entryY = 0;
    int maxObjects = 20;
    bool operator==(const HousingTierDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("tier", &HousingTierDefinition::tier),
            schema::field("name", &HousingTierDefinition::name),
            schema::field("templateMapId", &HousingTierDefinition::templateMapId),
            schema::field("entryX", &HousingTierDefinition::entryX),
            schema::field("entryY", &HousingTierDefinition::entryY),
            schema::field("maxObjects", &HousingTierDefinition::maxObjects)
        );
    }
};

struct HousingDefinition {
    static constexpr int kMaxTiers = 20;
    static constexpr int kMaxObjects = 500;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.HousingDefinition"; }
    bool enabled = true;
    entity::HomeAccessPolicy defaultAccess = entity::HomeAccessPolicy::FRIENDS;
    std::vector<std::string> furnitureKinds;
    std::vector<HousingTierDefinition> tiers;
    const HousingTierDefinition* tier(int level) const noexcept;
    bool operator==(const HousingDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &HousingDefinition::enabled),
            schema::field("defaultAccess", &HousingDefinition::defaultAccess),
            schema::field("furnitureKinds", &HousingDefinition::furnitureKinds),
            schema::field("tiers", &HousingDefinition::tiers)
        );
    }
};

enum class RunStateMode { PERSISTENT, EXTRACTION, EPHEMERAL };
enum class PermadeathMode { OFF, LOCK, DELETE };

struct RunRulesDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.RunRulesDefinition"; }
    bool enabled = true;
    RunStateMode stateMode = RunStateMode::PERSISTENT;
    PermadeathMode permadeath = PermadeathMode::OFF;
    int timeLimitTicks = 0;
    bool allowCustomSeed = true;
    bool wipeEndsRun = true;
    std::set<int> metaCurrencyItemIds;
    int disconnectGraceTicks = 0;
    bool countRepeatFloors = false;
    int floorKey(int instanceMapId, int templateMapId) const noexcept { return countRepeatFloors ? instanceMapId : templateMapId; }
    bool operator==(const RunRulesDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &RunRulesDefinition::enabled),
            schema::field("stateMode", &RunRulesDefinition::stateMode),
            schema::field("permadeath", &RunRulesDefinition::permadeath),
            schema::field("timeLimitTicks", &RunRulesDefinition::timeLimitTicks),
            schema::field("allowCustomSeed", &RunRulesDefinition::allowCustomSeed),
            schema::field("wipeEndsRun", &RunRulesDefinition::wipeEndsRun),
            schema::field("metaCurrencyItemIds", &RunRulesDefinition::metaCurrencyItemIds),
            schema::field("disconnectGraceTicks", &RunRulesDefinition::disconnectGraceTicks),
            schema::field("countRepeatFloors", &RunRulesDefinition::countRepeatFloors)
        );
    }
};

struct PreRunSnapshot {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.PreRunSnapshot"; }
    int level = 1;
    int64_t experience = 0;
    int unspentStatPoints = 0;
    std::map<std::string, int> attributes;
    item::Inventory inventory;
    item::EquipmentLoadout equipment;
    bool operator==(const PreRunSnapshot&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("level", &PreRunSnapshot::level),
            schema::field("experience", &PreRunSnapshot::experience),
            schema::field("unspentStatPoints", &PreRunSnapshot::unspentStatPoints),
            schema::field("attributes", &PreRunSnapshot::attributes),
            schema::field("inventory", &PreRunSnapshot::inventory),
            schema::field("equipment", &PreRunSnapshot::equipment)
        );
    }
};

struct DungeonRunState {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.DungeonRunState"; }
    std::string runId;
    std::string ownerKey;
    int64_t seed = 0;
    int64_t startTick = 0;
    int timeLimitTicks = 0;
    int depth = 1;
    std::set<int> floorsVisited;
    int kills = 0;
    int deaths = 0;
    std::set<std::string> memberIds;
    std::map<std::string, PreRunSnapshot> memberSnapshots;
    int64_t emptySinceTick = -1;
    bool operator==(const DungeonRunState&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("runId", &DungeonRunState::runId),
            schema::field("ownerKey", &DungeonRunState::ownerKey),
            schema::field("seed", &DungeonRunState::seed),
            schema::field("startTick", &DungeonRunState::startTick),
            schema::field("timeLimitTicks", &DungeonRunState::timeLimitTicks),
            schema::field("depth", &DungeonRunState::depth),
            schema::field("floorsVisited", &DungeonRunState::floorsVisited),
            schema::field("kills", &DungeonRunState::kills),
            schema::field("deaths", &DungeonRunState::deaths),
            schema::field("memberIds", &DungeonRunState::memberIds),
            schema::field("memberSnapshots", &DungeonRunState::memberSnapshots),
            schema::field("emptySinceTick", &DungeonRunState::emptySinceTick)
        );
    }
};

struct StallDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.StallDefinition"; }
    bool enabled = true;
    std::set<int> mapIds;
    int maxListings = 10;
    int rangeTiles = 6;
    int currencyItemId = 1;
    bool operator==(const StallDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &StallDefinition::enabled),
            schema::field("mapIds", &StallDefinition::mapIds),
            schema::field("maxListings", &StallDefinition::maxListings),
            schema::field("rangeTiles", &StallDefinition::rangeTiles),
            schema::field("currencyItemId", &StallDefinition::currencyItemId)
        );
    }
};

struct StallGood {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.StallGood"; }
    int number = 1;
    int itemId = 0;
    int plus = 0;
    int amount = 0;
    int unitPrice = 0;
    bool operator==(const StallGood&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("number", &StallGood::number),
            schema::field("itemId", &StallGood::itemId),
            schema::field("plus", &StallGood::plus),
            schema::field("amount", &StallGood::amount),
            schema::field("unitPrice", &StallGood::unitPrice)
        );
    }
};

struct StallView {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.StallView"; }
    std::string ownerName;
    std::string title;
    bool own = false;
    bool open = false;
    std::vector<StallGood> goods;
    bool operator==(const StallView&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("ownerName", &StallView::ownerName),
            schema::field("title", &StallView::title),
            schema::field("own", &StallView::own),
            schema::field("open", &StallView::open),
            schema::field("goods", &StallView::goods)
        );
    }
};

struct ClaimLevel {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.ClaimLevel"; }
    int radiusTiles = 10;
    int maxPieces = 150;
    bool operator==(const ClaimLevel&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("radiusTiles", &ClaimLevel::radiusTiles), schema::field("maxPieces", &ClaimLevel::maxPieces));
    }
};

struct ClaimKindDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.ClaimKindDefinition"; }
    std::string kind;
    std::vector<ClaimLevel> levels = {ClaimLevel{}};
    bool guild = false;
    bool safeZone = true;
    int maxPerOwner = 1;
    ClaimLevel level(int lv) const noexcept;
    bool operator==(const ClaimKindDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("kind", &ClaimKindDefinition::kind),
            schema::field("levels", &ClaimKindDefinition::levels),
            schema::field("guild", &ClaimKindDefinition::guild),
            schema::field("safeZone", &ClaimKindDefinition::safeZone),
            schema::field("maxPerOwner", &ClaimKindDefinition::maxPerOwner)
        );
    }
};

struct TerritoryDefinition {
    static constexpr int kMaxRadius = 200;
    static constexpr int kMaxPieces = 100'000;
    static constexpr int kMaxLevels = 20;
    static constexpr int kMaxNoBuildRadius = 64;
    static constexpr int kMaxSpacing = 500;
    static constexpr int kMaxPerOwner = 1000;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.TerritoryDefinition"; }
    std::vector<ClaimKindDefinition> claimKinds;
    int noBuildRadiusTiles = 0;
    int minClaimSpacingTiles = 0;
    const ClaimKindDefinition* claimKind(std::string_view id) const noexcept;
    bool operator==(const TerritoryDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("claimKinds", &TerritoryDefinition::claimKinds),
            schema::field("noBuildRadiusTiles", &TerritoryDefinition::noBuildRadiusTiles),
            schema::field("minClaimSpacingTiles", &TerritoryDefinition::minClaimSpacingTiles)
        );
    }
};

struct WorldFlagDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.WorldFlagDefinition"; }
    std::string id;
    std::string name;
    std::string description;
    bool operator==(const WorldFlagDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &WorldFlagDefinition::id),
            schema::field("name", &WorldFlagDefinition::name),
            schema::field("description", &WorldFlagDefinition::description)
        );
    }
};

struct WorldFlagCover {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.WorldFlagCover"; }
    map::MapLayer layer = map::MapLayer::MASK_2;
    int tilesetId = 0;
    int srcTileX = 0;
    int srcTileY = 0;
    bool operator==(const WorldFlagCover&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("layer", &WorldFlagCover::layer),
            schema::field("tilesetId", &WorldFlagCover::tilesetId),
            schema::field("srcTileX", &WorldFlagCover::srcTileX),
            schema::field("srcTileY", &WorldFlagCover::srcTileY)
        );
    }
};

struct WorldFlagArea {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.WorldFlagArea"; }
    std::string flag;
    int mapId = 0;
    int x = 0;
    int y = 0;
    int width = 1;
    int height = 1;
    bool lockedWhenSet = false;
    std::vector<map::MapLayer> hideLayers;
    std::vector<int> hideTilesets;
    std::optional<WorldFlagCover> cover = std::nullopt;
    bool blocked = true;
    bool contains(int tileX, int tileY) const noexcept { return tileX >= x && tileX < x + width && tileY >= y && tileY < y + height; }
    bool operator==(const WorldFlagArea&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("flag", &WorldFlagArea::flag),
            schema::field("mapId", &WorldFlagArea::mapId),
            schema::field("x", &WorldFlagArea::x),
            schema::field("y", &WorldFlagArea::y),
            schema::field("width", &WorldFlagArea::width),
            schema::field("height", &WorldFlagArea::height),
            schema::field("lockedWhenSet", &WorldFlagArea::lockedWhenSet),
            schema::field("hideLayers", &WorldFlagArea::hideLayers),
            schema::field("hideTilesets", &WorldFlagArea::hideTilesets),
            schema::field("cover", &WorldFlagArea::cover),
            schema::field("blocked", &WorldFlagArea::blocked)
        );
    }
};

struct WorldFlagsDefinition {
    static constexpr int kMaxFlags = 256;
    static constexpr int kMaxAreas = 256;
    static constexpr int kMaxAreaTiles = 4096;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.WorldFlagsDefinition"; }
    std::vector<WorldFlagDefinition> flags;
    std::vector<WorldFlagArea> areas;
    std::set<std::string> flagIds() const;
    const WorldFlagDefinition* flag(std::string_view id) const noexcept;
    static bool isValidFlagId(std::string_view id) noexcept;
    bool operator==(const WorldFlagsDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("flags", &WorldFlagsDefinition::flags), schema::field("areas", &WorldFlagsDefinition::areas));
    }
};

} // namespace morgana::domain::game

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::game::RunStateMode> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.game.RunStateMode"; }
    struct Entry { const char* name; morgana::domain::game::RunStateMode value; };
    static constexpr std::array<Entry, 3> entries() noexcept {
        using M = morgana::domain::game::RunStateMode;
        return {{{"PERSISTENT", M::PERSISTENT}, {"EXTRACTION", M::EXTRACTION}, {"EPHEMERAL", M::EPHEMERAL}}};
    }
};

template <>
struct EnumTraits<morgana::domain::game::PermadeathMode> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.game.PermadeathMode"; }
    struct Entry { const char* name; morgana::domain::game::PermadeathMode value; };
    static constexpr std::array<Entry, 3> entries() noexcept {
        using M = morgana::domain::game::PermadeathMode;
        return {{{"OFF", M::OFF}, {"LOCK", M::LOCK}, {"DELETE", M::DELETE}}};
    }
};

} // namespace morgana::domain::schema
