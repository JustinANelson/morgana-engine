#include "core_tests_decls.hpp"

#include "render/WallRoofs.hpp"

#include <string>
#include <vector>

using namespace morgana;

// '#' wall top, 'F' wall face, '.' floor. Tops carry the tile an autotiler paints on the flat map: srcTileX = shape.
void testWallRoofsJoinOverFaces() {
    const std::vector<std::string> rows = {
        ".........",
        ".#######.",
        ".#######.",
        ".#######.",
        ".#######.",
        ".FFFFFFF.",
        ".FFFFFFF.",
        ".........",
    };
    world::MapDefinition m;
    m.width = 9; m.height = 8; m.tileSize = 32;
    m.cells.resize(72);
    const auto isFace = [&](int x, int y) { return rows[y][x] == 'F'; };
    const auto isWall = [&](int x, int y) { return rows[y][x] != '.'; };
    const auto isTop = [&](int x, int y) { return rows[y][x] == '#'; };
    for (int y = 0; y < 8; ++y) for (int x = 0; x < 9; ++x) {
        const int shape = render::WallRoofs::shapeAt(m, x, y, isTop);
        m.cells[static_cast<std::size_t>(y * 9 + x)].layers[static_cast<int>(world::MapLayer::GROUND)] =
            isTop(x, y) ? world::TileRef{5, shape, 0} : world::TileRef{isFace(x, y) ? 6 : 1, 0, 0};
    }
    const auto roofs = render::WallRoofs::learn(m, isWall, isFace);
    const auto roof = [&](int x, int y) { return roofs.find(5, render::WallRoofs::shapeAt(m, x, y, isWall)); };

    // Flat, the row above the face ends in a south rim. Stood up it goes on over the face, at the edges as in the middle.
    assert(render::WallRoofs::shapeAt(m, 1, 4, isTop) == (1 | 2 | 4));
    assert(roof(1, 4)->srcTileX == (1 | 2 | 4 | 8 | 16));       // west edge: only the west rim is left
    assert(roof(7, 4)->srcTileX == (1 | 16 | 32 | 64 | 128));   // east edge
    assert(roof(4, 4)->srcTileX == 255);                        // middle: plain
    assert(roof(1, 5)->srcTileX == roof(1, 4)->srcTileX);       // over the upper face row
    assert(roof(1, 6)->srcTileX == (1 | 2 | 4));                // the true south-west corner keeps both rims
    assert(roof(4, 6)->srcTileX == (1 | 2 | 4 | 64 | 128));     // the true south edge
    assert(roof(1, 1)->srcTileX == (4 | 8 | 16));               // the north side is as it was

    // Off by corners only: the closest tile. No tile with the same four sides, or another tileset: none.
    assert(roofs.find(5, 1 | 4 | 16 | 64)->srcTileX == 255);
    assert(!roofs.find(5, 0).has_value() && !roofs.find(9, 255).has_value());
    // Outside the map joins.
    assert(render::WallRoofs::shapeAt(m, 0, 0, [](int, int) { return false; }) == (1 | 64 | 128));
}
