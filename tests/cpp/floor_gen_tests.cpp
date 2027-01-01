#include "test_harness.hpp"

#include "morgana/domain/map/FloorGeneration.hpp"

namespace {

using namespace morgana::domain::map;

MapDefinition makeTemplate(FloorAlgorithm algo) {
    MapDefinition tmpl;
    tmpl.id = 100;
    tmpl.name = "Dungeon";
    FloorGenerator g;
    g.width = 32;
    g.height = 24;
    g.algorithm = algo;
    g.roomsMin = 4;
    g.roomsMax = 6;
    g.roomSizeMin = 4;
    g.roomSizeMax = 7;
    g.corridorWidth = 2;
    g.exitMapId = 1;
    g.exitX = 5;
    g.exitY = 5;
    g.monsters = {{10, 3}, {11, 1}};
    g.monstersPerRoomMin = 1;
    g.monstersPerRoomMax = 2;
    g.loot = {{1, 1, 3, 2}};
    g.lootMin = 2;
    g.lootMax = 4;
    g.features = {{20, 1}};
    g.featuresMin = 1;
    g.featuresMax = 1;
    g.bossNpcId = 99;
    g.floorVariants = {{TilePlacement{1, 0, 0}, 5}, {TilePlacement{1, 3, 0}, 2}};
    g.wallSet = FloorWallSet{TilePlacement{1, 0, 1}, 8, TilePlacement{1, 0, 7}, 2, TilePlacement{1, 5, 7}};
    g.shrine = FloorShrine{20, TilePlacement{1, 6, 7}, {TilePlacement{1, 6, 6}}};
    g.decorations = {{TilePlacement{1, 4, 0}, 1, true}};
    g.decorationChanceBp = 1200;
    tmpl.generator = g;
    return tmpl;
}

void testAllAlgorithmsDeterministic() {
    for (FloorAlgorithm algo : {
             FloorAlgorithm::ROOMS_AND_CORRIDORS,
             FloorAlgorithm::CELLULAR_CAVES,
             FloorAlgorithm::BSP_DUNGEON,
             FloorAlgorithm::OPEN_ARENA,
         }) {
        const auto tmpl = makeTemplate(algo);
        MORGANA_CHECK(FloorGeneration::problems(*tmpl.generator).empty());
        const auto a = FloorGeneration::generate(tmpl, 500, 123456789LL);
        const auto b = FloorGeneration::generate(tmpl, 500, 123456789LL);
        MORGANA_CHECK(a.map == b.map);
        MORGANA_CHECK_EQ(a.entryX, b.entryX);
        MORGANA_CHECK_EQ(a.entryY, b.entryY);
        MORGANA_CHECK_EQ(a.stairsX, b.stairsX);
        MORGANA_CHECK_EQ(a.stairsY, b.stairsY);
        MORGANA_CHECK(!a.rooms.empty());
        MORGANA_CHECK(a.map.walls.has_value());
        MORGANA_CHECK_EQ(a.map.walls->faceRows, 2);
        MORGANA_CHECK(!a.map.getCell(a.entryX, a.entryY)->isBlocked());
        MORGANA_CHECK(a.map.getCell(a.stairsX, a.stairsY)->has<tile_attr::Warp>());
    }
}

void testExitAtEntranceAndValidation() {
    auto tmpl = makeTemplate(FloorAlgorithm::ROOMS_AND_CORRIDORS);
    tmpl.generator->exitAtEntrance = true;
    tmpl.generator->nextMapId = 101;
    const auto gen = FloorGeneration::generate(tmpl, 501, 42);
    MORGANA_CHECK(gen.map.getCell(gen.stairsX, gen.stairsY)->has<tile_attr::Warp>());
    MORGANA_CHECK(gen.map.getCell(gen.stairsX, gen.stairsY)->has<tile_attr::LightSource>());

    FloorGenerator bad;
    bad.width = 5;
    bad.height = 5;
    bad.corridorWidth = 5;
    bad.exitMapId = 0;
    bad.nextMapId = 0;
    MORGANA_CHECK(!FloorGeneration::problems(bad).empty());
    MORGANA_CHECK_EQ(FloorGeneration::mix(0), static_cast<int64_t>(0xE220A8397B1DCDAFLL));
}

} // namespace

void runFloorGenTests(morgana::test::TestContext& ctx) {
    using morgana::test::runTest;
    runTest(ctx, "map/floor_gen_all_algorithms_deterministic", testAllAlgorithmsDeterministic);
    runTest(ctx, "map/floor_gen_exit_at_entrance_and_validation", testExitAtEntranceAndValidation);
}
