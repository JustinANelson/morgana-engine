#include "core_tests_decls.hpp"
#include "render/GridProjection.hpp"

void testGridProjection() {
    // parseMapDefinition / serializeMapDefinition round-trip for orthogonal, isometric, hex.
    nlohmann::json base = {
        {"id", 1}, {"name", "IsoRoom"}, {"width", 6}, {"height", 6}, {"tileSize", 32},
        {"cells", nlohmann::json::array()}
    };
    for (int i = 0; i < 36; ++i) {
        base["cells"].push_back({{"layers", nlohmann::json::object()}, {"attribute", {{"_type", "none"}}}});
    }
    const auto ortho = world::parseMapDefinition(base);
    assert(ortho.projection == "orthogonal");
    assert(!world::serializeMapDefinition(ortho).contains("projection"));

    base["projection"] = "isometric";
    const auto iso = world::parseMapDefinition(base);
    assert(iso.projection == "isometric");
    assert(world::serializeMapDefinition(iso).at("projection") == "isometric");

    base["projection"] = "hex";
    const auto hx = world::parseMapDefinition(base);
    assert(hx.projection == "hex");
    assert(world::serializeMapDefinition(hx).at("projection") == "hex");

    // Round-trip tileToProjected -> projectedToTile across 12x12 grid + off-center interior clicks.
    const float ts = 32.0f;
    for (auto proj : {render::MapProjection::ORTHOGONAL, render::MapProjection::ISOMETRIC, render::MapProjection::HEX}) {
        for (int y = 0; y < 12; ++y) {
            for (int x = 0; x < 12; ++x) {
                const auto pt = render::tileToProjected(static_cast<float>(x), static_cast<float>(y), ts, proj);
                const auto pick = render::projectedToTile(pt.x, pt.y, ts, proj);
                assert(pick.x == x && pick.y == y);
                // Small off-center tap inside the same tile must still resolve to (x, y).
                const auto pickOff = render::projectedToTile(pt.x + 3.0f, pt.y - 2.0f, ts, proj);
                assert(pickOff.x == x && pickOff.y == y);
            }
        }
    }

    // 2:1 isometric diamond aspect ratio & 6-vertex hex geometry.
    const auto d = render::isoDiamondVertices(100.0f, 100.0f, 32.0f, 1.0f);
    const float dw = d[1].x - d[3].x;
    const float dh = d[2].y - d[0].y;
    assert(std::abs(dw - 64.0f) < 0.01f);
    assert(std::abs(dh - 32.0f) < 0.01f);

    const auto hv = render::hexVertices(100.0f, 100.0f, 32.0f, 1.0f);
    const float expectedR = 32.0f * 0.57735027f;
    for (const auto& v : hv) {
        const float dist = std::hypot(v.x - 100.0f, v.y - 100.0f);
        assert(std::abs(dist - expectedR) < 0.02f);
    }

    // Terrain elevation round-trip & lift calculation.
    base["cells"][7]["elevation"] = 3;
    const auto elevMap = world::parseMapDefinition(base);
    assert(elevMap.cells[7].elevation == 3);
    assert(elevMap.cells[0].elevation == 0);
    const auto serElev = world::serializeMapDefinition(elevMap);
    const auto rtElev = world::parseMapDefinition(serElev);
    assert(rtElev.cells[7].elevation == 3);
    assert(rtElev.cells[0].elevation == 0);
    assert(std::abs(render::elevationLiftPx(2, 32.0f, 1.5f) - 24.0f) < 0.01f);
}
