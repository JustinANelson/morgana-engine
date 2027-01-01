#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/content/WorldContentModels.hpp"
#include "morgana/domain/map/MapExtras.hpp"
#include "morgana/domain/map/TileModels.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"

#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace morgana::domain::map {

struct MapCell {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.MapCell"; }

    std::map<MapLayer, TilePlacement> layers;
    TileAttribute attribute;
    std::vector<TileAttribute> extraAttributes;
    int elevation = 0;

    std::vector<TileAttribute> attributes() const;
    bool isBlocked() const noexcept;
    bool isOneWayPlatform() const noexcept;
    bool isLadder() const noexcept;

    template <typename T>
    const T* find() const noexcept {
        if (const T* p = attribute.as<T>()) return p;
        for (const auto& extra : extraAttributes) {
            if (const T* p = extra.as<T>()) return p;
        }
        return nullptr;
    }

    template <typename T>
    bool has() const noexcept { return find<T>() != nullptr; }

    bool operator==(const MapCell&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("layers", &MapCell::layers),
            schema::field("attribute", &MapCell::attribute),
            schema::field("extraAttributes", &MapCell::extraAttributes),
            schema::field("elevation", &MapCell::elevation)
        );
    }
};

struct TileChange {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.TileChange"; }

    int x = 0;
    int y = 0;
    MapCell cell;

    bool operator==(const TileChange&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("x", &TileChange::x),
            schema::field("y", &TileChange::y),
            schema::field("cell", &TileChange::cell)
        );
    }
};

struct MapDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.MapDefinition"; }

    int id = 0;
    std::string name;
    int revision = 1;
    int width = 24;
    int height = 18;
    int tileSize = spatial::WorldPosition::kDefaultTileSize;
    MapMoral moral = MapMoral::SAFE_ZONE;
    std::string bgmTrackId = "town_theme";
    std::string ambientTrackId;
    WeatherType weather = WeatherType::NONE;
    float weatherIntensity = 0.5f;
    std::string ambientLightHex = "#FFFFFF";
    bool isIndoors = false;
    int zoneId = 0;
    bool instanced = false;
    InstanceOwner instanceOwner = InstanceOwner::PARTY;
    MapNeighborLinks neighbors;
    std::vector<MapCell> cells = std::vector<MapCell>(24 * 18);
    std::vector<MapNpcSpawnSlot> npcSpawns;
    std::vector<int> eventIds;
    int schemaVersion = content::ContentSchema::kCurrentVersion;
    std::optional<FloorGenerator> generator = std::nullopt;
    std::optional<InstanceScaling> scaling = std::nullopt;
    std::optional<int> worldX = std::nullopt;
    std::optional<int> worldY = std::nullopt;
    std::optional<MapWalls> walls = std::nullopt;
    std::optional<MapMotes> motes = std::nullopt;
    std::optional<MapIsland> island = std::nullopt;
    std::optional<MapGrade> grade = std::nullopt;
    std::vector<MapRegion> regions;
    std::vector<MapParallaxLayer> parallax;
    spatial::MapProjection projection = spatial::MapProjection::ORTHOGONAL;

    void postFromJson(const schema::Json& j);
    void validate() const;

    bool isInBounds(int x, int y) const noexcept { return x >= 0 && x < width && y >= 0 && y < height; }
    bool isInBounds(const spatial::TileCoord& c) const noexcept { return isInBounds(c.x, c.y); }
    std::vector<MapRegion> regionsAt(int tileX, int tileY) const;
    const MapRegion* regionById(std::string_view regionId) const noexcept;
    int cellIndex(int x, int y) const noexcept { return y * width + x; }
    const MapCell* getCell(int x, int y) const noexcept;
    const MapCell* getCell(const spatial::TileCoord& c) const noexcept { return getCell(c.x, c.y); }
    MapDefinition withCell(int x, int y, const MapCell& newCell, bool bumpRevision = true) const;

    bool supportsZLevel(const spatial::TileCoord& coord, int zLevel) const noexcept;
    bool canTraverse(const spatial::TileCoord& from,
                     const spatial::TileCoord& to,
                     spatial::Direction direction,
                     bool isNpc = false,
                     const std::set<spatial::TileCoord>& unlockedDoors = {},
                     const std::set<spatial::TileCoord>& depletedResources = {},
                     int zLevel = 0,
                     bool zLevelsEnabled = false) const;

    bool operator==(const MapDefinition&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &MapDefinition::id),
            schema::field("name", &MapDefinition::name),
            schema::field("revision", &MapDefinition::revision),
            schema::field("width", &MapDefinition::width),
            schema::field("height", &MapDefinition::height),
            schema::field("tileSize", &MapDefinition::tileSize),
            schema::field("moral", &MapDefinition::moral),
            schema::field("bgmTrackId", &MapDefinition::bgmTrackId),
            schema::field("ambientTrackId", &MapDefinition::ambientTrackId),
            schema::field("weather", &MapDefinition::weather),
            schema::field("weatherIntensity", &MapDefinition::weatherIntensity),
            schema::field("ambientLightHex", &MapDefinition::ambientLightHex),
            schema::field("isIndoors", &MapDefinition::isIndoors),
            schema::field("zoneId", &MapDefinition::zoneId),
            schema::field("instanced", &MapDefinition::instanced),
            schema::field("instanceOwner", &MapDefinition::instanceOwner),
            schema::field("neighbors", &MapDefinition::neighbors),
            schema::field("cells", &MapDefinition::cells),
            schema::field("npcSpawns", &MapDefinition::npcSpawns),
            schema::field("eventIds", &MapDefinition::eventIds),
            schema::field("schemaVersion", &MapDefinition::schemaVersion),
            schema::field("generator", &MapDefinition::generator),
            schema::field("scaling", &MapDefinition::scaling),
            schema::field("worldX", &MapDefinition::worldX),
            schema::field("worldY", &MapDefinition::worldY),
            schema::field("walls", &MapDefinition::walls),
            schema::field("motes", &MapDefinition::motes),
            schema::field("island", &MapDefinition::island),
            schema::field("grade", &MapDefinition::grade),
            schema::field("regions", &MapDefinition::regions),
            schema::field("parallax", &MapDefinition::parallax),
            schema::field("projection", &MapDefinition::projection)
        );
    }
};

} // namespace morgana::domain::map
