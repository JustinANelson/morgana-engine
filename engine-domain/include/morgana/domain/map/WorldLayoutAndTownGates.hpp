#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/map/MapDefinition.hpp"

#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace morgana::domain::map {

struct WorldLayoutDefinition {
    static constexpr int kDefaultMargin = 40;
    static constexpr int kDefaultSeamView = 28;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.WorldLayoutDefinition"; }

    bool enabled = true;
    int neighborMarginTiles = kDefaultMargin;
    int seamViewTiles = kDefaultSeamView;
    bool borderWarnings = true;

    bool operator==(const WorldLayoutDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &WorldLayoutDefinition::enabled),
            schema::field("neighborMarginTiles", &WorldLayoutDefinition::neighborMarginTiles),
            schema::field("seamViewTiles", &WorldLayoutDefinition::seamViewTiles),
            schema::field("borderWarnings", &WorldLayoutDefinition::borderWarnings)
        );
    }
};

struct WorldTile {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.WorldTile"; }

    int x = 0;
    int y = 0;

    bool operator==(const WorldTile&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("x", &WorldTile::x), schema::field("y", &WorldTile::y));
    }
};

struct TileOffset {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.TileOffset"; }

    int x = 0;
    int y = 0;

    bool operator==(const TileOffset&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("x", &TileOffset::x), schema::field("y", &TileOffset::y));
    }
};

struct Crossing {
    const MapDefinition* map = nullptr;
    int tileX = 0;
    int tileY = 0;
    int shiftTilesX = 0;
    int shiftTilesY = 0;
};

class WorldLayout {
public:
    explicit WorldLayout(const std::vector<MapDefinition>& maps);

    bool isEmpty() const noexcept { return placed_.empty(); }
    bool isPlaced(int mapId) const noexcept { return byId_.contains(mapId); }

    const MapDefinition* mapAt(int wx, int wy) const noexcept;
    std::optional<WorldTile> toWorld(int mapId, int tx, int ty) const noexcept;
    std::optional<TileOffset> offsetBetween(int from, int other) const noexcept;
    std::optional<Crossing> crossing(const MapDefinition& from, int tx, int ty) const noexcept;
    std::vector<std::pair<const MapDefinition*, TileOffset>> around(int mapId, int margin) const;
    MapNeighborLinks linksOf(const MapDefinition& map) const;
    std::vector<std::pair<int, int>> overlaps() const;
    std::vector<WorldTile> mismatchedBorderTiles(const MapDefinition& a, const MapDefinition& b) const;

private:
    std::vector<MapDefinition> placed_;
    std::map<int, size_t> byId_;
};

struct TownGateTown {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.TownGateTown"; }

    std::string name;
    int mapId = 0;
    int x = 0;
    int y = 0;

    bool operator==(const TownGateTown&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("name", &TownGateTown::name),
            schema::field("mapId", &TownGateTown::mapId),
            schema::field("x", &TownGateTown::x),
            schema::field("y", &TownGateTown::y)
        );
    }
};

struct TownGates {
    static std::optional<TownGateTown> nearest(const std::map<int, MapDefinition>& maps,
                                               int fromMapId,
                                               const std::vector<TownGateTown>& towns);
};

} // namespace morgana::domain::map
