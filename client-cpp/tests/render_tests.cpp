#include "core_tests_decls.hpp"

void testTiltProjection() {
    render::TiltProjection p;
    p.t = 0.85f; p.c = 0.7f; p.screenH = 720.0f;
    p.flatPivotX = 900.0f; p.flatPivotY = 1500.0f;
    p.screenPivotX = 640.0f; p.screenPivotY = 432.0f;
    float x = 0.0f, y = 0.0f;
    p.project(900.0f, 1500.0f, x, y);
    assert(std::fabs(x - 640.0f) < 0.01f && std::fabs(y - 432.0f) < 0.01f); // the focus stays put
    assert(p.scaleAt(1000.0f) < 1.0f && p.scaleAt(1800.0f) > 1.0f);        // far is smaller, near is bigger
    // Straight lines stay straight (a homography): three points on a slanted flat line stay collinear.
    float ax, ay, bx, by, cx, cy;
    p.project(500.0f, 1000.0f, ax, ay);
    p.project(700.0f, 1300.0f, bx, by);
    p.project(900.0f, 1600.0f, cx, cy);
    assert(std::fabs((bx - ax) * (cy - ay) - (by - ay) * (cx - ax)) < 0.5f);
    // unproject is the inverse, near and far.
    for (float fy : {300.0f, 1200.0f, 1500.0f, 2000.0f}) {
        float sx, sy, rx, ry;
        p.project(1234.0f, fy, sx, sy);
        assert(p.unproject(sx, sy, rx, ry));
        assert(std::fabs(rx - 1234.0f) < 0.05f && std::fabs(ry - fy) < 0.05f);
    }
    // Above the horizon there is no ground.
    float hx, hy;
    assert(!p.unproject(640.0f, -5000.0f, hx, hy));

    // Yaw rotation: pivot stays put, project/unproject round-trips, depth scaling & face culling follow yaw.
    constexpr float kPi = 3.14159265359f;
    for (float yaw : {0.0f, kPi * 0.25f, kPi * 0.5f, kPi, -kPi * 0.5f}) {
        p.setYaw(yaw);
        float px = 0.0f, py = 0.0f;
        p.project(p.flatPivotX, p.flatPivotY, px, py);
        assert(std::fabs(px - p.screenPivotX) < 0.01f && std::fabs(py - p.screenPivotY) < 0.01f);

        for (float ox : {-300.0f, 0.0f, 250.0f}) {
            for (float oy : {-400.0f, 0.0f, 220.0f}) {
                float sx = 0.0f, sy = 0.0f, rx = 0.0f, ry = 0.0f;
                p.project(p.flatPivotX + ox, p.flatPivotY + oy, sx, sy);
                assert(p.unproject(sx, sy, rx, ry));
                assert(std::fabs(rx - (p.flatPivotX + ox)) < 0.1f && std::fabs(ry - (p.flatPivotY + oy)) < 0.1f);
            }
        }
        // Moving ahead along (sinY, -cosY) shrinks scale (< 1); moving behind grows scale (> 1).
        assert(p.scaleAt(p.flatPivotX + p.sinY * 300.0f, p.flatPivotY - p.cosY * 300.0f) < 1.0f);
        assert(p.scaleAt(p.flatPivotX - p.sinY * 200.0f, p.flatPivotY + p.cosY * 200.0f) > 1.0f);
    }
    p.setYaw(0.0f);
    assert(p.faceVisible(p.flatPivotX, p.flatPivotY, 0.0f, 1.0f));
    assert(!p.faceVisible(p.flatPivotX, p.flatPivotY, 0.0f, -1.0f));
    p.setYaw(kPi);
    assert(!p.faceVisible(p.flatPivotX, p.flatPivotY, 0.0f, 1.0f));
    assert(p.faceVisible(p.flatPivotX, p.flatPivotY, 0.0f, -1.0f));
}

void testStandingProps() {
    // A 5 x 6 map: a tree with a trunk footprint at (2,4) and a three-wide canopy on rows 1-3 (the side columns have no
    // footprint), a lone blocked rock at (0,5), an awning at (4,0) with no footprint, and a fringe tile at (1,5) below
    // the tree's row that must not join it.
    world::MapDefinition m;
    m.width = 5; m.height = 6; m.tileSize = 32;
    m.cells.resize(30);
    auto at = [&](int x, int y) -> world::MapCell& { return m.cells[static_cast<std::size_t>(y * 5 + x)]; };
    const world::TileRef t{1, 0, 0};
    const int MASK = static_cast<int>(world::MapLayer::MASK_1);
    const int FR = static_cast<int>(world::MapLayer::FRINGE_1);
    at(2, 4).layers[MASK] = t; at(2, 4).blocked = true;
    for (int y = 1; y <= 3; ++y) for (int x = 1; x <= 3; ++x) at(x, y).layers[FR] = t;
    at(0, 5).layers[MASK] = t; at(0, 5).blocked = true;
    at(4, 0).layers[FR] = t;
    at(1, 4).layers[FR] = t; // joins the canopy at (1,3) on the trunk's own row
    at(1, 5).layers[FR] = t; // below the anchor row: never joins
    const auto sp = render::StandingProps::compute(m);
    assert(sp.anchorAt(2, 4) == 4 && (sp.flagsAt(2, 4) & render::StandingProps::kMaskStands));
    for (int y = 1; y <= 3; ++y) for (int x = 1; x <= 3; ++x) {
        assert(sp.anchorAt(x, y) == 4);
        assert(sp.flagsAt(x, y) & render::StandingProps::kFringeStands);
    }
    assert(sp.anchorAt(1, 4) == 4);                 // same row as the footprint: stands at ground level
    assert(sp.anchorAt(1, 5) == -1);                // in front of the footprint: lies on the ground
    assert(sp.anchorAt(0, 5) == 5 && sp.flagsAt(0, 5) == render::StandingProps::kMaskStands);
    assert(sp.anchorAt(4, 0) == -1 && sp.flagsAt(4, 0) == 0); // no footprint: stays flat
    assert(sp.anchorAt(-1, 0) == -1 && sp.anchorAt(9, 9) == -1);

    // Two props stacked in one column keep their own rows.
    world::MapDefinition s2;
    s2.width = 1; s2.height = 5; s2.tileSize = 32;
    s2.cells.resize(5);
    s2.cells[0].layers[FR] = t;
    s2.cells[1].layers[MASK] = t; s2.cells[1].blocked = true; s2.cells[1].layers[FR] = t;
    s2.cells[2].layers[FR] = t;
    s2.cells[3].layers[FR] = t;
    s2.cells[4].layers[MASK] = t; s2.cells[4].blocked = true;
    const auto sp2 = render::StandingProps::compute(s2);
    assert(sp2.anchorAt(0, 4) == 4 && sp2.anchorAt(0, 3) == 4 && sp2.anchorAt(0, 2) == 4);
    assert(sp2.anchorAt(0, 1) == 1 && sp2.anchorAt(0, 0) == 1);

    // Walls (faceRows 2): a 1 x 7 column, wall on rows 0-4 and floor on 5-6. Rows 3-4 are the face (base 4), rows 0-2
    // are tops anchored at their own physical row y (never shifted south by +F). Without `walls` nothing about them stands.
    world::MapDefinition wm;
    wm.width = 1; wm.height = 7; wm.tileSize = 32;
    wm.cells.resize(7);
    const int GR = static_cast<int>(world::MapLayer::GROUND);
    for (int y = 0; y < 7; ++y) { wm.cells[static_cast<std::size_t>(y)].layers[GR] = t; wm.cells[static_cast<std::size_t>(y)].blocked = y < 5; }
    assert(render::StandingProps::compute(wm).flagsAt(0, 3) == 0);
    wm.wallFaceRows = 2;
    const auto sw = render::StandingProps::compute(wm);
    assert(sw.wallFaceRows == 2);
    assert(sw.flagsAt(0, 4) == render::StandingProps::kWallFace && sw.anchorAt(0, 4) == 4);
    assert(sw.flagsAt(0, 3) == render::StandingProps::kWallFace && sw.anchorAt(0, 3) == 4);
    for (int y = 0; y <= 2; ++y) assert(sw.flagsAt(0, y) == render::StandingProps::kWallTop && sw.anchorAt(0, y) == y);
    assert(sw.flagsAt(0, 5) == 0 && sw.flagsAt(0, 6) == 0);
    // A blocked cell with a MASK tile is a prop footprint, not wall.
    wm.cells[4].layers[MASK] = t;
    const auto sw2 = render::StandingProps::compute(wm);
    assert(sw2.flagsAt(0, 4) == render::StandingProps::kMaskStands);
    assert(sw2.flagsAt(0, 3) == render::StandingProps::kWallTop && sw2.anchorAt(0, 3) == 3); // its base is no longer wall

    // Regression: dungeon walls on all sides (north, south, east, west, corners, 1-tile/2-tile thin walls, pillars,
    // and walls behind a standing prop whose FRINGE hangs over them) must all stay elevated at their physical tile
    // coordinates (no flat south-wall strips, no out-of-bounds anchors, no clobbered prop fringe anchors).
    {
        world::MapDefinition dm;
        dm.width = 12; dm.height = 12; dm.tileSize = 32; dm.wallFaceRows = 2;
        dm.cells.resize(144);
        auto dat = [&](int dx, int dy) -> world::MapCell& { return dm.cells[static_cast<std::size_t>(dy * 12 + dx)]; };
        for (int dy = 0; dy < 12; ++dy) {
            for (int dx = 0; dx < 12; ++dx) {
                dat(dx, dy).layers[GR] = t;
                dat(dx, dy).blocked = true;
            }
        }
        // Carve north room (2..9, 3..5) and south room (2..9, 8..9) separated by a 2-tile wall (y=6..7) with a
        // 1-tile thin section at x=2..3 (y=6 carved) and a 1x1 pillar at (5,4).
        for (int dy = 3; dy <= 5; ++dy) for (int dx = 2; dx <= 9; ++dx) dat(dx, dy).blocked = false;
        for (int dy = 8; dy <= 9; ++dy) for (int dx = 2; dx <= 9; ++dx) dat(dx, dy).blocked = false;
        dat(2, 6).blocked = false; dat(3, 6).blocked = false; // leaves 1-tile thin wall at (2..3, 7)
        dat(5, 4).blocked = true; // 1x1 pillar
        // Standing prop (shrine) at (7, 3) against north wall with FRINGE_1 hanging over wall cells (7, 2) and (7, 1).
        dat(7, 3).blocked = true;
        dat(7, 3).layers[MASK] = t;
        dat(7, 2).layers[FR] = t;
        dat(7, 1).layers[FR] = t;

        const auto dsw = render::StandingProps::compute(dm);
        for (int dy = 0; dy < 12; ++dy) {
            for (int dx = 0; dx < 12; ++dx) {
                const auto& cell = dat(dx, dy);
                const bool wallCell = cell.blocked && !cell.layers[MASK].has_value();
                const std::uint8_t fl = dsw.flagsAt(dx, dy);
                if (wallCell) {
                    assert((fl & (render::StandingProps::kWallFace | render::StandingProps::kWallTop)) != 0);
                    const int anc = dsw.anchorAt(dx, dy);
                    assert(anc >= 0 && anc < dm.height);
                    if ((fl & render::StandingProps::kWallTop) && !(fl & render::StandingProps::kFringeStands)) {
                        assert(anc == dy);
                    }
                } else {
                    assert((fl & (render::StandingProps::kWallFace | render::StandingProps::kWallTop)) == 0);
                }
            }
        }
        // South walls (y=10, 11) directly below floor (y=9) stay anchored at y=10, 11 (never shifted to 12, 13).
        assert(dsw.flagsAt(4, 10) == render::StandingProps::kWallTop && dsw.anchorAt(4, 10) == 10);
        assert(dsw.flagsAt(4, 11) == render::StandingProps::kWallTop && dsw.anchorAt(4, 11) == 11);
        // 1-tile thin wall (2, 7) and 1x1 pillar (5, 4) are both classified as kWallFace anchored at their own row.
        assert(dsw.flagsAt(2, 7) == render::StandingProps::kWallFace && dsw.anchorAt(2, 7) == 7);
        assert(dsw.flagsAt(5, 4) == render::StandingProps::kWallFace && dsw.anchorAt(5, 4) == 4);
        // Wall cells behind the shrine keep wall elevation AND preserve the shrine's kFringeStands anchor (row 3).
        assert((dsw.flagsAt(7, 2) & render::StandingProps::kWallTop) != 0);
        assert((dsw.flagsAt(7, 2) & render::StandingProps::kFringeStands) != 0);
        assert(dsw.anchorAt(7, 2) == 3);
        assert((dsw.flagsAt(7, 1) & render::StandingProps::kWallTop) != 0);
        assert((dsw.flagsAt(7, 1) & render::StandingProps::kFringeStands) != 0);
        assert(dsw.anchorAt(7, 1) == 3);
    }

    // The upright card: on the ground line, full height (not squashed by c), scaled by depth like a character.
    render::TiltProjection p;
    p.t = 0.85f; p.c = 0.7f; p.screenH = 720.0f;
    p.flatPivotX = 900.0f; p.flatPivotY = 1500.0f;
    p.screenPivotX = 640.0f; p.screenPivotY = 432.0f;
    float x, y, w, h, gx, gy;
    p.uprightRect(900.0f, 964.0f, 1500.0f, 0.0f, 64.0f, x, y, w, h);
    p.project(900.0f, 1500.0f, gx, gy);
    assert(std::fabs(x - gx) < 0.01f && std::fabs(y + h - gy) < 0.01f);
    assert(std::fabs(w - 64.0f) < 0.01f && std::fabs(h - 64.0f) < 0.01f);
    p.uprightRect(900.0f, 964.0f, 1000.0f, 32.0f, 64.0f, x, y, w, h); // farther: smaller, and lifted off the ground
    const float k = p.scaleAt(1000.0f);
    p.project(900.0f, 1000.0f, gx, gy);
    assert(k < 1.0f && std::fabs(w - 64.0f * k) < 0.01f && std::fabs(h - 32.0f * k) < 0.01f);
    assert(std::fabs(y + h - (gy - 32.0f * k)) < 0.01f);

    // Blocked building body rows with a ground MASK_1 overlay (different tileset from the building's FRINGE_1)
    // must not break the column's upward FRINGE run or stand the ground overlay upright.
    world::MapDefinition bm;
    bm.width = 3; bm.height = 4; bm.tileSize = 32;
    bm.cells.resize(12);
    auto bat = [&](int bx, int by) -> world::MapCell& { return bm.cells[static_cast<std::size_t>(by * 3 + bx)]; };
    const world::TileRef houseTile{189, 0, 0};
    const world::TileRef groundOverlay{181, 0, 0};
    for (int bx = 0; bx < 3; ++bx) {
        bat(bx, 3).layers[MASK] = houseTile;
        bat(bx, 3).blocked = true;
        for (int by = 0; by < 3; ++by) {
            bat(bx, by).layers[FR] = houseTile;
            if (by >= 1) bat(bx, by).blocked = true;
        }
    }
    bat(1, 1).layers[MASK] = groundOverlay;
    bat(1, 2).layers[MASK] = groundOverlay;
    const auto bsp = render::StandingProps::compute(bm);
    for (int bx = 0; bx < 3; ++bx) {
        assert(bsp.anchorAt(bx, 3) == 3 && (bsp.flagsAt(bx, 3) & render::StandingProps::kMaskStands) != 0);
        for (int by = 0; by < 3; ++by) {
            assert(bsp.anchorAt(bx, by) == 3);
            assert((bsp.flagsAt(bx, by) & render::StandingProps::kFringeStands) != 0);
        }
    }
    assert((bsp.flagsAt(1, 1) & render::StandingProps::kMaskStands) == 0);
    assert((bsp.flagsAt(1, 2) & render::StandingProps::kMaskStands) == 0);
}

void testZLayering() {
    // 1. parseMapDefinition parses z_gateway and z_block attributes onto MapCell.
    const nlohmann::json mapJson = {
        {"id", 99},
        {"name", "Z Bridge Test"},
        {"width", 5},
        {"height", 3},
        {"tileSize", 32},
        {"tiles", {
            {"palette", {{{"tilesetId", 183}, {"srcTileX", 0}, {"srcTileY", 0}}}},
            {"layers", {
                {"GROUND", {"1,1,1,1,1", "1,1,1,1,1", "1,1,1,1,1"}},
                {"MASK_1", {"0,0,0,0,0", "0,0,0,0,0", "0,1,0,1,0"}},
                {"FRINGE_1", {"0,0,0,0,0", "1,1,1,1,1", "0,0,0,0,0"}},
                {"FRINGE_2", {"0,0,1,0,0", "0,0,0,0,0", "0,0,0,0,0"}}
            }},
            {"attributes", {
                {{"_type", "blocked"}},
                {{"_type", "z_gateway"}, {"targetZ", 1}},
                {{"_type", "z_block"}, {"zLevel", 1}},
                {{"_type", "z_block"}, {"zLevel", 0}}
            }},
            {"attributeRows", {
                "0,0,0,0,0",
                "2,3+4,3,3+4,2",
                "0,1,0,1,0"
            }}
        }}
    };
    const world::MapDefinition m = world::parseMapDefinition(mapJson);
    const auto* ramp = m.cellAt(0, 1);
    assert(ramp && ramp->isZGateway && ramp->zGatewayTarget == 1 && !ramp->isBlockedAtZ(0) && !ramp->isBlockedAtZ(1));
    const auto* railAndUnder = m.cellAt(1, 1);
    assert(railAndUnder && railAndUnder->isBlockedAtZ(0) && railAndUnder->isBlockedAtZ(1));
    const auto* deckCenter = m.cellAt(2, 1);
    assert(deckCenter && !deckCenter->isBlockedAtZ(0) && deckCenter->isBlockedAtZ(1));

    // 2. StandingProps::compute classifies the connected FRINGE_1 bridge (including open center tile) as kElevatedDeck
    //    even with blocked MASK_1 piers directly below at (1,2) and (3,2), and classifies FRINGE_2 as kElevatedCanopy.
    const auto sp = render::StandingProps::compute(m);
    for (int x = 0; x < 5; ++x) {
        assert((sp.flagsAt(x, 1) & render::StandingProps::kElevatedDeck) != 0);
        assert((sp.flagsAt(x, 1) & render::StandingProps::kFringeStands) == 0);
    }
    assert((sp.flagsAt(1, 2) & render::StandingProps::kMaskStands) != 0);
    assert((sp.flagsAt(3, 2) & render::StandingProps::kMaskStands) != 0);
    assert((sp.flagsAt(2, 0) & render::StandingProps::kElevatedCanopy) != 0);

    // 3. Elevated prop (MASK_2 + FRINGE_2) standing on top of a kElevatedDeck dais gets kElevatedProp, not kElevatedCanopy.
    world::MapDefinition dm = m;
    dm.cells[static_cast<std::size_t>(1 * 5 + 2)].layers[static_cast<int>(world::MapLayer::MASK_2)] = world::TileRef{1, 0, 0};
    const auto spDais = render::StandingProps::compute(dm);
    assert((spDais.flagsAt(2, 1) & render::StandingProps::kElevatedProp) != 0);
    assert((spDais.flagsAt(2, 0) & render::StandingProps::kElevatedProp) != 0);
    assert((spDais.flagsAt(2, 0) & render::StandingProps::kElevatedCanopy) == 0);

    // 4. A 1x2 prop whose FRINGE_1 head sits on a z_block(1)-only guardrail next to a kElevatedDeck dais
    //    must keep kFringeStands and must not be swallowed into kElevatedDeck.
    world::MapDefinition gm;
    gm.width = 3; gm.height = 3; gm.tileSize = 32;
    gm.cells.resize(9);
    auto gat = [&](int gx, int gy) -> world::MapCell& { return gm.cells[static_cast<std::size_t>(gy * 3 + gx)]; };
    const int F1 = static_cast<int>(world::MapLayer::FRINGE_1);
    const int M1 = static_cast<int>(world::MapLayer::MASK_1);
    gat(1, 0).layers[F1] = world::TileRef{184, 0, 0};
    gat(1, 0).zBlockMask = (1u << 0); // dais edge at z=0
    gat(1, 1).layers[F1] = world::TileRef{189, 12, 10};
    gat(1, 1).zBlockMask = (1u << 1); // z_block(1)-only guardrail
    gat(1, 2).layers[M1] = world::TileRef{189, 12, 11};
    gat(1, 2).blocked = true;         // lamp base
    const auto spGuard = render::StandingProps::compute(gm);
    assert((spGuard.flagsAt(1, 0) & render::StandingProps::kElevatedDeck) != 0);
    assert((spGuard.flagsAt(1, 1) & render::StandingProps::kElevatedDeck) == 0);
    assert((spGuard.flagsAt(1, 1) & render::StandingProps::kFringeStands) != 0);
    assert(spGuard.anchorAt(1, 1) == 2);
}

void testGlowingTiles() {
    // A 4 x 2 tile mask (2 px tiles): only tile (1, 0) and tile (3, 1) hold an opaque pixel.
    std::vector<std::uint32_t> px(8 * 4, 0u);
    px[0 * 8 + 3] = 0x40F0EAFFu;
    px[3 * 8 + 6] = 0x40F0EA80u;
    const auto tiles = render::glowingTiles(px.data(), 8, 4, 2);
    assert(tiles.size() == 8);
    for (int i = 0; i < 8; ++i) assert(tiles[i] == ((i == 1 || i == 7) ? 1 : 0));
    assert(render::glowingTiles(px.data(), 1, 1, 2).empty());
    for (std::uint64_t t = 0; t < 20000; t += 997) {
        const float p = render::tileGlowPulse(t, 3, 4);
        assert(p >= 0.549f && p <= 1.001f);
    }
    assert(render::tileGlowPulse(5000, 3, 4) == render::tileGlowPulse(5000, 3, 4));
}

void testNameLabelFade() {
    assert(ui::nameLabelFade(30.0f, 0, false) == 1.0f);   // no range: every name
    assert(ui::nameLabelFade(4.0f, 6, false) == 1.0f);    // within range
    assert(ui::nameLabelFade(7.0f, 6, false) == 0.5f);    // fading over the next two tiles
    assert(ui::nameLabelFade(8.0f, 6, false) == 0.0f && ui::nameLabelFade(20.0f, 6, false) == 0.0f);
    assert(ui::nameLabelFade(20.0f, 6, true) == 1.0f);    // yourself, target, party, quest marker: always
    const auto g = world::parseGameMetadata(nlohmann::json::parse(R"({"name": "G", "ui": {"nameRangeTiles": 99}})"));
    assert(g.nameRangeTiles == 64);
}

void testGrade() {
    // Off unless the map has one; an unknown side falls back to north_west; values clamp.
    assert(!render::gradeStyleFrom(false, "#FFD9A0", "#5A6B9A", 0.5f, "west", 0.3f).active);
    assert(!render::gradeStyleFrom(true, "#FFD9A0", "#5A6B9A", 0.0f, "west", 0.0f).active);
    const auto g = render::gradeStyleFrom(true, "#FFC27A", "#4C5C96", 2.0f, "west", 0.4f);
    assert(g.active && g.strength == 1.0f && g.kr == 255 && g.kg == 0xC2 && g.sb == 0x96);
    assert(std::abs(g.lx + 1.0f) < 1e-4f && std::abs(g.ly) < 1e-4f);
    const auto nw = render::gradeStyleFrom(true, "#FFFFFF", "#000000", 0.5f, "sideways", 0.0f);
    assert(nw.lx < 0.0f && nw.ly < 0.0f && std::abs(nw.lx - nw.ly) < 1e-4f);
    // Lit from the west: the left edge gets the key light, the right edge the shade, the middle neither vignette.
    const auto left = render::gradeAt(g, -1.0f, 0.0f), right = render::gradeAt(g, 1.0f, 0.0f), mid = render::gradeAt(g, 0.0f, 0.0f);
    assert(left.key > mid.key && mid.key > right.key && right.key == 0.0f);
    assert(right.shade > mid.shade && left.shade == 0.0f);
    assert(mid.vignette == 0.0f && render::gradeAt(g, 1.0f, 1.0f).vignette > 0.25f);
    for (float u = -1.0f; u <= 1.0f; u += 0.25f) {
        for (float v = -1.0f; v <= 1.0f; v += 0.25f) {
            const auto s = render::gradeAt(g, u, v);
            assert(s.key >= 0.0f && s.key <= 0.31f && s.shade >= 0.0f && s.shade <= 0.56f && s.vignette >= 0.0f && s.vignette <= 0.76f);
        }
    }
    assert(render::gradeAt(render::GradeStyle{}, 1.0f, 1.0f).vignette == 0.0f); // inactive: nothing
    // A card lit from the west throws its shadow east, longer for its top than its foot; its foot stays on the ground line.
    const auto sq = render::castShadowQuad(g, 0.5f, 32.0f, 64.0f, 100.0f, 0.0f, 32.0f);
    assert(sq.x[3] == 32.0f && sq.y[3] == 100.0f && sq.x[2] == 64.0f);             // bottom corners: the footprint edge
    assert(std::abs(sq.x[0] - 48.0f) < 1e-3f && std::abs(sq.y[0] - 92.8f) < 1e-3f);  // top-left: 16 east, leaning 7.2 away
    const auto lifted = render::castShadowQuad(nw, 1.0f, 0.0f, 32.0f, 64.0f, 32.0f, 64.0f);
    assert(lifted.x[3] > 0.0f && lifted.y[3] > 64.0f && lifted.x[0] > lifted.x[3]); // from the north-west: falls south-east
    const auto withShadows = world::parseMapDefinition(nlohmann::json::parse(
        R"({"id": 3, "name": "P", "width": 2, "height": 2, "grade": {"shadows": 0.6, "shadowLength": 9}})"));
    assert(withShadows.gradeShadows == 0.6f && withShadows.gradeShadowLength == 3.0f);
    // The wire form: absent means no grade; present fills the fields (defaults where left out).
    const auto plain = world::parseMapDefinition(nlohmann::json::parse(R"({"id": 3, "name": "P", "width": 2, "height": 2})"));
    assert(!plain.grade);
    const auto graded = world::parseMapDefinition(nlohmann::json::parse(
        R"({"id": 3, "name": "P", "width": 2, "height": 2, "grade": {"keyHex": "#FFC27A", "lightFrom": "west", "vignette": 3}})"));
    assert(graded.grade && graded.gradeKeyHex == "#FFC27A" && graded.gradeShadowHex == "#5A6B9A" && graded.gradeLightFrom == "west");
    assert(graded.gradeStrength == 0.5f && graded.gradeVignette == 1.0f);
}

void testWorldFx() {
    using render::AuraStyle;
    // Parsing clamps to the engine's ranges and reads the colour.
    const AuraStyle a = render::auraStyleFrom("glyph_rings", "#FF8000", 500, 9, 1, 10);
    assert(a.kind == AuraStyle::GLYPH_RINGS && a.r == 255 && a.g == 128 && a.b == 0);
    assert(a.radius == 256.0f && a.rings == 4 && a.glyphs == 3 && a.turnMs == 500.0f);
    assert(render::auraStyleFrom("spiral", "#000000", 40, 3, 12, 8000).kind == AuraStyle::NONE);
    const AuraStyle pg = render::auraStyleFrom("portal_gate", "#42F0EA", 42, 3, 14, 11000);
    assert(pg.kind == AuraStyle::PORTAL_GATE && pg.r == 0x42 && pg.g == 0xF0 && pg.b == 0xEA);

    const AuraStyle rings = render::auraStyleFrom("glyph_rings", "#7FD4FF", 40, 3, 12, 8000);
    std::vector<render::AuraSegment> s0, s1, s2;
    render::auraSegments(rings, 100.0f, 100.0f, 0, s0);
    render::auraSegments(rings, 100.0f, 100.0f, 2000, s1);
    render::auraSegments(rings, 100.0f, 100.0f, 8000, s2);
    assert(!s0.empty() && s0.size() == s1.size() && s0.size() == s2.size());
    // Everything stays within the outer ring plus its glyph margin.
    for (const auto& g : s0) {
        assert(std::hypot(g.x0 - 100.0f, g.y0 - 100.0f) <= 40.0f + 12.0f);
        assert(g.alpha >= 0.0f && g.alpha <= 1.0f);
    }
    // The outer ring's first glyph turns: moved a quarter turn later, back after a whole turn.
    assert(std::abs(s0[0].x0 - s1[0].x0) + std::abs(s0[0].y0 - s1[0].y0) > 5.0f);
    assert(std::abs(s0[0].x0 - s2[0].x0) < 0.01f && std::abs(s0[0].y0 - s2[0].y0) < 0.01f);
    // No aura, no strokes; a halo is two circles.
    std::vector<render::AuraSegment> none, halo;
    render::auraSegments(AuraStyle{}, 0.0f, 0.0f, 0, none);
    assert(none.empty());
    render::auraSegments(render::auraStyleFrom("halo", "#FFFFFF", 30, 1, 3, 2000), 0.0f, 0.0f, 0, halo);
    assert(halo.size() == 88);

    assert(render::mapTransitionFrom("data") == 2 && render::mapTransitionFrom("fade") == 1 && render::mapTransitionFrom("wipe") == 0);
    assert(render::mapTransitionDurationMs(0) == 0.0f && render::mapTransitionDurationMs(2) > render::mapTransitionDurationMs(1));

    // Motes: none for the default style, 10..80 particles by density, on screen, moving over time.
    std::vector<render::MoteRect> m0, m1;
    render::moteRects(render::moteStyleFrom("", "#FFFFFF", 1.0f), 800.0f, 450.0f, 0, 2.0f, m0);
    assert(m0.empty());
    for (const char* style : {"data", "embers", "dust", "fireflies"}) {
        m0.clear();
        m1.clear();
        const auto ms = render::moteStyleFrom(style, "#FF8800", 0.5f);
        assert(ms.kind != render::MoteStyle::DEFAULT && ms.r == 255 && ms.g == 136);
        render::moteRects(ms, 800.0f, 450.0f, 1000, 2.0f, m0);
        render::moteRects(ms, 800.0f, 450.0f, 3000, 2.0f, m1);
        assert(!m0.empty() && m0.size() <= 45 * 5 * 2);
        for (const auto& r : m0) {
            assert(r.x >= -4.0f && r.x <= 800.0f + 12.0f && r.y >= -4.0f && r.y <= 450.0f + 30.0f);
            assert(r.alpha >= 0.0f && r.alpha <= 1.0f);
        }
        assert(std::abs(m0[0].x - m1[0].x) + std::abs(m0[0].y - m1[0].y) > 0.5f);
    }
    std::vector<render::MoteRect> thin, thick;
    render::moteRects(render::moteStyleFrom("dust", "#FFFFFF", 0.0f), 800.0f, 450.0f, 0, 1.0f, thin);
    render::moteRects(render::moteStyleFrom("dust", "#FFFFFF", 1.0f), 800.0f, 450.0f, 0, 1.0f, thick);
    assert(thin.empty() && thick.size() == 160); // 80 particles, each with its halo
    const auto motesMap = world::parseMapDefinition(nlohmann::json{{"id", 1}, {"name", "P"}, {"width", 1}, {"height", 1},
        {"motes", {{"style", "data"}, {"colorHex", "#112233"}, {"density", 0.25}}}});
    assert(motesMap.motesStyle == "data" && motesMap.motesColorHex == "#112233" && motesMap.motesDensity == 0.25f);

    // Floating islands: the underside is 0 at the ends, deepest near the middle, never past its depth.
    assert(render::islandDepthAt(0, 40, 128.0f) == 0.0f && render::islandDepthAt(40, 40, 128.0f) < 1.0f);
    float deepest = 0.0f;
    for (int c = 0; c <= 40; ++c) {
        const float d = render::islandDepthAt(c, 40, 128.0f);
        assert(d >= 0.0f && d <= 128.0f);
        deepest = std::max(deepest, d);
    }
    assert(deepest > 90.0f && render::islandDepthAt(20, 40, 128.0f) > render::islandDepthAt(3, 40, 128.0f));
    std::vector<render::Islet> islets, later;
    render::isletLayout(6, 800.0f, 20.0f, 120.0f, 0, islets);
    render::isletLayout(6, 800.0f, 20.0f, 120.0f, 20000, later);
    assert(islets.size() == 6 && later.size() == 6);
    for (const auto& is : islets) assert(is.cy >= 10.0f && is.cy <= 125.0f && is.w > 0.0f && is.cx >= -is.w && is.cx <= 800.0f + is.w);
    assert(std::abs(islets[0].cx - later[0].cx) > 1.0f);
    std::vector<render::Islet> noIslets;
    render::isletLayout(6, 800.0f, 20.0f, 30.0f, 0, noIslets);
    assert(noIslets.empty());
    const auto islandMap = world::parseMapDefinition(nlohmann::json{{"id", 5}, {"name", "E"}, {"width", 1}, {"height", 1},
        {"island", {{"rockHex", "#101010"}, {"depthTiles", 6}}}});
    assert(islandMap.island && islandMap.islandRockHex == "#101010" && islandMap.islandDepthTiles == 6 && islandMap.islandSoilHex == "#6B4A2E");

    // An NPC's aura and a game's transition are read from content.
    const auto game = world::parseGameMetadata(nlohmann::json{{"ui", {{"mapTransition", "data"}}}});
    assert(game.mapTransition == "data");

    // The touch Use button offers tilling only where a game's farming section allows it.
    assert(!game.hasFarming && game.tillableMapIds.empty());
    const auto farm = world::parseGameMetadata(nlohmann::json::parse(R"({"farming": {"tillableMapIds": [2, 5], "tillToolItemIds": [10]}})"));
    assert(farm.hasFarming && farm.tillableMapIds == std::vector<int>({2, 5}) && farm.tillToolItemIds == std::vector<int>({10}));

    // The game clock matches the server's WorldClock: Morgana Farms' one-hour day starting at 06:00, 28-day seasons.
    assert(!game.clock.present);
    const auto timed = world::parseGameMetadata(nlohmann::json::parse(R"({"clock": {"dayLengthTicks": 72000, "daysPerSeason": 28,
        "seasons": ["Spring", "Summer", "Fall", "Winter"], "startTimePermille": 250, "dayNight": true, "dawnStartPermille": 230,
        "dayStartPermille": 280, "duskStartPermille": 770, "nightStartPermille": 830, "nightLight": 260}})"));
    assert(timed.clock.present && timed.clock.def.dayNight);
    const auto t0 = timed.clock.at(0);
    assert(t0.day == 0 && t0.dayOfSeason == 1 && t0.seasonName == "Spring" && t0.clockText() == "06:00");
    assert(t0.phase == "DAWN" && t0.light == 260 + 740 * 20 / 50);
    const auto noon = timed.clock.at(18000);           // a quarter of a day later
    assert(noon.clockText() == "12:00" && noon.phase == "DAY" && noon.light == 1000);
    const auto summer = timed.clock.at(72000LL * 28);  // 28 days on: Summer 1, same time of day
    assert(summer.seasonName == "Summer" && summer.dayOfSeason == 1 && summer.year == 0 && summer.clockText() == "06:00");
    const auto night = timed.clock.at(72000LL * 27 + 53999); // the last tick of day 28: 23:58, night
    assert(night.phase == "NIGHT" && night.light == 260 && night.dayOfSeason == 28);
    const auto defaults = world::parseGameMetadata(nlohmann::json::parse(R"({"clock": {}})"));
    assert(defaults.clock.present && defaults.clock.def.dayLengthTicks == 1200 && defaults.clock.def.seasons.size() == 4);

    // `clock:` HUD sources read it.
    ui::HudSourceState hs;
    assert(ui::sourceText("clock:season", hs).empty() && ui::sourceValue("clock:day", hs) == 0);
    hs.hasClock = true;
    hs.clock = summer;
    assert(ui::sourceText("clock:season", hs) == "Summer" && ui::sourceText("clock:time", hs) == "06:00");
    assert(ui::sourceText("clock:date", hs) == "Summer 1" && ui::sourceText("clock:phase", hs) == "Dawn");
    assert(ui::sourceValue("clock:day", hs) == 1 && ui::sourceValue("clock:season", hs) == 2 && ui::sourceValue("clock:hour", hs) == 6);
    assert(ui::conditionHolds("clock:season==2", hs) && !ui::conditionHolds("clock:night", hs));

    // Tips name this client's keys, or the touch button that does the same; an unknown action reads as words.
    assert(ui::fillTipText("Press {key:INTERACT} to till, {key:INVENTORY} for your bag.", false) == "Press E to till, I for your bag.");
    assert(ui::fillTipText("Press {key:INTERACT} to till, {key:INVENTORY} for your bag.", true) == "Press USE to till, Menu > Items for your bag.");
    assert(ui::fillTipText("{key:DANCE_NOW} and {abilities} {key:", false) == "the dance now key and skills {key:");
    assert(ui::tipSeconds("", "") == 5.5f && ui::tipSeconds("", "x") > 5.5f && ui::tipSeconds("T", std::string(600, 'x')) == 20.0f);
}

void testAtmosphere() {
    using render::atmosphereFor;
    using render::fogAlphaAt;
    const auto day = atmosphereFor("NONE", false, "#FFFFFF", 1.0f);
    const auto night = atmosphereFor("NONE", false, "#FFFFFF", 0.0f);
    assert(day.skyTop.b > night.skyTop.b && day.fog.r > night.fog.r);     // night is darker
    const auto dungeon = atmosphereFor("NONE", true, "#FFFFFF", 1.0f);
    assert(dungeon.fog.r < 60.0f && dungeon.fogStartTiles < day.fogStartTiles && dungeon.fogMaxAlpha > day.fogMaxAlpha);
    const auto foggy = atmosphereFor("FOG", false, "#FFFFFF", 1.0f);
    assert(foggy.fogStartTiles < day.fogStartTiles && foggy.fogMaxAlpha >= 0.8f);
    const auto ash = atmosphereFor("ASH", false, "#FFFFFF", 1.0f);
    assert(ash.fog.r > ash.fog.b);                                         // ash haze is warm
    const auto badHex = atmosphereFor("NONE", false, "not-a-colour", 1.0f);
    assert(badHex.fog.r == day.fog.r);                                     // a bad colour falls back to white light
    // Haze: none before it begins, smooth, at most fogMaxAlpha.
    assert(fogAlphaAt(day, 0.0f) == 0.0f && fogAlphaAt(day, day.fogStartTiles) == 0.0f);
    const float mid = fogAlphaAt(day, (day.fogStartTiles + day.fogFullTiles) * 0.5f);
    assert(mid > 0.0f && mid < day.fogMaxAlpha);
    assert(std::fabs(fogAlphaAt(day, day.fogFullTiles + 50.0f) - day.fogMaxAlpha) < 1e-5f);
    float last = 0.0f;
    for (float t = 0.0f; t < 30.0f; t += 0.5f) { const float a = fogAlphaAt(day, t); assert(a >= last); last = a; }

    // Multi-tile WorldObjectSprites footprint parsing and clamping.
    world::WorldObjectSprites wos;
    wos.load(nlohmann::json::parse(R"({
        "worldObjects": {
            "kinds": [
                {"id": "sign", "spriteTilesetId": 1, "spriteTileX": 0, "spriteTileY": 0},
                {"id": "barn", "spriteTilesetId": 1, "spriteTileX": 1, "spriteTileY": 0, "widthTiles": 3, "heightTiles": 2},
                {"id": "huge", "spriteTilesetId": 1, "spriteTileX": 0, "spriteTileY": 0, "widthTiles": 99, "heightTiles": 0}
            ]
        }
    })"));
    protocol::WorldObject sObj; sObj.kind = "sign";
    protocol::WorldObject bObj; bObj.kind = "barn";
    protocol::WorldObject hObj; hObj.kind = "huge";
    assert(wos.lookOf(sObj, 0).widthTiles == 1 && wos.lookOf(sObj, 0).heightTiles == 1);
    assert(wos.lookOf(bObj, 0).widthTiles == 3 && wos.lookOf(bObj, 0).heightTiles == 2);
    assert(wos.lookOf(hObj, 0).widthTiles == 16 && wos.lookOf(hObj, 0).heightTiles == 1);

    // 2D shadowcast VisibilityFog & exploration LOS metadata parsing.
    render::VisibilityFog fog;
    auto isWall = [](int x, int y) { return x == 5 && y >= 2 && y <= 6; };
    fog.update(1, 10, 10, 1, 0, 3, 4, 6, isWall);
    assert(fog.isVisible(3, 4));
    assert(fog.isVisible(5, 4));
    assert(!fog.isVisible(7, 4));
    fog.update(1, 10, 10, 1, 0, 1, 1, 2, isWall);
    assert(fog.tileState(5, 4) == render::VisibilityFog::kRemembered);
    assert(fog.isVisible(1, 1));
    fog.update(2, 10, 10, 1, 0, 1, 1, 2, isWall);
    assert(fog.tileState(5, 4) == render::VisibilityFog::kUnseen);

    const auto losMeta = world::parseGameMetadata(nlohmann::json::parse(R"({
        "id": "tactics", "name": "Tactics",
        "exploration": {"lineOfSightFog": true, "visionRadiusTiles": 12, "hideEntitiesOutsideLos": true, "shroudMemory": false, "safeZonesFullVision": false}
    })"));
    assert(losMeta.losFogEnabled && losMeta.losVisionRadius == 12 && losMeta.losHideEntities && !losMeta.losShroudMemory && !losMeta.losSafeZonesFullVision);

    // Phase 4: CameraFxState (rail, free-pan clamp, fade/tint/letterbox/clear), parallax & ui.cameraMode, packets.
    const auto camUi = world::parseUiRules(nlohmann::json::parse(R"({"cameraMode":"free_pan","freePanSpeedTilesPerSec":18.5})"));
    assert(camUi.cameraMode == "free_pan" && std::abs(camUi.freePanSpeedTilesPerSec - 18.5f) < 0.01f);

    std::vector<world::MapParallaxLayer> px;
    world::parseParallaxLayers(nlohmann::json::parse(R"({"parallax":[
        {"asset":"sky.png","scrollX":0.2,"scrollY":0.1,"driftX":8.0,"alpha":0.7,"above":false,"repeatX":true,"repeatY":false},
        {"asset":"","scrollX":0.5}
    ]})"), px);
    assert(px.size() == 1 && px[0].asset == "sky.png" && !px[0].repeatY && std::abs(px[0].alpha - 0.7f) < 0.01f);

    state::CameraFxState cfx;
    float pShake = 0.0f, pFlash = 0.0f; std::uint8_t fr = 0, fg = 0, fb = 0;
    const auto decodedFx = protocol::decodeServerJson(R"({"pkt":"s_screen_effect","kind":"fade_out","colorHex":"#102030","alpha":0.8,"durationTicks":10,"intensity":0.5})");
    assert(std::holds_alternative<protocol::ScreenEffectPacket>(decodedFx));
    cfx.applyScreenEffect(std::get<protocol::ScreenEffectPacket>(decodedFx), pShake, pFlash, fr, fg, fb);
    cfx.step(0.5f, 20.0f, 15.0f);
    assert(cfx.fadeAlpha > 0.79f && cfx.fadeR == 0x10 && cfx.fadeG == 0x20 && cfx.fadeB == 0x30);
    cfx.applyScreenEffect(protocol::ScreenEffectPacket{"letterbox", "#000000", 1.0f, 10, 1.0f, true}, pShake, pFlash, fr, fg, fb);
    cfx.step(1.0f, 20.0f, 15.0f);
    assert(cfx.letterboxFrac > 0.17f);
    cfx.applyScreenEffect(protocol::ScreenEffectPacket{"clear"}, pShake, pFlash, fr, fg, fb);
    assert(!cfx.hasOverlay());

    const auto decodedCam = protocol::decodeServerJson(R"({"pkt":"s_camera_cmd","mode":"rail","rail":[{"tileX":10,"tileY":4,"durationTicks":20,"zoom":2.0}]})");
    assert(std::holds_alternative<protocol::CameraCommandPacket>(decodedCam));
    cfx.applyCameraCommand(std::get<protocol::CameraCommandPacket>(decodedCam), 2.0f, 4.0f);
    cfx.step(0.5f, 20.0f, 15.0f);
    assert(cfx.mode == state::CameraMode::RAIL && std::abs(cfx.targetX - 6.0f) < 0.1f);
    cfx.step(0.6f, 20.0f, 15.0f);
    assert(cfx.mode == state::CameraMode::POINT && std::abs(cfx.targetX - 10.0f) < 0.1f && std::abs(cfx.overrideZoom - 2.0f) < 0.01f);
    cfx.applyCameraCommand(protocol::CameraCommandPacket{"free", 18.0f, 14.0f}, 0.0f, 0.0f);
    cfx.panBy(10.0f, -20.0f, 20.0f, 15.0f);
    assert(cfx.panX == 20.0f && cfx.panY == 0.0f);

    // Phase 5: TacticsState, ui.multiSelect, s_turn_state, s_tile_highlights, c_unit_order.
    const auto tacUi = world::parseUiRules(nlohmann::json::parse(R"({"multiSelect":true})"));
    assert(tacUi.multiSelect);
    const auto decodedTurn = protocol::decodeServerJson(R"({"pkt":"s_turn_state","mapId":1,"active":true,"round":2,"phase":"enemy","activeParticipantId":"p2","ticksRemaining":40})");
    assert(std::holds_alternative<protocol::TurnStateUpdatePacket>(decodedTurn));
    const auto decodedHl = protocol::decodeServerJson(R"({"pkt":"s_tile_highlights","mapId":1,"group":"move","tiles":[{"x":3,"y":4,"colorHex":"#22c55e","alpha":0.5,"label":"Go"}]})");
    assert(std::holds_alternative<protocol::TileHighlightsPacket>(decodedHl));
    state::TacticsState ts;
    ts.applyTurnState(std::get<protocol::TurnStateUpdatePacket>(decodedTurn));
    assert(ts.turn.active && ts.turn.round == 2 && ts.turn.phase == "enemy" && ts.turn.activeParticipantId == "p2");
    const auto& hlPkt = std::get<protocol::TileHighlightsPacket>(decodedHl);
    ts.applyTileHighlights(hlPkt.group, hlPkt.tiles);
    assert(ts.flatHighlights.size() == 1 && ts.flatHighlights[0].x == 3 && ts.flatHighlights[0].g == 0xc5);
    ts.toggleSelected("u1", false);
    ts.toggleSelected("u2", true);
    assert(ts.isSelected("u1") && ts.isSelected("u2"));
    ts.toggleSelected("u1", true);
    assert(!ts.isSelected("u1") && ts.isSelected("u2"));
    const std::string encodedOrder = protocol::encodeClientJson(protocol::UnitOrderPacket{{"u2"}, "move", 6, 7, ""});
    assert(encodedOrder.find("\"c_unit_order\"") != std::string::npos);

    // Phase 6: ui.twinStickAim, ActionPredictionState, s_swarm packet decode.
    const auto twinUi = world::parseUiRules(nlohmann::json::parse(R"({"twinStickAim":true})"));
    assert(twinUi.twinStickAim);
    state::ActionPredictionState pred;
    pred.recordTrigger(7, "LMB", 1000ULL, 250ULL, 0.08f, 0.0f);
    assert(pred.predictedCooldownUntil(7, 1100ULL) == 1250ULL);
    float impX = 0.0f, impY = 0.0f;
    pred.activeImpulse(1050ULL, impX, impY);
    assert(impX > 0.04f && impY == 0.0f);
    pred.reconcileServerCooldown(7, 1900ULL, 1120ULL);
    assert(pred.predictedCooldownUntil(7, 1120ULL) == 0ULL);
    pred.recordTrigger(9, "Q", 2000ULL, 250ULL, 0.0f, 0.08f);
    pred.reconcileServerEffect(2050ULL);
    assert(pred.predictedCooldownUntil(9, 2050ULL) == 0ULL);
    pred.prune(2300ULL);
    assert(pred.pendingCount() == 0);
    const auto decodedSwarm = protocol::decodeServerJson(R"({"pkt":"s_swarm","mapId":1,"entities":[{"id":42,"kind":"bat","spriteId":3,"x":4.5,"y":6.25,"hp":8,"maxHp":10,"radiusTiles":0.4}]})");
    assert(std::holds_alternative<protocol::SwarmSnapshotPacket>(decodedSwarm));
    const auto& swPkt = std::get<protocol::SwarmSnapshotPacket>(decodedSwarm);
    assert(swPkt.mapId == 1 && swPkt.entities.size() == 1 && swPkt.entities[0].id == 42 && swPkt.entities[0].kind == "bat" && swPkt.entities[0].hp == 8);
}

void testMultiTileAndEightDir() {
    // 8-direction SpriteProfile parsing and row mapping
    const auto p8 = world::parseSpriteProfile(nlohmann::json::parse(R"({"cellWidth":32,"cellHeight":48,"directions":8})"));
    assert(p8.directions == 8);
    assert(p8.rowForDirection(protocol::Direction::DOWN) == 0);
    assert(p8.rowForDirection(protocol::Direction::UP_LEFT) == 4);
    assert(p8.rowForDirection(protocol::Direction::DOWN_RIGHT) == 7);

    // Invalid direction count falls back cleanly to 4 cardinal rows
    const auto pBad = world::parseSpriteProfile(nlohmann::json::parse(R"({"directions":6})"));
    assert(pBad.directions == 4);
    assert(pBad.rowForDirection(protocol::Direction::UP_LEFT) == static_cast<int>(protocol::Direction::UP));
    assert(pBad.rowForDirection(protocol::Direction::DOWN_RIGHT) == static_cast<int>(protocol::Direction::DOWN));

    // Multi-tile NpcSummary footprint parsing and clamping (1..8)
    const auto cat = world::parseContentCatalog(nlohmann::json::parse(R"({
        "npcs": [
            {"id": 10, "name": "Hydra", "footprintWidth": 3, "footprintHeight": 2},
            {"id": 11, "name": "Giant", "footprintWidth": 99, "footprintHeight": 0},
            {"id": 12, "name": "Slime"}
        ]
    })"));
    assert(cat.npcs.at(10).footprintWidth == 3 && cat.npcs.at(10).footprintHeight == 2);
    assert(cat.npcs.at(11).footprintWidth == 8 && cat.npcs.at(11).footprintHeight == 1);
    assert(cat.npcs.at(12).footprintWidth == 1 && cat.npcs.at(12).footprintHeight == 1);
}
