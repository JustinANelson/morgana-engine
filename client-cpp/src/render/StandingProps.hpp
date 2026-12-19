#pragma once

#include <cstdint>
#include <vector>

namespace morgana::world { struct MapDefinition; }

namespace morgana::render {

/**
 * Which tiles of a map stand up when the camera is tilted. Maps lay a tall thing (a tree, a house, a pillar) out the
 * same way: its footprint is a MASK tile on a blocked cell and everything above it (canopy, roof, upper storey) is on a
 * FRINGE layer in the cells above. With the camera tilted those tiles are drawn as an upright card standing on the
 * footprint's front edge instead of lying on the ground.
 *
 * - A **footprint** is a blocked cell with a MASK_1 or MASK_2 tile. Its MASK tiles stand, rooted on its own row.
 * - The FRINGE tiles straight above a footprint stand on that footprint's row.
 * - FRINGE tiles joined to those (a canopy wider than its trunk) stand on the row of the neighbour they join, as long
 *   as that row is not above them.
 * - Every other FRINGE tile (an awning over a road, an arch with no footprint) stays on the ground.
 *
 * Walls (only on a map with `walls`, [world::MapDefinition::wallFaceRows] F): a blocked cell whose only tile is on
 * GROUND (no MASK_1/MASK_2) is wall. Every wall cell is extruded at its own physical tile `(x, y)` to height `F` so
 * north, south, east, west, corner, thin, and pillar walls are all uniformly elevated at every camera yaw. A wall cell
 * within `F` rows above open floor is marked `kWallFace` (its `anchorRow` is the southmost base row of that face so
 * its GROUND face tile maps to the right vertical tier); every other wall cell is marked `kWallTop` (anchored at its
 * own row `y`). If a wall cell also carries a standing prop's `kFringeStands` (e.g. a tall statue right in front of
 * a north wall), the prop's `anchorRow` is preserved and [MapRenderer] draws the wall prism and fringe card separately.
 *
 * Pure and cheap (one pass and a flood fill); [MapRenderer] keeps one per map revision.
 */
struct StandingProps {
    static constexpr std::uint8_t kMaskStands = 1;    // the cell's MASK tiles stand (it is a footprint)
    static constexpr std::uint8_t kFringeStands = 2;  // the cell's FRINGE tiles stand
    static constexpr std::uint8_t kWallFace = 4;      // a wall cell whose GROUND tile is a vertical wall face
    static constexpr std::uint8_t kWallTop = 8;       // a wall cell whose GROUND tile is a lifted wall top (anchorRow: y)
    static constexpr std::uint8_t kWarpStands = 16;   // a warp/stair tile whose MASK stands upright and enlarged
    static constexpr std::uint8_t kElevatedDeck = 32; // non-standing FRINGE_1 horizontal deck/bridge lifted at z=1
    static constexpr std::uint8_t kElevatedCanopy = 64; // non-standing FRINGE_2 overhead canopy lifted at z=2
    static constexpr std::uint8_t kElevatedProp = 128; // MASK_2/FRINGE_2 upright prop standing on a kElevatedDeck dais

    int wallFaceRows = 0; // the map's face height in rows; 0 when its walls lie flat

    int width = 0;
    int height = 0;
    std::vector<int> anchorRow;         // per cell: the row whose front edge it stands on, or -1
    std::vector<std::uint8_t> flags;    // per cell: kMaskStands | kFringeStands

    static StandingProps compute(const world::MapDefinition& map);

    int anchorAt(int x, int y) const {
        if (x < 0 || y < 0 || x >= width || y >= height) return -1;
        return anchorRow[static_cast<std::size_t>(y * width + x)];
    }
    std::uint8_t flagsAt(int x, int y) const {
        if (x < 0 || y < 0 || x >= width || y >= height) return 0;
        return flags[static_cast<std::size_t>(y * width + x)];
    }
};

} // namespace morgana::render
