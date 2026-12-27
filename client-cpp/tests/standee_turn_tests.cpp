#include "core_tests_decls.hpp"

#include "core/CameraYawFollow.hpp"

using namespace morgana;

// Standees with pictures from several sides (`standeeTurns`), and the camera that settles on those sides.
void testStandeeTurns() {
    std::unordered_map<int, nlohmann::json> docs;
    docs[7] = nlohmann::json::parse(R"({"id": 7, "tiles": [
        {"x": 4, "y": 2, "width": 3, "height": 5, "standeeBasePx": 12, "standeeTurns":
            [{"tilesetId": 9, "x": 1, "y": 0}, {"tilesetId": 9, "x": 2}, {"tilesetId": 9, "x": 3}]},
        {"x": 0, "y": 0, "standeeBasePx": 0}
    ]})");
    docs[9] = nlohmann::json::parse(R"({"id": 9, "tiles": [{"x": 1, "standeeBasePx": 1}, {"x": 2, "standeeBasePx": 2}]})");
    world::TileStandees s;
    s.load(docs);
    const world::TileRef house{7, 4, 2}, tree{7, 0, 0};
    constexpr float kQuarter = 1.57079632679f;

    // Four views, a quarter turn each: the nearest one wins, and a full circle comes back.
    assert(s.facing(house, 0.0f) == house && s.facing(house, 0.7f) == house && s.facing(house, -4.0f * kQuarter) == house);
    assert((s.facing(house, 0.9f) == world::TileRef{9, 1, 0}) && (s.facing(house, 9.0f * kQuarter) == world::TileRef{9, 1, 0}));
    assert((s.facing(house, -2.0f * kQuarter) == world::TileRef{9, 2, 0}));
    assert(s.facing(house, -kQuarter) == house); // that view is no standee: the first picture
    assert(s.facing(tree, 2.0f) == tree);        // drawn once: the same from every side

    // Let go, the camera settles on the nearest step from the opening angle; without a step it stays.
    const float open = 0.5f * kQuarter, step = 0.5f * kQuarter;
    assert(std::abs(core::snappedYaw(open + 0.3f, open, step) - open) < 0.0001f);
    assert(std::abs(core::snappedYaw(open + 0.5f, open, step) - (open + step)) < 0.0001f);
    assert(std::abs(core::snappedYaw(-3.0f * kQuarter - 0.1f, open, step) + 3.0f * kQuarter) < 0.0001f);
    assert(core::snappedYaw(1.234f, open, 0.0f) == 1.234f);
}
