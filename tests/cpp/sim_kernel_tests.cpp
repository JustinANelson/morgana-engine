#include "test_harness.hpp"

#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"

#include <memory>
#include <string>

using namespace morgana::domain;
using namespace morgana::domain::sim;

namespace {

map::MapDefinition makeOpenMap(int id, int w, int h) {
    map::MapDefinition m;
    m.id = id;
    m.name = "Map " + std::to_string(id);
    m.width = w;
    m.height = h;
    m.tileSize = 32;
    m.cells.resize(static_cast<size_t>(w * h));
    return m;
}

entity::CharacterState makeHero(std::string id, int mapId, int x, int y) {
    entity::CharacterState ch;
    ch.id = std::move(id);
    ch.name = "Hero";
    ch.position = spatial::WorldPosition::fromTile(mapId, x, y, spatial::Direction::DOWN, 32);
    ch.classId = 1;
    ch.level = 1;
    return ch;
}

class DummyTickSystem final : public GameSystem, public TickParticipant {
public:
    std::string_view key() const noexcept override { return "parties"; }
    TickStage stage() const noexcept override { return TickStage::AFTER_EVENTS; }
    void onTick(WorldSimulation&, std::vector<WorldSimulationEvent>&) override { ++ticks; }
    int ticks = 0;
};

} // namespace

void runSimKernelTests(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "WorldSimulation lifecycle, tile edits, NPC/resource sync, and snapshot restore", [] {
        auto compiled = game::CompiledGame::compile(game::BlankGame::definition());
        WorldSimulation sim(compiled);

        content::NpcDefinition slime;
        slime.id = 1;
        slime.name = "Slime";
        slime.behavior = content::NpcBehavior::PASSIVE;
        sim.npcs[1] = slime;

        content::ResourceDefinition tree;
        tree.id = 5;
        tree.name = "Oak";
        tree.maxHealth = 4;
        sim.resources[5] = tree;

        auto m1 = makeOpenMap(1, 8, 8);
        map::MapNpcSpawnSlot sp;
        sp.slotIndex = 0;
        sp.npcId = 1;
        sp.spawnX = 5;
        sp.spawnY = 5;
        m1.npcSpawns.push_back(sp);
        m1.cells[static_cast<size_t>(2 * 8 + 3)].attribute = map::tile_attr::ResourceNode{5};
        sim.registerMap(m1);

        MORGANA_CHECK_EQ(sim.mapNpcs[1].size(), 1u);
        MORGANA_CHECK_EQ(sim.mapResources[1].size(), 1u);
        MORGANA_CHECK_EQ(sim.mapResources[1].at(spatial::TileCoord{3, 2}).currentHealth, 4);

        map::MapCell blocked;
        blocked.attribute = map::tile_attr::Blocked{};
        std::vector<WorldSimulationEvent> evs;
        MORGANA_CHECK(sim.setTileCell(1, 1, 1, blocked, &evs));
        MORGANA_CHECK(sim.isTileEdited(1, 1, 1));
        MORGANA_CHECK(!sim.isStandable(1, 1, 1));
        MORGANA_CHECK(sim.restoreTile(1, 1, 1, &evs));
        MORGANA_CHECK(!sim.isTileEdited(1, 1, 1));
        MORGANA_CHECK(sim.isStandable(1, 1, 1));

        sim.spawnOrUpdatePlayer(makeHero("p1", 1, 2, 2));
        const auto snap = sim.captureSnapshot();
        sim.stepTick(50);
        sim.stepTick(50);
        MORGANA_CHECK_EQ(sim.currentTick, 2);
        sim.restoreSnapshot(snap);
        MORGANA_CHECK_EQ(sim.currentTick, 0);
        MORGANA_CHECK(sim.players.contains("p1"));
    });

    morgana::test::runTest(ctx, "WorldSimulation movement, collision, warp, border crossing, and seams", [] {
        auto compiled = game::CompiledGame::compile(game::BlankGame::definition());
        WorldSimulation sim(compiled);

        auto m1 = makeOpenMap(1, 6, 6);
        auto m2 = makeOpenMap(2, 6, 6);
        m1.neighbors.eastMapId = 2;
        m2.neighbors.westMapId = 1;
        m1.cells[static_cast<size_t>(1 * 6 + 2)].attribute = map::tile_attr::Blocked{};
        m1.cells[static_cast<size_t>(4 * 6 + 4)].attribute = map::tile_attr::Warp{2, 2, 2, spatial::Direction::UP};
        sim.registerMap(m1);
        sim.registerMap(m2);

        auto sys = std::make_shared<DummyTickSystem>();
        sim.install(sys);
        sim.stepTick(50);
        MORGANA_CHECK_EQ(sys->ticks, 1);
        sim.modules.disabled.insert(OptionalModule::PARTIES);
        sim.stepTick(50);
        MORGANA_CHECK_EQ(sys->ticks, 1);

        sim.spawnOrUpdatePlayer(makeHero("p1", 1, 1, 1));
        // Blocked east at (2,1)
        sim.movePlayer("p1", spatial::Direction::RIGHT);
        MORGANA_CHECK_EQ(sim.players["p1"].position.tileX, 1);

        // Move south then east across neighbor border
        sim.stepTick(50);
        sim.stepTick(50);
        sim.movePlayer("p1", spatial::Direction::DOWN);
        MORGANA_CHECK_EQ(sim.players["p1"].position.tileY, 2);
        for (int i = 0; i < 5; ++i) {
            sim.stepTick(50);
            sim.stepTick(50);
            sim.movePlayer("p1", spatial::Direction::RIGHT);
        }
        MORGANA_CHECK_EQ(sim.players["p1"].position.mapId, 2);
        MORGANA_CHECK_EQ(sim.players["p1"].position.tileX, 0);

        // Test world object indexing
        entity::WorldObject obj;
        obj.id = "obj-42";
        obj.kind = "crate";
        obj.mapId = 1;
        obj.tileX = 0;
        obj.tileY = 0;
        sim.storeWorldObject(obj);
        MORGANA_CHECK(sim.worldObject("obj-42") != nullptr);
        MORGANA_CHECK(sim.worldObjectAt(1, 0, 0) != nullptr);
        MORGANA_CHECK(!sim.isStandable(1, 0, 0));
        sim.eraseWorldObject(obj);
        MORGANA_CHECK(sim.worldObject("obj-42") == nullptr);
        MORGANA_CHECK(sim.isStandable(1, 0, 0));

        // Test A* pathfinding via WorldSimulation
        const auto pr = sim.findTilePath(1, {0, 1}, {4, 1});
        MORGANA_CHECK(pr.reachedGoal);
        MORGANA_CHECK_EQ(pr.path.back(), (spatial::TileCoord{4, 1}));
    });
}
