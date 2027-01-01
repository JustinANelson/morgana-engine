#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/content/WorldContentModels.hpp"
#include "morgana/domain/map/MapDefinition.hpp"
#include "morgana/domain/map/TileModels.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace morgana::domain::map {

struct StandeeView {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.StandeeView"; }

    int tilesetId = 0;
    int x = 0;
    int y = 0;

    bool operator==(const StandeeView&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("tilesetId", &StandeeView::tilesetId),
            schema::field("x", &StandeeView::x),
            schema::field("y", &StandeeView::y)
        );
    }
};

struct TileProperties {
    static constexpr int kMaxStandeeBasePx = 1024;
    static constexpr int kMaxStandeeTurns = 31;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.TileProperties"; }

    int x = 0;
    int y = 0;
    int width = 1;
    int height = 1;
    std::optional<bool> blocks = std::nullopt;
    std::optional<std::string> material = std::nullopt;
    std::optional<bool> flat = std::nullopt;
    std::optional<int> animationFrames = std::nullopt;
    std::optional<int> animationSpeedMs = std::nullopt;
    std::optional<int> animationFrameStep = std::nullopt;
    std::vector<std::string> tags;
    std::optional<int> moveCost = std::nullopt;
    std::optional<int> standeeBasePx = std::nullopt;
    std::vector<StandeeView> standeeTurns;
    bool animationSpread = false;

    bool operator==(const TileProperties&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("x", &TileProperties::x),
            schema::field("y", &TileProperties::y),
            schema::field("width", &TileProperties::width),
            schema::field("height", &TileProperties::height),
            schema::field("blocks", &TileProperties::blocks),
            schema::field("material", &TileProperties::material),
            schema::field("flat", &TileProperties::flat),
            schema::field("animationFrames", &TileProperties::animationFrames),
            schema::field("animationSpeedMs", &TileProperties::animationSpeedMs),
            schema::field("animationFrameStep", &TileProperties::animationFrameStep),
            schema::field("tags", &TileProperties::tags),
            schema::field("moveCost", &TileProperties::moveCost),
            schema::field("standeeBasePx", &TileProperties::standeeBasePx),
            schema::field("standeeTurns", &TileProperties::standeeTurns),
            schema::field("animationSpread", &TileProperties::animationSpread)
        );
    }
};

struct ResolvedTileProperties {
    bool blocks = false;
    std::string material;
    std::optional<bool> flat = std::nullopt;
    int animationFrames = 1;
    int animationSpeedMs = 250;
    int animationFrameStep = 1;
    std::set<std::string> tags;
    int moveCost = 1;

    ResolvedTileProperties merge(const TileProperties& t) const;
    TilePlacement applyDefaults(const TilePlacement& placement) const;
    bool operator==(const ResolvedTileProperties&) const = default;
};

enum class AutotileLayout { BLOB_47, CARDINAL_16 };

struct AutotileCell {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.AutotileCell"; }

    int mask = 0;
    int x = 0;
    int y = 0;

    bool operator==(const AutotileCell&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mask", &AutotileCell::mask),
            schema::field("x", &AutotileCell::x),
            schema::field("y", &AutotileCell::y)
        );
    }
};

struct AutotileDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.AutotileDefinition"; }

    std::string name;
    AutotileLayout layout = AutotileLayout::BLOB_47;
    int x = 0;
    int y = 0;
    int columns = 0;
    std::vector<AutotileCell> cells;
    std::vector<std::string> joins;
    bool edgesJoin = true;

    std::vector<int> masks() const;
    std::map<int, std::pair<int, int>> pieces() const;
    std::map<std::pair<int, int>, int> maskAt() const;

    bool operator==(const AutotileDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("name", &AutotileDefinition::name),
            schema::field("layout", &AutotileDefinition::layout),
            schema::field("x", &AutotileDefinition::x),
            schema::field("y", &AutotileDefinition::y),
            schema::field("columns", &AutotileDefinition::columns),
            schema::field("cells", &AutotileDefinition::cells),
            schema::field("joins", &AutotileDefinition::joins),
            schema::field("edgesJoin", &AutotileDefinition::edgesJoin)
        );
    }
};

struct TilesetDefinition {
    static constexpr int kMaxSpan = 256;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.TilesetDefinition"; }

    int id = 0;
    std::string name;
    std::string defaultMaterial;
    std::vector<TileProperties> tiles;
    std::vector<AutotileDefinition> autotiles;
    int schemaVersion = content::ContentSchema::kCurrentVersion;

    ResolvedTileProperties propertiesAt(int x, int y) const;
    static bool isValidName(std::string_view name) noexcept;

    bool operator==(const TilesetDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &TilesetDefinition::id),
            schema::field("name", &TilesetDefinition::name),
            schema::field("defaultMaterial", &TilesetDefinition::defaultMaterial),
            schema::field("tiles", &TilesetDefinition::tiles),
            schema::field("autotiles", &TilesetDefinition::autotiles),
            schema::field("schemaVersion", &TilesetDefinition::schemaVersion)
        );
    }
};

class TilesetCatalog {
public:
    TilesetCatalog() = default;
    explicit TilesetCatalog(const std::vector<TilesetDefinition>& definitions);

    bool isEmpty() const noexcept { return byId_.empty(); }
    bool hasAutotiles() const noexcept { return hasAutotiles_; }
    const TilesetDefinition* definition(int tilesetId) const noexcept;
    std::optional<ResolvedTileProperties> propertiesOf(const TilePlacement& placement) const;
    bool blocks(const MapCell& cell) const;
    int moveCost(const MapCell& cell, const std::map<std::string, int>& tagOverrides = {}) const;
    std::pair<MapDefinition, int> withTileCollision(const MapDefinition& map) const;

private:
    std::map<int, TilesetDefinition> byId_;
    std::map<int, std::map<std::pair<int, int>, ResolvedTileProperties>> resolvedById_;
    bool hasAutotiles_ = false;
};

struct Autotiler {
    static constexpr int kN = 1;
    static constexpr int kNE = 2;
    static constexpr int kE = 4;
    static constexpr int kSE = 8;
    static constexpr int kS = 16;
    static constexpr int kSW = 32;
    static constexpr int kW = 64;
    static constexpr int kNW = 128;

    struct Found {
        int tilesetId = 0;
        const AutotileDefinition* autotile = nullptr;
    };

    static int canonicalBlob(int raw) noexcept;
    static const std::vector<int>& blob47Masks();
    static const std::vector<int>& cardinal16Masks();
    static const std::vector<int>& masksOf(AutotileLayout layout);
    static std::optional<Found> autotileOf(const TilePlacement& placement, const TilesetCatalog& catalog);
    static int maskAt(const MapDefinition& map, MapLayer layer, int x, int y, const Found& found, const TilesetCatalog& catalog);
    static std::optional<std::pair<int, int>> pieceFor(const AutotileDefinition& autotile, int mask);
    static MapDefinition retile(const MapDefinition& map, MapLayer layer, const std::vector<std::pair<int, int>>& changed, const TilesetCatalog& catalog);
    static MapDefinition retileAll(const MapDefinition& map, const TilesetCatalog& catalog);
    static std::vector<std::pair<std::string, std::string>> problems(const AutotileDefinition& a);
};

} // namespace morgana::domain::map

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::map::AutotileLayout> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.map.AutotileLayout"; }
    struct Entry { const char* name; morgana::domain::map::AutotileLayout value; };
    static constexpr std::array<Entry, 2> entries() noexcept {
        using L = morgana::domain::map::AutotileLayout;
        return {{{"BLOB_47", L::BLOB_47}, {"CARDINAL_16", L::CARDINAL_16}}};
    }
};

} // namespace morgana::domain::schema
