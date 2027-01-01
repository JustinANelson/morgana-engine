#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

namespace morgana::domain::map {

enum class MapLayer {
    GROUND = 0,
    MASK_1 = 1,
    MASK_2 = 2,
    FRINGE_1 = 3,
    FRINGE_2 = 4,
    ROOF = 5,
};

inline constexpr std::array<MapLayer, 6> kAllMapLayers = {
    MapLayer::GROUND, MapLayer::MASK_1, MapLayer::MASK_2,
    MapLayer::FRINGE_1, MapLayer::FRINGE_2, MapLayer::ROOF,
};

inline constexpr int mapLayerRenderOrder(MapLayer layer) noexcept {
    return static_cast<int>(layer);
}

inline constexpr bool mapLayerAboveEntities(MapLayer layer) noexcept {
    return static_cast<int>(layer) >= 3;
}

enum class AutotileMode {
    NONE,
    RMXP_47,
    RMVX_16,
    ANIMATED_3_FRAME,
    WATERFALL,
};

struct TilePlacement {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.TilePlacement"; }

    int tilesetId = 1;
    int srcTileX = 0;
    int srcTileY = 0;
    AutotileMode autotileMode = AutotileMode::NONE;
    int animationFrames = 1;
    int animationSpeedMs = 250;
    int roofGroupId = 0;
    int animationFrameStep = 1;
    bool flipX = false;
    bool flipY = false;
    int rotation = 0;

    bool operator==(const TilePlacement&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("tilesetId", &TilePlacement::tilesetId),
            schema::field("srcTileX", &TilePlacement::srcTileX),
            schema::field("srcTileY", &TilePlacement::srcTileY),
            schema::field("autotileMode", &TilePlacement::autotileMode),
            schema::field("animationFrames", &TilePlacement::animationFrames),
            schema::field("animationSpeedMs", &TilePlacement::animationSpeedMs),
            schema::field("roofGroupId", &TilePlacement::roofGroupId),
            schema::field("animationFrameStep", &TilePlacement::animationFrameStep),
            schema::field("flipX", &TilePlacement::flipX),
            schema::field("flipY", &TilePlacement::flipY),
            schema::field("rotation", &TilePlacement::rotation)
        );
    }
};

enum class VitalType { HP, MP, SP };

namespace tile_attr {

struct None {
    static constexpr const char* kType = "none";
    bool operator==(const None&) const = default;
    static constexpr auto schemaFields() noexcept { return std::tuple<>{}; }
};

struct Blocked {
    static constexpr const char* kType = "blocked";
    bool operator==(const Blocked&) const = default;
    static constexpr auto schemaFields() noexcept { return std::tuple<>{}; }
};

struct DirectionalBlock {
    static constexpr const char* kType = "dir_block";
    bool blockUp = false;
    bool blockDown = false;
    bool blockLeft = false;
    bool blockRight = false;

    bool isExitBlocked(spatial::Direction direction) const noexcept {
        using D = spatial::Direction;
        switch (direction) {
            case D::UP: return blockUp;
            case D::DOWN: return blockDown;
            case D::LEFT: return blockLeft;
            case D::RIGHT: return blockRight;
            case D::UP_LEFT: return blockUp || blockLeft;
            case D::UP_RIGHT: return blockUp || blockRight;
            case D::DOWN_LEFT: return blockDown || blockLeft;
            case D::DOWN_RIGHT: return blockDown || blockRight;
        }
        return false;
    }

    bool isEntryBlockedFrom(spatial::Direction moveDirection) const noexcept {
        return isExitBlocked(spatial::directionOpposite(moveDirection));
    }

    bool operator==(const DirectionalBlock&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("blockUp", &DirectionalBlock::blockUp),
            schema::field("blockDown", &DirectionalBlock::blockDown),
            schema::field("blockLeft", &DirectionalBlock::blockLeft),
            schema::field("blockRight", &DirectionalBlock::blockRight)
        );
    }
};

struct Warp {
    static constexpr const char* kType = "warp";
    int targetMapId = 0;
    int targetX = 0;
    int targetY = 0;
    std::optional<spatial::Direction> targetDirection = std::nullopt;
    bool operator==(const Warp&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("targetMapId", &Warp::targetMapId),
            schema::field("targetX", &Warp::targetX),
            schema::field("targetY", &Warp::targetY),
            schema::field("targetDirection", &Warp::targetDirection)
        );
    }
};

struct ItemSpawn {
    static constexpr const char* kType = "item_spawn";
    int itemId = 0;
    int amount = 1;
    int respawnTicks = 200;
    bool operator==(const ItemSpawn&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("itemId", &ItemSpawn::itemId),
            schema::field("amount", &ItemSpawn::amount),
            schema::field("respawnTicks", &ItemSpawn::respawnTicks)
        );
    }
};

struct NpcAvoid {
    static constexpr const char* kType = "npc_avoid";
    bool operator==(const NpcAvoid&) const = default;
    static constexpr auto schemaFields() noexcept { return std::tuple<>{}; }
};

struct KeyDoor {
    static constexpr const char* kType = "key_door";
    int keyItemId = 0;
    bool consumeKey = false;
    int unlockDurationTicks = 100;
    bool operator==(const KeyDoor&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("keyItemId", &KeyDoor::keyItemId),
            schema::field("consumeKey", &KeyDoor::consumeKey),
            schema::field("unlockDurationTicks", &KeyDoor::unlockDurationTicks)
        );
    }
};

struct ResourceNode {
    static constexpr const char* kType = "resource_node";
    int resourceId = 0;
    bool operator==(const ResourceNode&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("resourceId", &ResourceNode::resourceId));
    }
};

struct ShopTile {
    static constexpr const char* kType = "shop";
    int shopId = 0;
    bool operator==(const ShopTile&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("shopId", &ShopTile::shopId));
    }
};

struct BankTile {
    static constexpr const char* kType = "bank";
    bool operator==(const BankTile&) const = default;
    static constexpr auto schemaFields() noexcept { return std::tuple<>{}; }
};

struct HealTrap {
    static constexpr const char* kType = "heal_trap";
    VitalType vitalType = VitalType::HP;
    int amount = 10;
    bool isTrapDamage = false;
    int intervalTicks = 20;
    int animationId = 0;
    bool operator==(const HealTrap&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("vitalType", &HealTrap::vitalType),
            schema::field("amount", &HealTrap::amount),
            schema::field("isTrapDamage", &HealTrap::isTrapDamage),
            schema::field("intervalTicks", &HealTrap::intervalTicks),
            schema::field("animationId", &HealTrap::animationId)
        );
    }
};

struct Slide {
    static constexpr const char* kType = "slide";
    spatial::Direction direction = spatial::Direction::DOWN;
    bool operator==(const Slide&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("direction", &Slide::direction));
    }
};

struct LightSource {
    static constexpr const char* kType = "light_source";
    float radiusPixels = 128.0f;
    std::string colorHex = "#FFAA44";
    float intensity = 0.85f;
    bool flicker = true;
    bool operator==(const LightSource&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("radiusPixels", &LightSource::radiusPixels),
            schema::field("colorHex", &LightSource::colorHex),
            schema::field("intensity", &LightSource::intensity),
            schema::field("flicker", &LightSource::flicker)
        );
    }
};

struct SoundEmitter {
    static constexpr const char* kType = "sound_emitter";
    std::string soundId;
    int radiusTiles = 8;
    int intervalTicks = 60;
    bool operator==(const SoundEmitter&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("soundId", &SoundEmitter::soundId),
            schema::field("radiusTiles", &SoundEmitter::radiusTiles),
            schema::field("intervalTicks", &SoundEmitter::intervalTicks)
        );
    }
};

struct ZGateway {
    static constexpr const char* kType = "z_gateway";
    int targetZ = 1;
    std::optional<spatial::Direction> direction = std::nullopt;
    bool operator==(const ZGateway&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("targetZ", &ZGateway::targetZ),
            schema::field("direction", &ZGateway::direction)
        );
    }
};

struct ZBlock {
    static constexpr const char* kType = "z_block";
    int zLevel = 0;
    bool operator==(const ZBlock&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("zLevel", &ZBlock::zLevel));
    }
};

struct GrappleAnchor {
    static constexpr const char* kType = "grapple_anchor";
    bool operator==(const GrappleAnchor&) const = default;
    static constexpr auto schemaFields() noexcept { return std::tuple<>{}; }
};

struct TallGrass {
    static constexpr const char* kType = "tall_grass";
    std::string colorHex = "#3E8E41";
    std::string tipColorHex = "#74C365";
    float swayStrength = 1.0f;
    std::string rustleSoundId;
    bool operator==(const TallGrass&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("colorHex", &TallGrass::colorHex),
            schema::field("tipColorHex", &TallGrass::tipColorHex),
            schema::field("swayStrength", &TallGrass::swayStrength),
            schema::field("rustleSoundId", &TallGrass::rustleSoundId)
        );
    }
};

struct ShallowWater {
    static constexpr const char* kType = "shallow_water";
    std::string colorHex = "#3A8EC2";
    std::string foamColorHex = "#BCE8FF";
    float rippleStrength = 1.0f;
    std::string splashSoundId;
    bool operator==(const ShallowWater&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("colorHex", &ShallowWater::colorHex),
            schema::field("foamColorHex", &ShallowWater::foamColorHex),
            schema::field("rippleStrength", &ShallowWater::rippleStrength),
            schema::field("splashSoundId", &ShallowWater::splashSoundId)
        );
    }
};

struct OneWayPlatform {
    static constexpr const char* kType = "one_way_platform";
    bool operator==(const OneWayPlatform&) const = default;
    static constexpr auto schemaFields() noexcept { return std::tuple<>{}; }
};

struct Ladder {
    static constexpr const char* kType = "ladder";
    bool operator==(const Ladder&) const = default;
    static constexpr auto schemaFields() noexcept { return std::tuple<>{}; }
};

} // namespace tile_attr

using TileAttributeVariant = std::variant<
    tile_attr::None, tile_attr::Blocked, tile_attr::DirectionalBlock, tile_attr::Warp,
    tile_attr::ItemSpawn, tile_attr::NpcAvoid, tile_attr::KeyDoor, tile_attr::ResourceNode,
    tile_attr::ShopTile, tile_attr::BankTile, tile_attr::HealTrap, tile_attr::Slide,
    tile_attr::LightSource, tile_attr::SoundEmitter, tile_attr::ZGateway, tile_attr::ZBlock,
    tile_attr::GrappleAnchor, tile_attr::TallGrass, tile_attr::ShallowWater,
    tile_attr::OneWayPlatform, tile_attr::Ladder
>;

struct TileAttribute {
    static constexpr const char* kDiscriminator = "_type";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.map.TileAttribute"; }

    TileAttributeVariant data;

    TileAttribute() : data(tile_attr::None{}) {}
    template <typename T>
        requires (!std::is_same_v<std::decay_t<T>, TileAttribute>)
    TileAttribute(T&& value) : data(std::forward<T>(value)) {}

    const char* typeName() const noexcept;
    size_t typeIndex() const noexcept { return data.index(); }

    template <typename T>
    bool is() const noexcept { return std::holds_alternative<T>(data); }

    template <typename T>
    const T* as() const noexcept { return std::get_if<T>(&data); }

    bool operator==(const TileAttribute&) const = default;
};

struct TileTransform {
    static constexpr std::array<int, 4> kRotations = {0, 90, 180, 270};
    static constexpr int64_t kTiledFlipH = 0x80000000LL;
    static constexpr int64_t kTiledFlipV = 0x40000000LL;
    static constexpr int64_t kTiledFlipD = 0x20000000LL;

    struct Matrix {
        int a = 1;
        int b = 0;
        int c = 0;
        int d = 1;

        Matrix then(const Matrix& next) const noexcept {
            return Matrix{
                next.a * a + next.b * c, next.a * b + next.b * d,
                next.c * a + next.d * c, next.c * b + next.d * d
            };
        }

        bool operator==(const Matrix&) const = default;
        bool operator<(const Matrix& o) const noexcept {
            return std::tie(a, b, c, d) < std::tie(o.a, o.b, o.c, o.d);
        }
    };

    struct Spelling {
        bool flipX = false;
        int rotation = 0;
        bool operator==(const Spelling&) const = default;
    };

    static Matrix matrix(bool flipX, bool flipY, int rotation) noexcept;
    static Matrix matrix(const TilePlacement& p) noexcept;
    static Spelling spellingOf(const Matrix& m);
    static TilePlacement normalized(const TilePlacement& p);
    static bool isIdentity(const TilePlacement& p) noexcept;
    static Spelling fromTiledFlags(int64_t gid);
    static int64_t tiledFlags(const TilePlacement& p);
    static std::vector<std::pair<std::string, std::string>> problems(const TilePlacement& p);
};

struct TileAnimation {
    static constexpr int kMaxFrames = 32;
    static constexpr int kMinSpeedMs = 16;
    static constexpr int kMaxSpeedMs = 60'000;
    static constexpr int kMaxFrameStep = 64;

    static bool isAnimated(const TilePlacement& p) noexcept;
    static int frameAt(const TilePlacement& p, int64_t elapsedMs) noexcept;
    static std::pair<int, int> sourceAt(const TilePlacement& p, int64_t elapsedMs) noexcept;
    static int lastFrameColumn(const TilePlacement& p) noexcept;
    static std::vector<std::pair<std::string, std::string>> problems(const TilePlacement& p);
};

} // namespace morgana::domain::map

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::map::MapLayer> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.map.MapLayer"; }
    struct Entry { const char* name; morgana::domain::map::MapLayer value; };
    static constexpr std::array<Entry, 6> entries() noexcept {
        using L = morgana::domain::map::MapLayer;
        return {{
            {"GROUND", L::GROUND}, {"MASK_1", L::MASK_1}, {"MASK_2", L::MASK_2},
            {"FRINGE_1", L::FRINGE_1}, {"FRINGE_2", L::FRINGE_2}, {"ROOF", L::ROOF},
        }};
    }
};

template <>
struct EnumTraits<morgana::domain::map::AutotileMode> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.map.AutotileMode"; }
    struct Entry { const char* name; morgana::domain::map::AutotileMode value; };
    static constexpr std::array<Entry, 5> entries() noexcept {
        using M = morgana::domain::map::AutotileMode;
        return {{
            {"NONE", M::NONE}, {"RMXP_47", M::RMXP_47}, {"RMVX_16", M::RMVX_16},
            {"ANIMATED_3_FRAME", M::ANIMATED_3_FRAME}, {"WATERFALL", M::WATERFALL},
        }};
    }
};

template <>
struct EnumTraits<morgana::domain::map::VitalType> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.map.VitalType"; }
    struct Entry { const char* name; morgana::domain::map::VitalType value; };
    static constexpr std::array<Entry, 3> entries() noexcept {
        using V = morgana::domain::map::VitalType;
        return {{{"HP", V::HP}, {"MP", V::MP}, {"SP", V::SP}}};
    }
};

template <>
struct CustomJsonTraits<morgana::domain::map::TileAttribute> {
    static Json toJson(const morgana::domain::map::TileAttribute& value);
    static morgana::domain::map::TileAttribute fromJson(const Json& j);
    static void emitSchema(Json& out, Json& defs);
};

} // namespace morgana::domain::schema
