#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/content/WorldContentModels.hpp"
#include "morgana/domain/event/EventDefinition.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"
#include "morgana/domain/map/MapDefinition.hpp"

#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace morgana::domain::map {

struct MapLandmark {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.MapLandmark"; }

    std::string id;
    std::string kind;
    std::string label;
    int x = 0;
    int y = 0;
    int width = 1;
    int height = 1;
    std::vector<std::string> tags;

    bool operator==(const MapLandmark&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &MapLandmark::id),
            schema::field("kind", &MapLandmark::kind),
            schema::field("label", &MapLandmark::label),
            schema::field("x", &MapLandmark::x),
            schema::field("y", &MapLandmark::y),
            schema::field("width", &MapLandmark::width),
            schema::field("height", &MapLandmark::height),
            schema::field("tags", &MapLandmark::tags)
        );
    }
};

struct MapOpenSite {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.MapOpenSite"; }

    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    std::string nearestLandmark;

    bool operator==(const MapOpenSite&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("x", &MapOpenSite::x),
            schema::field("y", &MapOpenSite::y),
            schema::field("width", &MapOpenSite::width),
            schema::field("height", &MapOpenSite::height),
            schema::field("nearestLandmark", &MapOpenSite::nearestLandmark)
        );
    }
};

struct MapRoute {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.MapRoute"; }

    std::string from;
    std::string to;
    bool reachable = false;
    int steps = 0;
    std::vector<std::vector<int>> waypoints;

    bool operator==(const MapRoute&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("from", &MapRoute::from),
            schema::field("to", &MapRoute::to),
            schema::field("reachable", &MapRoute::reachable),
            schema::field("steps", &MapRoute::steps),
            schema::field("waypoints", &MapRoute::waypoints)
        );
    }
};

struct MapArea {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.MapArea"; }

    int index = 0;
    int tiles = 0;
    std::vector<std::string> landmarks;

    bool operator==(const MapArea&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("index", &MapArea::index),
            schema::field("tiles", &MapArea::tiles),
            schema::field("landmarks", &MapArea::landmarks)
        );
    }
};

struct MapSummary {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.MapSummary"; }

    int mapId = 0;
    std::string name;
    int width = 0;
    int height = 0;
    int openTiles = 0;
    int blockedTiles = 0;
    bool generated = false;
    std::map<std::string, int> neighbors;
    std::vector<MapLandmark> landmarks;
    std::vector<MapArea> areas;
    std::vector<MapOpenSite> openSites;
    std::vector<MapRoute> routes;
    std::vector<std::string> ascii;
    std::string legend;

    bool operator==(const MapSummary&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &MapSummary::mapId),
            schema::field("name", &MapSummary::name),
            schema::field("width", &MapSummary::width),
            schema::field("height", &MapSummary::height),
            schema::field("openTiles", &MapSummary::openTiles),
            schema::field("blockedTiles", &MapSummary::blockedTiles),
            schema::field("generated", &MapSummary::generated),
            schema::field("neighbors", &MapSummary::neighbors),
            schema::field("landmarks", &MapSummary::landmarks),
            schema::field("areas", &MapSummary::areas),
            schema::field("openSites", &MapSummary::openSites),
            schema::field("routes", &MapSummary::routes),
            schema::field("ascii", &MapSummary::ascii),
            schema::field("legend", &MapSummary::legend)
        );
    }
};

struct MapSummaryOptions {
    bool includeAscii = false;
    int maxSites = 6;
    int minSiteSize = 3;
    int maxRoutes = 24;
    int maxLandmarks = 80;
};

struct MapSummaryCatalog {
    std::map<int, MapDefinition> maps;
    std::map<int, content::ShopDefinition> shops;
    std::map<int, content::ResourceDefinition> resources;
    std::map<int, item::ItemDefinition> items;
    std::map<int, content::NpcDefinition> npcs;
    std::map<int, event::EventDefinition> events;
    std::map<int, content::ClassDefinition> classes;
};

struct MapSummarizer {
    static constexpr const char* kLegend =
        "# blocked, . open, W warp, E event, N NPC spawn, $ shop, R resource, D key door, I item spawn, * light";

    static MapSummary summarize(const MapDefinition& map,
                                const MapSummaryCatalog& catalog,
                                const MapSummaryOptions& options = {});
};

} // namespace morgana::domain::map
