#include "core_tests_decls.hpp"

#include "core/CameraYawFollow.hpp"
#include "world/WorldObjectSprites.hpp"

#include <set>

using namespace morgana;

// Standees and world objects that move by their tileset entry, standees with pictures from several sides (`standeeTurns`), and the camera that settles on those sides.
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

    // A mill that turns on every side, by the entry of the side that is shown.
    docs[11] = nlohmann::json::parse(R"({"id": 11, "tiles": [
        {"x": 0, "y": 0, "width": 6, "height": 7, "standeeBasePx": 9, "animationFrames": 8, "animationSpeedMs": 150, "animationFrameStep": 6,
         "animationSpread": true, "standeeTurns": [{"tilesetId": 11, "x": 0, "y": 7}]},
        {"x": 0, "y": 7, "width": 5, "height": 7, "standeeBasePx": 9, "animationFrames": 4, "animationSpeedMs": 100},
        {"x": 0, "y": 20, "animationFrames": 3, "animationSpeedMs": 90},
        {"x": 0, "y": 20, "animationSpeedMs": 120}
    ]})");
    s.load(docs);
    const world::TileRef mill{11, 0, 0};
    const auto* m = s.find(mill);
    assert(m && (m->animated(mill) == world::TileRef{11, 0, 0, 8, 150, 6}));
    assert((m->animated({11, 0, 0, 2, 500, 6}) == world::TileRef{11, 0, 0, 2, 500, 6})); // placed with its own animation
    const world::TileRef back = s.facing(mill, 2.0f * kQuarter);
    assert((s.find(back)->animated(back) == world::TileRef{11, 0, 7, 4, 100, 5}));       // no step given: the picture's width
    assert(s.find(tree)->animated(tree) == tree);

    // Copies start at their own moment, always the same one and inside the loop; without the setting all together.
    std::set<std::uint64_t> starts;
    for (int i = 0; i < 10; ++i) {
        assert(m->startMs(i, 3) == m->startMs(i, 3) && m->startMs(i, 3) < 8 * 150);
        starts.insert(m->startMs(i, 3) / 150);
    }
    assert(starts.size() >= 4);
    assert(s.find(back)->startMs(5, 5) == 0);

    // A placed object moves by its tile's document, whichever of its looks it shows, and also after the game changes.
    world::WorldObjectSprites objects;
    objects.loadTilesets(docs);
    objects.load(nlohmann::json::parse(R"({"worldObjects": {"kinds": [{"id": "forge", "spriteTilesetId": 7, "spriteTileX": 0, "spriteTileY": 0,
        "looks": [{"id": "lit", "spriteTilesetId": 11, "spriteTileX": 0, "spriteTileY": 20}]}]}})"));
    protocol::WorldObject forge;
    forge.kind = "forge";
    assert(objects.lookOf(forge, 0).layers.at(0) == tree);
    forge.data["look"] = "lit";
    assert((objects.lookOf(forge, 0).layers.at(0) == world::TileRef{11, 0, 20, 3, 120, 1}));

    // Let go, the camera settles on the nearest step from the opening angle; without a step it stays.
    const float open = 0.5f * kQuarter, step = 0.5f * kQuarter;
    assert(std::abs(core::snappedYaw(open + 0.3f, open, step) - open) < 0.0001f);
    assert(std::abs(core::snappedYaw(open + 0.5f, open, step) - (open + step)) < 0.0001f);
    assert(std::abs(core::snappedYaw(-3.0f * kQuarter - 0.1f, open, step) + 3.0f * kQuarter) < 0.0001f);
    assert(core::snappedYaw(1.234f, open, 0.0f) == 1.234f);
}
