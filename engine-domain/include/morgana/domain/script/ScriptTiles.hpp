#pragma once

#include "morgana/domain/map/MapDefinition.hpp"
#include "morgana/domain/map/TileModels.hpp"
#include "morgana/domain/map/TilesetAndAutotile.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"

#include <functional>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::domain::script {

struct ScriptTileSnapshot {
    int mapId = 0;
    int x = 0;
    int y = 0;
    std::map<map::MapLayer, map::TilePlacement> layers;
    map::TileAttribute attribute;
    std::set<std::string> tags;
    std::string material;
    bool blocks = false;
    bool edited = false;
    std::vector<map::TileAttribute> extraAttributes;

    static ScriptTileSnapshot of(
        int mapId,
        int x,
        int y,
        const map::MapCell& cell,
        bool edited,
        const std::function<std::optional<map::ResolvedTileProperties>(const map::TilePlacement&)>& propertiesOf
    );
};

struct ScriptTileAttributes {
    static bool isNotSettable(std::string_view type) noexcept;
    static std::string_view typeOf(const map::TileAttribute& attribute) noexcept;
    static nlohmann::json toTree(const map::TileAttribute& attribute);
    static map::TileAttribute fromTree(const nlohmann::json& tree);
};

struct ScriptTileQueries {
    static constexpr int kMaxPathNodes = 65536;
    static constexpr int kDefaultPathNodes = 4096;

    static std::optional<std::vector<spatial::TileCoord>> findPath(
        const map::MapDefinition& map,
        int fromX,
        int fromY,
        int toX,
        int toY,
        int maxNodes,
        const std::function<bool(const spatial::TileCoord&, const spatial::TileCoord&, spatial::Direction)>& canStep
    );

    static bool lineOfSight(
        const map::MapDefinition& map,
        int x0,
        int y0,
        int x1,
        int y1,
        const std::function<bool(int, int)>& opaqueAt
    );
};

} // namespace morgana::domain::script
