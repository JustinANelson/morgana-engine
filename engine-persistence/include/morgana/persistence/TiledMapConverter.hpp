#pragma once

#include "morgana/domain/map/MapDefinition.hpp"

#include <cstdint>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::persistence {

// Exact port of server-persistence/.../TiledMapConverter.kt.
struct TiledProperty {
    std::string name;
    std::string type = "string";
    nlohmann::json value;
};

struct TiledLayer {
    int id = 0;
    std::string name;
    std::string type = "tilelayer";
    int width = 0;
    int height = 0;
    int x = 0;
    int y = 0;
    float opacity = 1.0f;
    bool visible = true;
    std::optional<std::vector<int64_t>> data = std::nullopt;
};

struct TiledTilesetRef {
    int firstgid = 1;
    std::string name;
    int tilewidth = 32;
    int tileheight = 32;
    int columns = 16;
    int tilecount = 0;
    std::optional<std::string> image = std::nullopt;
    int imagewidth = 0;
    int imageheight = 0;
    int margin = 0;
    int spacing = 0;
    std::optional<std::string> source = std::nullopt;
    std::vector<TiledProperty> properties;
};

struct TiledMapDocument {
    int width = 0;
    int height = 0;
    int tilewidth = 32;
    int tileheight = 32;
    std::string orientation = "orthogonal";
    std::string renderorder = "right-down";
    std::string type = "map";
    std::string version = "1.10";
    bool infinite = false;
    std::vector<TiledLayer> layers;
    std::vector<TiledTilesetRef> tilesets = {TiledTilesetRef{}};
    std::vector<TiledProperty> properties;
};

struct TilesetGrid {
    int tilesetId = 0;
    int columns = 0;
    int rows = 0;
    std::optional<std::string> image = std::nullopt;

    TilesetGrid(int id, int cols, int r, std::optional<std::string> img = std::nullopt)
        : tilesetId(id), columns(cols), rows(r), image(std::move(img)) {
        if (columns <= 0 || rows <= 0) {
            throw std::invalid_argument("tileset " + std::to_string(tilesetId) +
                                        " needs at least one column and row (got " +
                                        std::to_string(columns) + "x" + std::to_string(rows) + ")");
        }
    }
};

struct TiledImportResult {
    domain::map::MapDefinition map;
    std::vector<std::string> warnings;
    bool authoredInTiled = false;
};

struct TiledMapConverter {
    static constexpr int kDefaultTilesetCols = 16;

    static int attributeCode(const domain::map::TileAttribute& attr) noexcept;

    static TiledMapDocument exportToTiled(
        const domain::map::MapDefinition& map,
        int tilesetColumns = kDefaultTilesetCols,
        const std::map<int, TilesetGrid>& tilesets = {},
        int tileArtSize = 0
    );

    static std::string exportToTiledJson(
        const domain::map::MapDefinition& map,
        int tilesetColumns = kDefaultTilesetCols,
        const std::map<int, TilesetGrid>& tilesets = {},
        int tileArtSize = 0
    );

    static TiledImportResult importFromTiledDetailed(
        const TiledMapDocument& doc,
        int tilesetColumns = kDefaultTilesetCols,
        const std::map<int, TilesetGrid>& tilesets = {},
        std::optional<int> expectedTileArtSize = std::nullopt
    );

    static domain::map::MapDefinition importFromTiled(
        const TiledMapDocument& doc,
        int tilesetColumns = kDefaultTilesetCols
    );

    static TiledImportResult importFromTiledJsonDetailed(
        std::string_view jsonStr,
        int tilesetColumns = kDefaultTilesetCols,
        const std::map<int, TilesetGrid>& tilesets = {},
        std::optional<int> expectedTileArtSize = std::nullopt
    );

    static domain::map::MapDefinition importFromTiledJson(
        std::string_view jsonStr,
        int tilesetColumns = kDefaultTilesetCols
    );
};

} // namespace morgana::persistence
