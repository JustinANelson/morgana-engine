#pragma once

#include "morgana/domain/SchemaReflect.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <tuple>

namespace morgana::domain::spatial {

enum class MapProjection {
    ORTHOGONAL,
    ISOMETRIC,
    HEX,
};

enum class Direction {
    UP,
    DOWN,
    LEFT,
    RIGHT,
    UP_LEFT,
    UP_RIGHT,
    DOWN_LEFT,
    DOWN_RIGHT,
};

inline constexpr std::array<Direction, 4> kCardinalDirections = {
    Direction::UP, Direction::DOWN, Direction::LEFT, Direction::RIGHT
};

inline constexpr std::array<Direction, 8> kAllDirections = {
    Direction::UP, Direction::DOWN, Direction::LEFT, Direction::RIGHT,
    Direction::UP_LEFT, Direction::UP_RIGHT, Direction::DOWN_LEFT, Direction::DOWN_RIGHT
};

inline constexpr int directionDx(Direction d) noexcept {
    switch (d) {
        case Direction::LEFT:
        case Direction::UP_LEFT:
        case Direction::DOWN_LEFT:
            return -1;
        case Direction::RIGHT:
        case Direction::UP_RIGHT:
        case Direction::DOWN_RIGHT:
            return 1;
        case Direction::UP:
        case Direction::DOWN:
            return 0;
    }
    return 0;
}

inline constexpr int directionDy(Direction d) noexcept {
    switch (d) {
        case Direction::UP:
        case Direction::UP_LEFT:
        case Direction::UP_RIGHT:
            return -1;
        case Direction::DOWN:
        case Direction::DOWN_LEFT:
        case Direction::DOWN_RIGHT:
            return 1;
        case Direction::LEFT:
        case Direction::RIGHT:
            return 0;
    }
    return 0;
}

inline constexpr bool directionIsDiagonal(Direction d) noexcept {
    return directionDx(d) != 0 && directionDy(d) != 0;
}

inline constexpr Direction directionOpposite(Direction d) noexcept {
    switch (d) {
        case Direction::UP: return Direction::DOWN;
        case Direction::DOWN: return Direction::UP;
        case Direction::LEFT: return Direction::RIGHT;
        case Direction::RIGHT: return Direction::LEFT;
        case Direction::UP_LEFT: return Direction::DOWN_RIGHT;
        case Direction::UP_RIGHT: return Direction::DOWN_LEFT;
        case Direction::DOWN_LEFT: return Direction::UP_RIGHT;
        case Direction::DOWN_RIGHT: return Direction::UP_LEFT;
    }
    return Direction::DOWN;
}

inline constexpr Direction directionPrimaryCardinal(Direction d) noexcept {
    switch (d) {
        case Direction::UP:
        case Direction::DOWN:
        case Direction::LEFT:
        case Direction::RIGHT:
            return d;
        case Direction::UP_LEFT:
        case Direction::UP_RIGHT:
            return Direction::UP;
        case Direction::DOWN_LEFT:
        case Direction::DOWN_RIGHT:
            return Direction::DOWN;
    }
    return Direction::DOWN;
}

inline constexpr std::optional<Direction> directionFromDelta(int dx, int dy) noexcept {
    if (dx == 0 && dy < 0) return Direction::UP;
    if (dx == 0 && dy > 0) return Direction::DOWN;
    if (dx < 0 && dy == 0) return Direction::LEFT;
    if (dx > 0 && dy == 0) return Direction::RIGHT;
    if (dx < 0 && dy < 0) return Direction::UP_LEFT;
    if (dx > 0 && dy < 0) return Direction::UP_RIGHT;
    if (dx < 0 && dy > 0) return Direction::DOWN_LEFT;
    if (dx > 0 && dy > 0) return Direction::DOWN_RIGHT;
    return std::nullopt;
}

inline constexpr const char* directionName(Direction d) noexcept {
    switch (d) {
        case Direction::UP: return "UP";
        case Direction::DOWN: return "DOWN";
        case Direction::LEFT: return "LEFT";
        case Direction::RIGHT: return "RIGHT";
        case Direction::UP_LEFT: return "UP_LEFT";
        case Direction::UP_RIGHT: return "UP_RIGHT";
        case Direction::DOWN_LEFT: return "DOWN_LEFT";
        case Direction::DOWN_RIGHT: return "DOWN_RIGHT";
    }
    return "DOWN";
}

enum class MovementMode {
    GRID_LOCKED,
    SUB_TILE,
};

struct TileCoord {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.spatial.TileCoord"; }

    int x = 0;
    int y = 0;

    TileCoord step(Direction d, int steps = 1) const noexcept {
        return {x + directionDx(d) * steps, y + directionDy(d) * steps};
    }

    int manhattanDistanceTo(const TileCoord& other) const noexcept {
        return std::abs(x - other.x) + std::abs(y - other.y);
    }

    int chebyshevDistanceTo(const TileCoord& other) const noexcept {
        return std::max(std::abs(x - other.x), std::abs(y - other.y));
    }

    double euclideanDistanceTo(const TileCoord& other) const noexcept {
        return std::hypot(static_cast<double>(x - other.x), static_cast<double>(y - other.y));
    }

    bool operator==(const TileCoord&) const = default;
    bool operator<(const TileCoord& o) const noexcept {
        return (y != o.y) ? (y < o.y) : (x < o.x);
    }

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("x", &TileCoord::x),
            schema::field("y", &TileCoord::y)
        );
    }
};

struct WorldPosition {
    static constexpr int kDefaultTileSize = 32;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.spatial.WorldPosition"; }

    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
    float pixelX = 0.0f;
    float pixelY = 0.0f;
    Direction direction = Direction::DOWN;
    int zLevel = 0;
    float altitudePx = 0.0f;

    TileCoord tileCoord() const noexcept { return {tileX, tileY}; }

    WorldPosition withTile(int newTileX, int newTileY, int tileSize = kDefaultTileSize) const noexcept {
        return withTile(newTileX, newTileY, tileSize, direction);
    }

    WorldPosition withTile(int newTileX, int newTileY, int tileSize, Direction newDirection) const noexcept {
        WorldPosition out = *this;
        out.tileX = newTileX;
        out.tileY = newTileY;
        out.pixelX = static_cast<float>(newTileX * tileSize);
        out.pixelY = static_cast<float>(newTileY * tileSize);
        out.direction = newDirection;
        return out;
    }

    WorldPosition withPixels(float newPixelX, float newPixelY, int tileSize, Direction newDirection) const noexcept {
        WorldPosition out = *this;
        out.tileX = std::max(0, static_cast<int>((newPixelX + static_cast<float>(tileSize) * 0.5f) / static_cast<float>(tileSize)));
        out.tileY = std::max(0, static_cast<int>((newPixelY + static_cast<float>(tileSize) * 0.5f) / static_cast<float>(tileSize)));
        out.pixelX = newPixelX;
        out.pixelY = newPixelY;
        out.direction = newDirection;
        return out;
    }

    static WorldPosition fromTile(int mapId,
                                  int tileX,
                                  int tileY,
                                  Direction direction = Direction::DOWN,
                                  int tileSize = kDefaultTileSize,
                                  int zLevel = 0) noexcept {
        return WorldPosition{
            mapId, tileX, tileY,
            static_cast<float>(tileX * tileSize),
            static_cast<float>(tileY * tileSize),
            direction, zLevel, 0.0f
        };
    }

    bool operator==(const WorldPosition&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &WorldPosition::mapId),
            schema::field("tileX", &WorldPosition::tileX),
            schema::field("tileY", &WorldPosition::tileY),
            schema::field("pixelX", &WorldPosition::pixelX),
            schema::field("pixelY", &WorldPosition::pixelY),
            schema::field("direction", &WorldPosition::direction),
            schema::field("zLevel", &WorldPosition::zLevel),
            schema::field("altitudePx", &WorldPosition::altitudePx)
        );
    }
};

} // namespace morgana::domain::spatial

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::spatial::MapProjection> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.map.MapProjection"; }
    struct Entry {
        const char* name;
        morgana::domain::spatial::MapProjection value;
    };
    static constexpr std::array<Entry, 3> entries() noexcept {
        using P = morgana::domain::spatial::MapProjection;
        return {{{"orthogonal", P::ORTHOGONAL}, {"isometric", P::ISOMETRIC}, {"hex", P::HEX}}};
    }
};

template <>
struct EnumTraits<morgana::domain::spatial::Direction> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.spatial.Direction"; }
    struct Entry {
        const char* name;
        morgana::domain::spatial::Direction value;
    };
    static constexpr std::array<Entry, 8> entries() noexcept {
        using D = morgana::domain::spatial::Direction;
        return {{
            {"UP", D::UP}, {"DOWN", D::DOWN}, {"LEFT", D::LEFT}, {"RIGHT", D::RIGHT},
            {"UP_LEFT", D::UP_LEFT}, {"UP_RIGHT", D::UP_RIGHT},
            {"DOWN_LEFT", D::DOWN_LEFT}, {"DOWN_RIGHT", D::DOWN_RIGHT},
        }};
    }
};

template <>
struct EnumTraits<morgana::domain::spatial::MovementMode> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.spatial.MovementMode"; }
    struct Entry {
        const char* name;
        morgana::domain::spatial::MovementMode value;
    };
    static constexpr std::array<Entry, 2> entries() noexcept {
        using M = morgana::domain::spatial::MovementMode;
        return {{{"GRID_LOCKED", M::GRID_LOCKED}, {"SUB_TILE", M::SUB_TILE}}};
    }
};

} // namespace morgana::domain::schema
