#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/map/MapDefinition.hpp"

#include <filesystem>
#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace morgana::persistence {

struct MapFileTiles {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.persistence.MapFileTiles"; }
    std::vector<domain::map::TilePlacement> palette;
    std::map<domain::map::MapLayer, std::vector<std::string>> layers;
    std::vector<domain::map::TileAttribute> attributes;
    std::vector<std::string> attributeRows;
    bool operator==(const MapFileTiles&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("palette", &MapFileTiles::palette),
            domain::schema::field("layers", &MapFileTiles::layers),
            domain::schema::field("attributes", &MapFileTiles::attributes),
            domain::schema::field("attributeRows", &MapFileTiles::attributeRows)
        );
    }
};

// Exact port of server-persistence/.../MapFileFormat.kt.
// Compact `tiles` palette + row strings (with `+` extra-attribute stacks); reads legacy `cells` too.
struct MapFileSerializer {
    static nlohmann::json toJson(const domain::map::MapDefinition& map);
    static domain::map::MapDefinition fromJson(const nlohmann::json& j, bool strict = false);
    static std::string encode(const domain::map::MapDefinition& map, int indent = 2);
    static domain::map::MapDefinition decode(std::string_view text, bool strict = false);
};

struct MapFileMigrationResult {
    std::vector<std::filesystem::path> migrated;
    std::vector<std::filesystem::path> alreadyCompact;
    std::map<std::filesystem::path, std::string> failed;
};

struct MapFileMigration {
    static MapFileMigrationResult migrateDirectory(const std::filesystem::path& mapsDir, bool dryRun = false);
};

} // namespace morgana::persistence
