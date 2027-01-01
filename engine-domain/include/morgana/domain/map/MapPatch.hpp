#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/map/MapDefinition.hpp"
#include "morgana/domain/map/MapExtras.hpp"
#include "morgana/domain/map/TileModels.hpp"

#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <variant>
#include <vector>

namespace morgana::domain::map {

namespace patch_op {

struct Paint {
    static constexpr const char* kType = "paint";
    int mapId = 0;
    int x = 0;
    int y = 0;
    int w = 1;
    int h = 1;
    MapLayer layer = MapLayer::GROUND;
    TilePlacement tile;
    bool operator==(const Paint&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &Paint::mapId),
            schema::field("x", &Paint::x),
            schema::field("y", &Paint::y),
            schema::field("w", &Paint::w),
            schema::field("h", &Paint::h),
            schema::field("layer", &Paint::layer),
            schema::field("tile", &Paint::tile)
        );
    }
};

struct Erase {
    static constexpr const char* kType = "erase";
    int mapId = 0;
    int x = 0;
    int y = 0;
    int w = 1;
    int h = 1;
    std::vector<MapLayer> layers;
    bool operator==(const Erase&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &Erase::mapId),
            schema::field("x", &Erase::x),
            schema::field("y", &Erase::y),
            schema::field("w", &Erase::w),
            schema::field("h", &Erase::h),
            schema::field("layers", &Erase::layers)
        );
    }
};

struct SetAttribute {
    static constexpr const char* kType = "set_attribute";
    int mapId = 0;
    int x = 0;
    int y = 0;
    int w = 1;
    int h = 1;
    TileAttribute attribute;
    bool operator==(const SetAttribute&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &SetAttribute::mapId),
            schema::field("x", &SetAttribute::x),
            schema::field("y", &SetAttribute::y),
            schema::field("w", &SetAttribute::w),
            schema::field("h", &SetAttribute::h),
            schema::field("attribute", &SetAttribute::attribute)
        );
    }
};

struct ClearAttributes {
    static constexpr const char* kType = "clear_attributes";
    int mapId = 0;
    int x = 0;
    int y = 0;
    int w = 1;
    int h = 1;
    bool operator==(const ClearAttributes&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &ClearAttributes::mapId),
            schema::field("x", &ClearAttributes::x),
            schema::field("y", &ClearAttributes::y),
            schema::field("w", &ClearAttributes::w),
            schema::field("h", &ClearAttributes::h)
        );
    }
};

struct CarvePath {
    static constexpr const char* kType = "carve_path";
    int mapId = 0;
    std::vector<std::vector<int>> points;
    int width = 1;
    MapLayer layer = MapLayer::GROUND;
    std::optional<TilePlacement> tile = std::nullopt;
    bool clearBlocked = true;
    bool operator==(const CarvePath&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &CarvePath::mapId),
            schema::field("points", &CarvePath::points),
            schema::field("width", &CarvePath::width),
            schema::field("layer", &CarvePath::layer),
            schema::field("tile", &CarvePath::tile),
            schema::field("clearBlocked", &CarvePath::clearBlocked)
        );
    }
};

struct PlaceNpc {
    static constexpr const char* kType = "place_npc";
    int mapId = 0;
    int npcId = 0;
    int x = 0;
    int y = 0;
    int respawnTicks = 100;
    bool operator==(const PlaceNpc&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &PlaceNpc::mapId),
            schema::field("npcId", &PlaceNpc::npcId),
            schema::field("x", &PlaceNpc::x),
            schema::field("y", &PlaceNpc::y),
            schema::field("respawnTicks", &PlaceNpc::respawnTicks)
        );
    }
};

struct RemoveNpc {
    static constexpr const char* kType = "remove_npc";
    int mapId = 0;
    int slotIndex = 0;
    bool operator==(const RemoveNpc&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &RemoveNpc::mapId),
            schema::field("slotIndex", &RemoveNpc::slotIndex)
        );
    }
};

struct PutRegion {
    static constexpr const char* kType = "put_region";
    int mapId = 0;
    MapRegion region;
    bool operator==(const PutRegion&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &PutRegion::mapId),
            schema::field("region", &PutRegion::region)
        );
    }
};

struct RemoveRegion {
    static constexpr const char* kType = "remove_region";
    int mapId = 0;
    std::string regionId;
    bool operator==(const RemoveRegion&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &RemoveRegion::mapId),
            schema::field("regionId", &RemoveRegion::regionId)
        );
    }
};

struct LinkWarps {
    static constexpr const char* kType = "link_warps";
    int mapId = 0;
    int x = 0;
    int y = 0;
    int toMapId = 0;
    int toX = 0;
    int toY = 0;
    bool oneWay = false;
    int arriveDx = 0;
    int arriveDy = 1;
    bool operator==(const LinkWarps&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &LinkWarps::mapId),
            schema::field("x", &LinkWarps::x),
            schema::field("y", &LinkWarps::y),
            schema::field("toMapId", &LinkWarps::toMapId),
            schema::field("toX", &LinkWarps::toX),
            schema::field("toY", &LinkWarps::toY),
            schema::field("oneWay", &LinkWarps::oneWay),
            schema::field("arriveDx", &LinkWarps::arriveDx),
            schema::field("arriveDy", &LinkWarps::arriveDy)
        );
    }
};

struct ReplaceMap {
    static constexpr const char* kType = "replace_map";
    MapDefinition map;
    bool operator==(const ReplaceMap&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("map", &ReplaceMap::map));
    }
};

} // namespace patch_op

using MapPatchOpVariant = std::variant<
    patch_op::Paint, patch_op::Erase, patch_op::SetAttribute, patch_op::ClearAttributes,
    patch_op::CarvePath, patch_op::PlaceNpc, patch_op::RemoveNpc, patch_op::PutRegion,
    patch_op::RemoveRegion, patch_op::LinkWarps, patch_op::ReplaceMap
>;

struct MapPatchOp {
    static constexpr const char* kDiscriminator = "_type";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.MapPatchOp"; }

    MapPatchOpVariant data;

    MapPatchOp() : data(patch_op::ClearAttributes{}) {}
    template <typename T>
        requires (!std::is_same_v<std::decay_t<T>, MapPatchOp>)
    MapPatchOp(T&& value) : data(std::forward<T>(value)) {}

    const char* typeName() const noexcept;
    int mapId() const noexcept;
    bool operator==(const MapPatchOp&) const = default;
};

struct MapPatch {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.MapPatch"; }

    std::vector<MapPatchOp> ops;
    std::string description;

    bool operator==(const MapPatch&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("ops", &MapPatch::ops),
            schema::field("description", &MapPatch::description)
        );
    }
};

struct MapPatchBounds {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.MapPatchBounds"; }

    int mapId = 0;
    int minX = 0;
    int minY = 0;
    int maxX = 0;
    int maxY = 0;
    int changedTiles = 0;

    bool operator==(const MapPatchBounds&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &MapPatchBounds::mapId),
            schema::field("minX", &MapPatchBounds::minX),
            schema::field("minY", &MapPatchBounds::minY),
            schema::field("maxX", &MapPatchBounds::maxX),
            schema::field("maxY", &MapPatchBounds::maxY),
            schema::field("changedTiles", &MapPatchBounds::changedTiles)
        );
    }
};

struct MapPatchResult {
    std::map<int, MapDefinition> changed;
    std::vector<MapPatchBounds> bounds;
    std::vector<std::string> problems;
    MapPatch undo;

    bool ok() const noexcept { return problems.empty(); }
};

struct MapPatcher {
    static MapPatchResult apply(const std::map<int, MapDefinition>& maps, const MapPatch& patch);
};

} // namespace morgana::domain::map

namespace morgana::domain::schema {

template <>
struct CustomJsonTraits<morgana::domain::map::MapPatchOp> {
    static Json toJson(const morgana::domain::map::MapPatchOp& value);
    static morgana::domain::map::MapPatchOp fromJson(const Json& j);
    static void emitSchema(Json& out, Json& defs);
};

} // namespace morgana::domain::schema
