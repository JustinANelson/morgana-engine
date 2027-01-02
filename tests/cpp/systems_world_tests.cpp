#include "test_harness.hpp"

#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"
#include "morgana/domain/systems/BuiltInSystems.hpp"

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

entity::CharacterState makePlayer(const std::string& id, int mapId, int x, int y) {
    entity::CharacterState c;
    c.id = id;
    c.accountId = "acc-" + id;
    c.name = id;
    c.classId = 1;
    c.level = 1;
    c.position = spatial::WorldPosition::fromTile(mapId, x, y, spatial::Direction::RIGHT, 32);
    return c;
}

void testWorldFlagsAndRelationships(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "world flags toggle state and relationships handle gifts and points", [] {
        auto def = game::BlankGame::definition();
        game::WorldFlagsDefinition wf;
        wf.flags = {game::WorldFlagDefinition{"bridge_open", "Bridge Open", ""}};
        def.worldFlags = wf;

        game::RelationshipsDefinition rel;
        rel.pointsPerHeart = 100;
        rel.maxHearts = 10;
        rel.giftsPerDay = 1;
        rel.giftsPerWeek = 2;
        game::VillagerDefinition v;
        v.npcId = 5;
        v.loved = {20};
        rel.villagers = {v};
        def.relationships = rel;

        WorldSimulation sim(std::make_unique<SeededRandomSource>(7), game::CompiledGame::compile(def));
        sim.install(systems::makeWorldFlagSystem());
        sim.install(systems::makeRelationshipSystem());
        sim.registerMap(openMap(1));

        content::NpcDefinition npcDef;
        npcDef.id = 5;
        npcDef.name = "Mira";
        sim.npcs[5] = npcDef;

        item::ItemDefinition flower;
        flower.id = 20;
        flower.name = "Lily";
        flower.type = item::ItemType::MATERIAL;
        flower.stackable = true;
        sim.items[20] = flower;

        auto p = makePlayer("p1", 1, 2, 2);
        p.inventory = p.inventory.addItem(flower, 3).updatedInventory;
        sim.spawnOrUpdatePlayer(p);

        std::vector<WorldSimulationEvent> out;
        MORGANA_CHECK(!systems::worldFlagIsSet(sim, "bridge_open"));
        MORGANA_CHECK(systems::worldFlagState(sim, "bridge_open") == std::optional<bool>(false));
        MORGANA_CHECK(!systems::worldFlagState(sim, "unknown_flag").has_value());
        MORGANA_CHECK(systems::worldFlagSet(sim, "bridge_open", true, out));
        MORGANA_CHECK(systems::worldFlagIsSet(sim, "bridge_open"));

        const auto preview = systems::relationshipPreviewGift(sim, "p1", 5, 20);
        MORGANA_CHECK(preview.allowed);
        MORGANA_CHECK_EQ(preview.taste, std::string("loved"));
        MORGANA_CHECK_EQ(preview.points, 80);

        MORGANA_CHECK(systems::relationshipGiveGift(sim, "p1", 5, 20, out));
        MORGANA_CHECK_EQ(sim.players["p1"].inventory.totalCountOf(20), 2);
        const auto view = systems::relationshipView(sim, "p1", 5);
        MORGANA_CHECK(view.has_value());
        MORGANA_CHECK_EQ(view->points, 80);
        MORGANA_CHECK_EQ(view->giftsToday, 1);

        // Daily limit enforced.
        MORGANA_CHECK(!systems::relationshipGiveGift(sim, "p1", 5, 20, out));
        MORGANA_CHECK(systems::relationshipAddPoints(sim, "p1", 5, 30, out));
        MORGANA_CHECK_EQ(systems::relationshipView(sim, "p1", 5)->hearts, 1);
    });
}

void testHousingAndTrade(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "housing access/upgrade and trade exchange items atomically", [] {
        auto def = game::BlankGame::definition();
        game::HousingDefinition hd;
        hd.enabled = true;
        hd.defaultAccess = entity::HomeAccessPolicy::FRIENDS;
        hd.tiers = {
            game::HousingTierDefinition{1, "Cottage", 10, 2, 2, 10},
            game::HousingTierDefinition{2, "Villa", 11, 2, 2, 25}
        };
        def.housing = hd;

        WorldSimulation sim(std::make_unique<SeededRandomSource>(9), game::CompiledGame::compile(def));
        sim.install(systems::makeHousingSystem());
        sim.registerMap(openMap(1));
        auto t1 = openMap(10);
        t1.instanced = true;
        sim.registerMap(t1);
        auto t2 = openMap(11);
        t2.instanced = true;
        sim.registerMap(t2);

        item::ItemDefinition coin;
        coin.id = 1;
        coin.name = "Gold";
        coin.type = item::ItemType::CURRENCY;
        coin.stackable = true;
        sim.items[1] = coin;

        auto p1 = makePlayer("p1", 1, 2, 2);
        p1.inventory = p1.inventory.addItem(coin, 100).updatedInventory;
        auto p2 = makePlayer("p2", 1, 3, 2);
        p2.inventory = p2.inventory.addItem(coin, 25).updatedInventory;
        sim.spawnOrUpdatePlayer(p1);
        sim.spawnOrUpdatePlayer(p2);

        std::vector<WorldSimulationEvent> out;
        auto home = systems::housingEnsureHome(sim, "p1", 1);
        MORGANA_CHECK(home.has_value());
        MORGANA_CHECK(systems::housingCanEnter(sim, sim.players["p1"], "p1"));
        MORGANA_CHECK(!systems::housingCanEnter(sim, sim.players["p2"], "p1"));
        MORGANA_CHECK(systems::housingInvite(sim, "p1", "p2"));
        MORGANA_CHECK(systems::housingCanEnter(sim, sim.players["p2"], "p1"));

        auto entered = systems::housingEnterHome(sim, sim.players["p1"], "p1", out);
        MORGANA_CHECK(entered.first);
        MORGANA_CHECK(systems::homeOwnerOfMap(sim, sim.players["p1"].position.mapId) == std::optional<std::string>("p1"));
        auto upgraded = systems::housingUpgradeHome(sim, "p1", 2, out);
        MORGANA_CHECK(upgraded.first);
        MORGANA_CHECK(systems::housingLeaveHome(sim, sim.players["p1"], out));
        MORGANA_CHECK_EQ(sim.players["p1"].position.mapId, 1);

        // Trade between p1 and p2
        (void)systems::initiateTradeImpl(sim, "p1", "p2");
        (void)systems::addTradeOfferItemImpl(sim, "p1", 0, 40);
        (void)systems::addTradeOfferItemImpl(sim, "p2", 0, 10);
        (void)systems::lockAndConfirmTradeImpl(sim, "p1", false);
        (void)systems::lockAndConfirmTradeImpl(sim, "p2", false);
        (void)systems::lockAndConfirmTradeImpl(sim, "p1", true);
        (void)systems::lockAndConfirmTradeImpl(sim, "p2", true);
        MORGANA_CHECK_EQ(sim.players["p1"].inventory.totalCountOf(1), 70);
        MORGANA_CHECK_EQ(sim.players["p2"].inventory.totalCountOf(1), 55);
    });
}

void testNpcScheduleViewAndGuildWarAndTerritory(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "npc schedule view, stall state, and territory helpers", [] {
        auto def = game::BlankGame::definition();
        game::ClockDefinition clk;
        clk.dayLengthTicks = 2400;
        def.clock = clk;

        game::NpcSchedulesDefinition ns;
        game::NpcStop st;
        st.at = "00:00";
        st.mapId = 1;
        st.x = 5;
        st.y = 5;
        game::NpcRoutine rt;
        rt.npcId = 7;
        rt.stops = {st};
        ns.routines = {rt};
        def.npcSchedules = ns;

        WorldSimulation sim(std::make_unique<SeededRandomSource>(11), game::CompiledGame::compile(def));
        sim.install(systems::makeNpcScheduleSystem());
        sim.install(systems::makeStallSystem());
        sim.install(systems::makeTerritorySystem());
        sim.registerMap(openMap(1));
        content::NpcDefinition nd;
        nd.id = 7;
        nd.name = "Baker";
        sim.npcs[7] = nd;

        const auto sv = systems::npcScheduleView(sim, 7);
        MORGANA_CHECK(sv.has_value());
        MORGANA_CHECK_EQ(sv->stopX, 5);
        MORGANA_CHECK_EQ(sv->stopY, 5);
        MORGANA_CHECK(!systems::isStalled(sim, "p1"));
        MORGANA_CHECK(!systems::territoryIsAllowedByOwner(sim, "p1", "p1"));
        MORGANA_CHECK(!systems::territoryIsAllowedByOwner(sim, "p1", "p2"));
    });
}

} // namespace

void runSystemsWorldTests(morgana::test::TestContext& ctx) {
    testWorldFlagsAndRelationships(ctx);
    testHousingAndTrade(ctx);
    testNpcScheduleViewAndGuildWarAndTerritory(ctx);
}
