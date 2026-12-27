#pragma once

#include "world/MapData.hpp"

#include <functional>
#include <map>
#include <optional>
#include <utility>

namespace morgana::render {

/**
 * The roof tiles of walls that stand up. A map is authored flat: a wall top directly above a wall face is drawn with a
 * rim on its south side. Stood up, the roof covers the face's cells too, so that rim would run across the middle of
 * the roof. This finds, among the tiles the map itself uses, the wall top that joins its true neighbours.
 *
 * A **shape** is which of the 8 neighbours a cell joins: N 1, NE 2, E 4, SE 8, S 16, SW 32, W 64, NW 128. A corner
 * counts only when both sides next to it join (the blob autotile rule). Outside the map joins.
 */
class WallRoofs {
public:
    using CellTest = std::function<bool(int, int)>;

    static int shapeAt(const world::MapDefinition& map, int x, int y, const CellTest& joins);

    /** Learns the map's wall tops. [isWall]: any wall cell; [isFace]: a wall cell that shows a vertical face tile. */
    static WallRoofs learn(const world::MapDefinition& map, const CellTest& isWall, const CellTest& isFace);

    /** The tileset's tile for [shape], or with the same four sides and the closest corners; empty when it has none. */
    std::optional<world::TileRef> find(int tilesetId, int shape) const;

private:
    std::map<std::pair<int, int>, world::TileRef> byShape_; // (tileset, shape) -> the tile used most
};

} // namespace morgana::render
