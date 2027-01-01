#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/entity/CharacterSubStates.hpp"
#include "morgana/domain/map/TileModels.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace morgana::domain::map {

enum class InstanceOwner { PARTY, GUILD };

enum class MapMoral {
    SAFE_ZONE,
    OPEN_PVP,
    ARENA,
    INSTANCED_DUNGEON,
};

struct MapMoralInfo {
    const char* displayName;
    bool pvpEnabled;
    bool dropItemsOnDeath;
    bool safeRespawnInPlace;
};

inline constexpr MapMoralInfo mapMoralInfo(MapMoral m) noexcept {
    switch (m) {
        case MapMoral::SAFE_ZONE: return {"Safe Zone", false, false, false};
        case MapMoral::OPEN_PVP: return {"Contested (PvP)", true, true, false};
        case MapMoral::ARENA: return {"Arena (No Drop PvP)", true, false, true};
        case MapMoral::INSTANCED_DUNGEON: return {"Dungeon", false, false, false};
    }
    return {"Safe Zone", false, false, false};
}

enum class WeatherType { NONE, RAIN, SNOW, FOG, ASH };

struct MapNeighborLinks {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.MapNeighborLinks"; }

    int northMapId = 0;
    int southMapId = 0;
    int eastMapId = 0;
    int westMapId = 0;

    int neighborFor(spatial::Direction direction) const noexcept {
        using D = spatial::Direction;
        switch (direction) {
            case D::UP: return northMapId;
            case D::DOWN: return southMapId;
            case D::LEFT: return westMapId;
            case D::RIGHT: return eastMapId;
            default: return 0;
        }
    }

    bool operator==(const MapNeighborLinks&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("northMapId", &MapNeighborLinks::northMapId),
            schema::field("southMapId", &MapNeighborLinks::southMapId),
            schema::field("eastMapId", &MapNeighborLinks::eastMapId),
            schema::field("westMapId", &MapNeighborLinks::westMapId)
        );
    }
};

struct MapNpcSpawnSlot {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.MapNpcSpawnSlot"; }

    int slotIndex = 0;
    int npcId = 0;
    int spawnX = 0;
    int spawnY = 0;
    int respawnTicks = 100;

    bool operator==(const MapNpcSpawnSlot&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("slotIndex", &MapNpcSpawnSlot::slotIndex),
            schema::field("npcId", &MapNpcSpawnSlot::npcId),
            schema::field("spawnX", &MapNpcSpawnSlot::spawnX),
            schema::field("spawnY", &MapNpcSpawnSlot::spawnY),
            schema::field("respawnTicks", &MapNpcSpawnSlot::respawnTicks)
        );
    }
};

struct MapRegion {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.MapRegion"; }

    std::string id;
    std::string name;
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    std::vector<std::string> tags;
    std::string bgmTrackId;
    std::string ambientTrackId;
    std::string weather;

    bool contains(int tileX, int tileY) const noexcept {
        return tileX >= x && tileX < (x + width) && tileY >= y && tileY < (y + height);
    }

    bool operator==(const MapRegion&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &MapRegion::id),
            schema::field("name", &MapRegion::name),
            schema::field("x", &MapRegion::x),
            schema::field("y", &MapRegion::y),
            schema::field("width", &MapRegion::width),
            schema::field("height", &MapRegion::height),
            schema::field("tags", &MapRegion::tags),
            schema::field("bgmTrackId", &MapRegion::bgmTrackId),
            schema::field("ambientTrackId", &MapRegion::ambientTrackId),
            schema::field("weather", &MapRegion::weather)
        );
    }
};

struct MapWalls {
    static constexpr int kMinFaceRows = 1;
    static constexpr int kMaxFaceRows = 3;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.MapWalls"; }

    int faceRows = 2;

    bool operator==(const MapWalls&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("faceRows", &MapWalls::faceRows));
    }
};

struct MapIsland {
    static constexpr int kMinDepthTiles = 1;
    static constexpr int kMaxDepthTiles = 12;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.MapIsland"; }

    std::string soilHex = "#6B4A2E";
    std::string rockHex = "#4A4458";
    int depthTiles = 4;

    static std::vector<std::pair<std::string, std::string>> problems(const MapIsland& i);
    bool operator==(const MapIsland&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("soilHex", &MapIsland::soilHex),
            schema::field("rockHex", &MapIsland::rockHex),
            schema::field("depthTiles", &MapIsland::depthTiles)
        );
    }
};

struct MapGrade {
    static constexpr std::array<const char*, 8> kSides = {
        "north", "north_east", "east", "south_east", "south", "south_west", "west", "north_west"
    };
    static constexpr float kMinShadowLength = 0.1f;
    static constexpr float kMaxShadowLength = 3.0f;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.MapGrade"; }

    std::string keyHex = "#FFD9A0";
    std::string shadowHex = "#5A6B9A";
    float strength = 0.5f;
    std::string lightFrom = "north_west";
    float vignette = 0.3f;
    float shadows = 0.0f;
    float shadowLength = 0.6f;

    static std::vector<std::pair<std::string, std::string>> problems(const MapGrade& g);
    bool operator==(const MapGrade&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("keyHex", &MapGrade::keyHex),
            schema::field("shadowHex", &MapGrade::shadowHex),
            schema::field("strength", &MapGrade::strength),
            schema::field("lightFrom", &MapGrade::lightFrom),
            schema::field("vignette", &MapGrade::vignette),
            schema::field("shadows", &MapGrade::shadows),
            schema::field("shadowLength", &MapGrade::shadowLength)
        );
    }
};

struct MapMotes {
    static constexpr const char* kData = "data";
    static constexpr const char* kEmbers = "embers";
    static constexpr const char* kDust = "dust";
    static constexpr const char* kFireflies = "fireflies";
    static constexpr std::array<const char*, 4> kStyles = {kData, kEmbers, kDust, kFireflies};
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.MapMotes"; }

    std::string style = kData;
    std::string colorHex = "#7FD4FF";
    float density = 0.5f;

    static std::vector<std::pair<std::string, std::string>> problems(const MapMotes& m);
    bool operator==(const MapMotes&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("style", &MapMotes::style),
            schema::field("colorHex", &MapMotes::colorHex),
            schema::field("density", &MapMotes::density)
        );
    }
};

struct MapParallaxLayer {
    static constexpr int kMaxLayers = 8;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.MapParallaxLayer"; }

    std::string asset;
    float scrollX = 0.5f;
    float scrollY = 0.5f;
    float driftX = 0.0f;
    float driftY = 0.0f;
    float alpha = 1.0f;
    bool above = false;
    bool repeatX = true;
    bool repeatY = true;

    static std::vector<std::pair<std::string, std::string>> problems(const MapParallaxLayer& layer);
    bool operator==(const MapParallaxLayer&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("asset", &MapParallaxLayer::asset),
            schema::field("scrollX", &MapParallaxLayer::scrollX),
            schema::field("scrollY", &MapParallaxLayer::scrollY),
            schema::field("driftX", &MapParallaxLayer::driftX),
            schema::field("driftY", &MapParallaxLayer::driftY),
            schema::field("alpha", &MapParallaxLayer::alpha),
            schema::field("above", &MapParallaxLayer::above),
            schema::field("repeatX", &MapParallaxLayer::repeatX),
            schema::field("repeatY", &MapParallaxLayer::repeatY)
        );
    }
};

struct DifficultyTier {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.DifficultyTier"; }

    std::string name;
    int hpPercent = 100;
    int attackPercent = 100;
    int xpPercent = 100;
    int dropRatePercent = 100;
    int minLevel = 1;

    bool operator==(const DifficultyTier&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("name", &DifficultyTier::name),
            schema::field("hpPercent", &DifficultyTier::hpPercent),
            schema::field("attackPercent", &DifficultyTier::attackPercent),
            schema::field("xpPercent", &DifficultyTier::xpPercent),
            schema::field("dropRatePercent", &DifficultyTier::dropRatePercent),
            schema::field("minLevel", &DifficultyTier::minLevel)
        );
    }
};

struct InstanceScaling {
    static constexpr int kMinPercent = 10;
    static constexpr int kMaxDepth = 100;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.InstanceScaling"; }

    int hpPercentPerMember = 60;
    int attackPercentPerMember = 15;
    int xpPercentPerMember = 0;
    int maxMembers = 5;
    bool levelFollowsMembers = false;
    int percentPerLevel = 4;
    int maxLevelShift = 20;
    std::vector<DifficultyTier> tiers;
    std::string tierVariable = "dungeon_tier";
    int percentPerDepth = 0;

    int tierFor(int requested, int averageLevel) const noexcept;
    entity::NpcScale scaleFor(int members, int averageLevel, int npcLevel, int tier = 0, int depth = 1) const noexcept;

    bool operator==(const InstanceScaling&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("hpPercentPerMember", &InstanceScaling::hpPercentPerMember),
            schema::field("attackPercentPerMember", &InstanceScaling::attackPercentPerMember),
            schema::field("xpPercentPerMember", &InstanceScaling::xpPercentPerMember),
            schema::field("maxMembers", &InstanceScaling::maxMembers),
            schema::field("levelFollowsMembers", &InstanceScaling::levelFollowsMembers),
            schema::field("percentPerLevel", &InstanceScaling::percentPerLevel),
            schema::field("maxLevelShift", &InstanceScaling::maxLevelShift),
            schema::field("tiers", &InstanceScaling::tiers),
            schema::field("tierVariable", &InstanceScaling::tierVariable),
            schema::field("percentPerDepth", &InstanceScaling::percentPerDepth)
        );
    }
};

enum class FloorAlgorithm {
    ROOMS_AND_CORRIDORS,
    CELLULAR_CAVES,
    BSP_DUNGEON,
    OPEN_ARENA,
};

struct FloorWallSet {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.FloorWallSet"; }

    TilePlacement top;
    int topColumns = 8;
    TilePlacement face;
    int faceRows = 2;
    std::optional<TilePlacement> shadow = std::nullopt;

    bool operator==(const FloorWallSet&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("top", &FloorWallSet::top),
            schema::field("topColumns", &FloorWallSet::topColumns),
            schema::field("face", &FloorWallSet::face),
            schema::field("faceRows", &FloorWallSet::faceRows),
            schema::field("shadow", &FloorWallSet::shadow)
        );
    }
};

struct FloorShrine {
    static constexpr int kMaxAbove = 3;
    static constexpr float kMinLightRadius = 16.0f;
    static constexpr float kMaxLightRadius = 512.0f;
    static constexpr float kMinLightIntensity = 0.0f;
    static constexpr float kMaxLightIntensity = 1.5f;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.FloorShrine"; }

    int featureNpcId = 0;
    TilePlacement tile;
    std::vector<TilePlacement> above;
    std::string lightHex = "#FFD27A";
    float lightRadiusPixels = 112.0f;
    float lightIntensity = 0.9f;

    static std::vector<std::pair<std::string, std::string>> problems(const FloorShrine& s);
    bool operator==(const FloorShrine&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("featureNpcId", &FloorShrine::featureNpcId),
            schema::field("tile", &FloorShrine::tile),
            schema::field("above", &FloorShrine::above),
            schema::field("lightHex", &FloorShrine::lightHex),
            schema::field("lightRadiusPixels", &FloorShrine::lightRadiusPixels),
            schema::field("lightIntensity", &FloorShrine::lightIntensity)
        );
    }
};

struct WeightedTile {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.WeightedTile"; }

    TilePlacement tile;
    int weight = 1;
    bool standing = false;

    bool operator==(const WeightedTile&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("tile", &WeightedTile::tile),
            schema::field("weight", &WeightedTile::weight),
            schema::field("standing", &WeightedTile::standing)
        );
    }
};

struct WeightedSpawn {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.WeightedSpawn"; }

    int npcId = 0;
    int weight = 1;

    bool operator==(const WeightedSpawn&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("npcId", &WeightedSpawn::npcId),
            schema::field("weight", &WeightedSpawn::weight)
        );
    }
};

struct WeightedLoot {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.WeightedLoot"; }

    int itemId = 0;
    int minAmount = 1;
    int maxAmount = 1;
    int weight = 1;

    bool operator==(const WeightedLoot&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("itemId", &WeightedLoot::itemId),
            schema::field("minAmount", &WeightedLoot::minAmount),
            schema::field("maxAmount", &WeightedLoot::maxAmount),
            schema::field("weight", &WeightedLoot::weight)
        );
    }
};

struct FloorTheme {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.FloorTheme"; }

    std::string name;
    std::optional<TilePlacement> floorTile = std::nullopt;
    std::optional<TilePlacement> wallTile = std::nullopt;
    std::optional<TilePlacement> wallFaceTile = std::nullopt;
    std::optional<FloorWallSet> wallSet = std::nullopt;
    std::optional<std::vector<WeightedTile>> floorVariants = std::nullopt;
    std::optional<TilePlacement> stairsTile = std::nullopt;
    std::optional<std::vector<WeightedTile>> decorations = std::nullopt;
    std::optional<int> decorationChanceBp = std::nullopt;
    std::optional<std::vector<WeightedSpawn>> monsters = std::nullopt;
    std::optional<std::vector<WeightedSpawn>> features = std::nullopt;
    std::optional<std::vector<WeightedLoot>> loot = std::nullopt;
    std::optional<int> bossNpcId = std::nullopt;
    std::optional<std::string> ambientLightHex = std::nullopt;
    std::optional<std::string> bgmTrackId = std::nullopt;
    std::optional<std::string> ambientTrackId = std::nullopt;
    std::optional<WeatherType> weather = std::nullopt;
    std::optional<float> weatherIntensity = std::nullopt;
    std::optional<MapMotes> motes = std::nullopt;
    std::optional<FloorShrine> shrine = std::nullopt;
    std::optional<MapGrade> grade = std::nullopt;

    bool operator==(const FloorTheme&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("name", &FloorTheme::name),
            schema::field("floorTile", &FloorTheme::floorTile),
            schema::field("wallTile", &FloorTheme::wallTile),
            schema::field("wallFaceTile", &FloorTheme::wallFaceTile),
            schema::field("wallSet", &FloorTheme::wallSet),
            schema::field("floorVariants", &FloorTheme::floorVariants),
            schema::field("stairsTile", &FloorTheme::stairsTile),
            schema::field("decorations", &FloorTheme::decorations),
            schema::field("decorationChanceBp", &FloorTheme::decorationChanceBp),
            schema::field("monsters", &FloorTheme::monsters),
            schema::field("features", &FloorTheme::features),
            schema::field("loot", &FloorTheme::loot),
            schema::field("bossNpcId", &FloorTheme::bossNpcId),
            schema::field("ambientLightHex", &FloorTheme::ambientLightHex),
            schema::field("bgmTrackId", &FloorTheme::bgmTrackId),
            schema::field("ambientTrackId", &FloorTheme::ambientTrackId),
            schema::field("weather", &FloorTheme::weather),
            schema::field("weatherIntensity", &FloorTheme::weatherIntensity),
            schema::field("motes", &FloorTheme::motes),
            schema::field("shrine", &FloorTheme::shrine),
            schema::field("grade", &FloorTheme::grade)
        );
    }
};

struct FloorGenerator {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.FloorGenerator"; }

    int width = 40;
    int height = 30;
    FloorAlgorithm algorithm = FloorAlgorithm::ROOMS_AND_CORRIDORS;
    int corridorWidth = 1;
    int caveFillPercent = 45;
    int roomsMin = 5;
    int roomsMax = 8;
    int roomSizeMin = 4;
    int roomSizeMax = 8;
    TilePlacement floorTile{};
    TilePlacement wallTile{1, 1, 0};
    std::optional<TilePlacement> wallFaceTile = std::nullopt;
    std::optional<FloorWallSet> wallSet = std::nullopt;
    std::vector<WeightedTile> floorVariants;
    std::vector<WeightedTile> decorations;
    int decorationChanceBp = 500;
    TilePlacement stairsTile{1, 2, 0};
    std::vector<WeightedSpawn> monsters;
    int monstersPerRoomMin = 0;
    int monstersPerRoomMax = 2;
    std::vector<WeightedLoot> loot;
    int lootMin = 1;
    int lootMax = 3;
    std::string bonusLootVariable;
    int bonusLootMin = 0;
    int bonusLootMax = 0;
    int itemLevel = 1;
    std::vector<WeightedSpawn> features;
    int featuresMin = 0;
    int featuresMax = 1;
    std::optional<FloorShrine> shrine = std::nullopt;
    int bossNpcId = 0;
    int nextMapId = 0;
    int exitMapId = 0;
    int exitX = 0;
    int exitY = 0;
    bool exitAtEntrance = false;
    std::optional<TilePlacement> entranceTile = std::nullopt;
    bool noExitWarp = false;
    int64_t fixedSeed = 0;
    std::vector<FloorTheme> themes;
    std::string themeVariable;

    FloorGenerator withTheme(const FloorTheme& theme) const;
    const FloorTheme* themeFor(int value) const noexcept;

    bool operator==(const FloorGenerator&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("width", &FloorGenerator::width),
            schema::field("height", &FloorGenerator::height),
            schema::field("algorithm", &FloorGenerator::algorithm),
            schema::field("corridorWidth", &FloorGenerator::corridorWidth),
            schema::field("caveFillPercent", &FloorGenerator::caveFillPercent),
            schema::field("roomsMin", &FloorGenerator::roomsMin),
            schema::field("roomsMax", &FloorGenerator::roomsMax),
            schema::field("roomSizeMin", &FloorGenerator::roomSizeMin),
            schema::field("roomSizeMax", &FloorGenerator::roomSizeMax),
            schema::field("floorTile", &FloorGenerator::floorTile),
            schema::field("wallTile", &FloorGenerator::wallTile),
            schema::field("wallFaceTile", &FloorGenerator::wallFaceTile),
            schema::field("wallSet", &FloorGenerator::wallSet),
            schema::field("floorVariants", &FloorGenerator::floorVariants),
            schema::field("decorations", &FloorGenerator::decorations),
            schema::field("decorationChanceBp", &FloorGenerator::decorationChanceBp),
            schema::field("stairsTile", &FloorGenerator::stairsTile),
            schema::field("monsters", &FloorGenerator::monsters),
            schema::field("monstersPerRoomMin", &FloorGenerator::monstersPerRoomMin),
            schema::field("monstersPerRoomMax", &FloorGenerator::monstersPerRoomMax),
            schema::field("loot", &FloorGenerator::loot),
            schema::field("lootMin", &FloorGenerator::lootMin),
            schema::field("lootMax", &FloorGenerator::lootMax),
            schema::field("bonusLootVariable", &FloorGenerator::bonusLootVariable),
            schema::field("bonusLootMin", &FloorGenerator::bonusLootMin),
            schema::field("bonusLootMax", &FloorGenerator::bonusLootMax),
            schema::field("itemLevel", &FloorGenerator::itemLevel),
            schema::field("features", &FloorGenerator::features),
            schema::field("featuresMin", &FloorGenerator::featuresMin),
            schema::field("featuresMax", &FloorGenerator::featuresMax),
            schema::field("shrine", &FloorGenerator::shrine),
            schema::field("bossNpcId", &FloorGenerator::bossNpcId),
            schema::field("nextMapId", &FloorGenerator::nextMapId),
            schema::field("exitMapId", &FloorGenerator::exitMapId),
            schema::field("exitX", &FloorGenerator::exitX),
            schema::field("exitY", &FloorGenerator::exitY),
            schema::field("exitAtEntrance", &FloorGenerator::exitAtEntrance),
            schema::field("entranceTile", &FloorGenerator::entranceTile),
            schema::field("noExitWarp", &FloorGenerator::noExitWarp),
            schema::field("fixedSeed", &FloorGenerator::fixedSeed),
            schema::field("themes", &FloorGenerator::themes),
            schema::field("themeVariable", &FloorGenerator::themeVariable)
        );
    }
};

struct PlacedLoot {
    int x = 0;
    int y = 0;
    int itemId = 0;
    int amount = 0;
    bool operator==(const PlacedLoot&) const = default;
};

struct FloorRoom {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    int centerX() const noexcept { return x + width / 2; }
    int centerY() const noexcept { return y + height / 2; }
    bool contains(int px, int py) const noexcept { return px >= x && px < x + width && py >= y && py < y + height; }
    bool overlaps(const FloorRoom& other, int margin = 1) const noexcept {
        return x - margin < other.x + other.width && other.x - margin < x + width &&
               y - margin < other.y + other.height && other.y - margin < y + height;
    }

    bool operator==(const FloorRoom&) const = default;
};

} // namespace morgana::domain::map

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::map::InstanceOwner> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.map.InstanceOwner"; }
    struct Entry { const char* name; morgana::domain::map::InstanceOwner value; };
    static constexpr std::array<Entry, 2> entries() noexcept {
        using O = morgana::domain::map::InstanceOwner;
        return {{{"PARTY", O::PARTY}, {"GUILD", O::GUILD}}};
    }
};

template <>
struct EnumTraits<morgana::domain::map::MapMoral> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.map.MapMoral"; }
    struct Entry { const char* name; morgana::domain::map::MapMoral value; };
    static constexpr std::array<Entry, 4> entries() noexcept {
        using M = morgana::domain::map::MapMoral;
        return {{
            {"SAFE_ZONE", M::SAFE_ZONE}, {"OPEN_PVP", M::OPEN_PVP},
            {"ARENA", M::ARENA}, {"INSTANCED_DUNGEON", M::INSTANCED_DUNGEON},
        }};
    }
};

template <>
struct EnumTraits<morgana::domain::map::WeatherType> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.map.WeatherType"; }
    struct Entry { const char* name; morgana::domain::map::WeatherType value; };
    static constexpr std::array<Entry, 5> entries() noexcept {
        using W = morgana::domain::map::WeatherType;
        return {{{"NONE", W::NONE}, {"RAIN", W::RAIN}, {"SNOW", W::SNOW}, {"FOG", W::FOG}, {"ASH", W::ASH}}};
    }
};

template <>
struct EnumTraits<morgana::domain::map::FloorAlgorithm> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.map.FloorAlgorithm"; }
    struct Entry { const char* name; morgana::domain::map::FloorAlgorithm value; };
    static constexpr std::array<Entry, 4> entries() noexcept {
        using A = morgana::domain::map::FloorAlgorithm;
        return {{
            {"ROOMS_AND_CORRIDORS", A::ROOMS_AND_CORRIDORS}, {"CELLULAR_CAVES", A::CELLULAR_CAVES},
            {"BSP_DUNGEON", A::BSP_DUNGEON}, {"OPEN_ARENA", A::OPEN_ARENA},
        }};
    }
};

} // namespace morgana::domain::schema
