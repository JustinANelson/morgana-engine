#include "test_harness.hpp"

#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/replay/ReplayDiff.hpp"
#include "morgana/domain/replay/ReplayEngine.hpp"
#include "morgana/domain/sim/MasteryPhysicsSwarmOps.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"
#include "morgana/domain/validation/ContentCatalogs.hpp"

using namespace morgana::domain;
using namespace morgana::domain::sim;
using namespace morgana::domain::replay;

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

void testLifeskillAndTraining(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "lifeskill 3-tier progression & mastery/offline/AFK training", [] {
        auto def = game::BlankGame::definition();
        game::LifeskillMasteryConfig lsCfg;
        lsCfg.enabled = true;
        lsCfg.apprenticeMaxLevel = 2;
        lsCfg.journeymanMaxLevel = 3;
        lsCfg.grandmasterMaxLevel = 4;
        lsCfg.actionsPerLevel = 1;
        lsCfg.apprenticeBonusPercentPerLevel = 5;
        game::LifeskillDefinition mining;
        mining.id = "mining";
        mining.name = "Mining";
        mining.resourceCategories = {"ORE_VEIN"};
        game::LifeskillBranchDefinition gem;
        gem.id = "gemcraft";
        gem.name = "Gemcraft";
        gem.bonusPercentPerLevel = 10;
        gem.extraHarvestHitAtLevel = 3;
        mining.branches = {gem};
        lsCfg.lifeskills = {mining};
        def.lifeskillMastery = lsCfg;

        game::TrainingConfig tr;
        tr.enabled = true;
        tr.offlineHitsPerMinute = 10;
        tr.onlineAfkDailyLimitMinutes = 30;
        tr.onlineAfkHitsPerMinute = 60;
        tr.onlineAfkIntervalTicks = 20;
        def.training = tr;

        game::WeaponProficiencyConfig wp;
        wp.enabled = true;
        wp.maxLevel = 10;
        wp.hitsPerLevel = 5;
        wp.levelCurveExponent = 1.0;
        def.weaponProficiency = wp;

        WorldSimulation sim(std::make_unique<SeededRandomSource>(42), game::CompiledGame::compile(def));
        sim.wallClockMillis = 1'700'000'000'000LL;
        item::ItemDefinition ration;
        ration.id = 50;
        ration.name = "Bread";
        ration.type = item::ItemType::CONSUMABLE;
        ration.stackable = true;
        ration.trainingTier = 1;
        ration.trainingMinutes = 5;
        ration.trainingCapMinutes = 10;
        sim.items[50] = ration;

        sim.registerMap(openMap(1));
        auto p = makeHero("p1", 1, 2, 2);
        p.inventory = p.inventory.addItem(ration, 3).updatedInventory;
        sim.spawnOrUpdatePlayer(p);

        std::vector<WorldSimulationEvent> out;
        const int bonus = onLifeskillActionCompleted(sim, "p1", mining, "", out);
        MORGANA_CHECK_EQ(sim.players["p1"].lifeskillState.levelOf("mining"), 2);
        MORGANA_CHECK_EQ(bonus, 5);

        (void)unlockLifeskillBranch(sim, "p1", "gemcraft");
        MORGANA_CHECK(sim.players["p1"].lifeskillState.journeymanBranches.contains("gemcraft"));
        MORGANA_CHECK_EQ(sim.players["p1"].lifeskillState.branchLevelOf("gemcraft", 2), 3);

        content::ResourceDefinition vein;
        vein.id = 1;
        vein.category = content::ResourceCategory::ORE_VEIN;
        MORGANA_CHECK_EQ(lifeskillHarvestPower(sim, sim.players["p1"], vein), 2);

        (void)promoteLifeskillGrandmaster(sim, "p1", "gemcraft");
        MORGANA_CHECK(sim.players["p1"].lifeskillState.grandmasterBranches.contains("gemcraft"));

        (void)stepDownLifeskillBranch(sim, "p1", "gemcraft");
        MORGANA_CHECK(!sim.players["p1"].lifeskillState.grandmasterBranches.contains("gemcraft"));
        MORGANA_CHECK(sim.players["p1"].lifeskillState.journeymanBranches.contains("gemcraft"));

        (void)setTrainingFocus(sim, "p1", "WEAPON", "sword");
        (void)fuelOfflineTraining(sim, "p1", 0, 3);
        MORGANA_CHECK_EQ(sim.players["p1"].trainingState.fueledSeconds, 600);
        MORGANA_CHECK_EQ(sim.players["p1"].inventory.totalCountOf(50), 1);

        auto loggedOut = stampTrainingLogout(sim, sim.players["p1"]);
        sim.wallClockMillis += 180'000LL; // 3 minutes offline
        std::vector<WorldSimulationEvent> loginEv;
        auto loggedIn = resolveOfflineTrainingOnLogin(sim, loggedOut, loginEv);
        MORGANA_CHECK(loggedIn.weaponProficiencyLevel("sword") > 1);
        MORGANA_CHECK_EQ(loggedIn.trainingState.fueledSeconds, 420);
        sim.players["p1"] = loggedIn;

        (void)toggleAfkTraining(sim, "p1", true);
        sim.currentTick = 20;
        std::vector<WorldSimulationEvent> afkEv;
        tickOnlineAfkTraining(sim, afkEv);
        MORGANA_CHECK(sim.players["p1"].trainingState.afkUsedSecondsToday >= 1);

        (void)clearOfflineTrainingFuel(sim, "p1");
        MORGANA_CHECK_EQ(sim.players["p1"].trainingState.foodTier, 0);
    });
}

void testPhysicsAndSwarm(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "kinematic SIDE_VIEW/BELT_Z physics & deterministic swarm engine", [] {
        auto def = game::BlankGame::definition();
        game::PhysicsDefinition phys;
        phys.mode = game::PhysicsMode::SIDE_VIEW;
        phys.jumpVelocityPxPerSec = 300.0f;
        phys.gravityPxPerSec2 = 800.0f;
        phys.maxRunSpeedPxPerSec = 180.0f;
        def.physics = phys;

        game::SwarmRulesDefinition sr;
        sr.enabled = true;
        sr.maxEntitiesPerMap = 50;
        sr.contactDamageCooldownTicks = 5;
        def.swarm = sr;

        WorldSimulation sim(std::make_unique<SeededRandomSource>(7), game::CompiledGame::compile(def));
        auto m = openMap(1, 12, 12);
        for (int x = 0; x < 12; ++x) m.cells[static_cast<size_t>(10 * 12 + x)].attribute = map::tile_attr::Blocked{};
        sim.registerMap(m);
        sim.spawnOrUpdatePlayer(makeHero("p1", 1, 4, 9));

        std::vector<WorldSimulationEvent> out;
        setKinematicInput(sim, "p1", 1.0f, 0.0f);
        requestKinematicJump(sim, "p1", false);
        const float startX = sim.players["p1"].position.pixelX;
        const float startY = sim.players["p1"].position.pixelY;
        stepKinematicPhysics(sim, out);
        MORGANA_CHECK(sim.players["p1"].position.pixelX > startX);
        MORGANA_CHECK(sim.players["p1"].position.pixelY < startY);
        MORGANA_CHECK(applyKinematicImpulse(sim, "p1", 10.0f, -20.0f));
        MORGANA_CHECK(kinematicBodyOf(sim, "p1").has_value());

        auto spawned = spawnSwarm(sim, 1, "bat", 3, 5.0f, 9.0f, 4, 0.5f, 10, 4.0f, 3, 0.4f, &out);
        MORGANA_CHECK_EQ(static_cast<int>(spawned.size()), 4);
        MORGANA_CHECK_EQ(swarmCount(sim, 1, "bat"), 4);
        tickSwarms(sim, out);
        MORGANA_CHECK_EQ(clearSwarm(sim, 1, "bat", &out), 4);
        MORGANA_CHECK_EQ(swarmCount(sim, 1), 0);
    });
}

void testContentCatalogAndReplay(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "toContentCatalog, InputRecorder, ReplayPlayer & ReplayDiff", [] {
        auto makeSim = [](int64_t seed) {
            WorldSimulation sim(std::make_unique<SeededRandomSource>(seed), game::CompiledGame::compile(game::BlankGame::definition()));
            item::ItemDefinition coin;
            coin.id = 1;
            coin.name = "Coin";
            coin.type = item::ItemType::CURRENCY;
            coin.stackable = true;
            sim.items[1] = coin;
            sim.registerMap(openMap(1, 10, 10));
            return sim;
        };

        auto sim = makeSim(1234);
        auto cat = validation::toContentCatalog(sim);
        MORGANA_CHECK_EQ(cat.maps.size(), size_t(1));
        MORGANA_CHECK_EQ(cat.items.size(), size_t(1));

        InputRecorder rec(sim, 1234, 2);
        rec.apply(input::SpawnPlayer{makeHero("p1", 1, 2, 2)});
        rec.apply(input::Move{"p1", spatial::Direction::RIGHT});
        rec.apply(input::Tick{50});
        rec.apply(input::Move{"p1", spatial::Direction::DOWN});
        rec.apply(input::Tick{50});
        rec.apply(input::Tick{50});
        const ReplayLog log = rec.finish();
        MORGANA_CHECK_EQ(log.finalTick, int64_t(3));
        MORGANA_CHECK(!log.checkpoints.empty());

        auto replaySim = makeSim(1234);
        const auto res = ReplayPlayer::replay(replaySim, log);
        MORGANA_CHECK(res.ok());
        MORGANA_CHECK_EQ(res.finalHash, log.finalHash);

        auto simA = makeSim(1234);
        auto simB = makeSim(1234);
        const auto cmp = ReplayDiff::compare(simA, simB, log);
        MORGANA_CHECK(cmp.ok);
        MORGANA_CHECK(!cmp.firstDivergentTick.has_value());

        const auto ver = ReplayDiff::verifyAgainstCheckpoints([&] { return makeSim(1234); }, log);
        MORGANA_CHECK(ver.ok);

        auto wrongSeed = makeSim(9999);
        auto simGood = makeSim(1234);
        const auto diffBad = ReplayDiff::compare(simGood, wrongSeed, log);
        MORGANA_CHECK(!diffBad.ok);
        MORGANA_CHECK(!diffBad.fieldDiffs.empty());
    });
}

} // namespace

void runSimPhysicsSwarmReplayTests(morgana::test::TestContext& ctx) {
    testLifeskillAndTraining(ctx);
    testPhysicsAndSwarm(ctx);
    testContentCatalogAndReplay(ctx);
}
