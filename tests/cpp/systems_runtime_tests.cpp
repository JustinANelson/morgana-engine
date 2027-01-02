#include "test_harness.hpp"

#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/replay/ReplayEngine.hpp"
#include "morgana/domain/sim/MasteryPhysicsSwarmOps.hpp"
#include "morgana/domain/sim/SimExtensionHooks.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"
#include "morgana/domain/systems/BuiltInSystems.hpp"

#include <string>
#include <vector>

using namespace morgana::domain;
using namespace morgana::domain::sim;

namespace {

map::MapDefinition openMap(int id, int w = 12, int h = 12) {
    map::MapDefinition m;
    m.id = id;
    m.name = "Map" + std::to_string(id);
    m.width = w;
    m.height = h;
    m.cells.resize(static_cast<size_t>(w * h));
    return m;
}

entity::CharacterState makeHero(const std::string& id, int mapId, int x, int y) {
    entity::CharacterState c;
    c.id = id;
    c.accountId = "acc-" + id;
    c.name = id;
    c.classId = 1;
    c.level = 1;
    c.position = spatial::WorldPosition::fromTile(mapId, x, y, spatial::Direction::RIGHT, 32);
    return c;
}

void testInstalledSystemsAndAutoTick(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "WorldSimulation installs all 37 built-in systems in Kotlin order", [] {
        auto def = game::BlankGame::definition();
        WorldSimulation sim(std::make_unique<SeededRandomSource>(42), game::CompiledGame::compile(def));
        const auto statuses = sim.systemStatus();
        MORGANA_CHECK_EQ(sim.systems.size(), static_cast<size_t>(37));
        MORGANA_CHECK_EQ(statuses.size(), allOptionalModules().size());
        MORGANA_CHECK_EQ(statuses.front().key, std::string("parties"));
        MORGANA_CHECK_EQ(statuses.back().key, std::string("lifeskillMastery"));
        MORGANA_CHECK(simExtensionHooks().grapple != nullptr);
        MORGANA_CHECK(simExtensionHooks().placeWorldObject != nullptr);
        MORGANA_CHECK(simExtensionHooks().startTurns != nullptr);
        MORGANA_CHECK(simExtensionHooks().scheduleOnce != nullptr);
    });

    morgana::test::runTest(ctx, "stepTick auto-dispatches PhysicsSystem and SwarmSystem", [] {
        auto def = game::BlankGame::definition();
        game::PhysicsDefinition phys;
        phys.mode = game::PhysicsMode::SIDE_VIEW;
        phys.jumpVelocityPxPerSec = 300.0f;
        phys.gravityPxPerSec2 = 800.0f;
        phys.maxRunSpeedPxPerSec = 180.0f;
        def.physics = phys;

        game::SwarmRulesDefinition sr;
        sr.enabled = true;
        sr.maxEntitiesPerMap = 64;
        sr.contactDamageCooldownTicks = 5;
        def.swarm = sr;

        WorldSimulation sim(std::make_unique<SeededRandomSource>(42), game::CompiledGame::compile(def));
        auto m = openMap(1);
        for (int x = 0; x < 12; ++x) m.cells[static_cast<size_t>(10 * 12 + x)].attribute = map::tile_attr::Blocked{};
        sim.registerMap(m);
        sim.spawnOrUpdatePlayer(makeHero("p1", 1, 4, 9));
        std::vector<WorldSimulationEvent> out;
        setKinematicInput(sim, "p1", 1.0f, 0.0f);
        requestKinematicJump(sim, "p1", false);
        const float startY = sim.players["p1"].position.pixelY;
        (void)spawnSwarm(sim, 1, "bat", 1, 5.0f, 9.0f, 3, 0.5f, 10, 4.0f, 2, 0.4f, &out);
        (void)sim.stepTick(50);
        MORGANA_CHECK(sim.players["p1"].position.pixelY < startY);
    });
}

void testWorldStateTurnsSchedulerInstancingAndScripted(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "world objects, turns, scheduler, instancing, runs, and scripted hooks", [] {
        auto def = game::BlankGame::definition();
        game::WorldObjectKind crate;
        crate.id = "crate";
        crate.name = "Crate";
        crate.maxHp = 50;
        crate.attackable = true;
        game::WorldObjectsDefinition wo;
        wo.kinds = {crate};
        def.worldObjects = wo;

        game::TurnRulesDefinition tr;
        tr.enabled = true;
        tr.phases = {"player", "enemy"};
        tr.turnDurationTicks = 20;
        tr.autoAdvance = true;
        def.turns = tr;

        game::RunRulesDefinition rr;
        rr.enabled = true;
        rr.allowCustomSeed = true;
        def.runs = rr;

        WorldSimulation sim(std::make_unique<SeededRandomSource>(99), game::CompiledGame::compile(def));
        sim.registerMap(openMap(1));
        auto instTmpl = openMap(2);
        instTmpl.instanced = true;
        sim.registerMap(instTmpl);

        sim.spawnOrUpdatePlayer(makeHero("p1", 1, 2, 2));
        sim.spawnOrUpdatePlayer(makeHero("p2", 1, 4, 2));
        std::vector<WorldSimulationEvent> out;

        // World state place / damage / heal / remove
        const auto placed = systems::worldStatePlace(sim, "crate", 1, 3, 2, std::string_view("p1"), std::nullopt, {}, out);
        MORGANA_CHECK(std::holds_alternative<WorldObjectPlaced>(placed));
        const auto oid = std::get<WorldObjectPlaced>(placed).obj.id;
        MORGANA_CHECK(systems::worldStateDamage(sim, oid, 20, out));
        MORGANA_CHECK_EQ(sim.worldObject(oid)->hp, 30);
        MORGANA_CHECK(systems::worldStateHeal(sim, oid, 15, out));
        MORGANA_CHECK_EQ(sim.worldObject(oid)->hp, 45);
        MORGANA_CHECK(systems::worldStateStrike(sim, sim.players["p1"], *sim.worldObject(oid), 10, out));
        MORGANA_CHECK_EQ(sim.worldObject(oid)->hp, 35);
        MORGANA_CHECK(systems::worldStateRemove(sim, oid, "test", out));
        MORGANA_CHECK(sim.worldObject(oid) == nullptr);

        // Turn engine
        const auto ts = systems::turnStart(sim, 1, {"p1", "p2"}, "", &out);
        MORGANA_CHECK(ts.has_value());
        MORGANA_CHECK(sim.actionBlocked("p2", PlayerActivity::MOVE));
        MORGANA_CHECK(!sim.actionBlocked("p1", PlayerActivity::MOVE));
        const auto adv = systems::turnAdvance(sim, 1, &out);
        MORGANA_CHECK_EQ(adv->activeParticipantId, std::string("p2"));
        MORGANA_CHECK(systems::turnEnd(sim, 1, &out));

        // Scheduler one-shot
        (void)replay::applySimInput(sim, replay::input::WallClock{1'700'000'000'000LL});
        MORGANA_CHECK(systems::schedulerScheduleOnce(sim, "raid1", 1'700'000'010'000LL, "Raid", {5}, {}));
        auto warnEvs = replay::applySimInput(sim, replay::input::WallClock{1'700'000'006'000LL});
        MORGANA_CHECK(!warnEvs.empty());
        auto fireEvs = replay::applySimInput(sim, replay::input::WallClock{1'700'000'011'000LL});
        MORGANA_CHECK(!fireEvs.empty());

        // Instancing route
        const auto* routed = sim.routedMap(sim.players["p1"], sim.maps.at(2), 1, 1, out);
        MORGANA_CHECK(routed != nullptr);
        MORGANA_CHECK(MapInstances::isInstanceId(routed->id));

        // Run lifecycle chat command
        MORGANA_CHECK(sim.runChatCommand(sim.players["p1"], {"seed", "12345"}, out));
        MORGANA_CHECK_EQ(sim.customRunSeeds["p1"], int64_t(12345));
        MORGANA_CHECK(sim.runChatCommand(sim.players["p1"], {"run"}, out));
    });
}

} // namespace

void runSystemsRuntimeTests(morgana::test::TestContext& ctx) {
    testInstalledSystemsAndAutoTick(ctx);
    testWorldStateTurnsSchedulerInstancingAndScripted(ctx);
}
