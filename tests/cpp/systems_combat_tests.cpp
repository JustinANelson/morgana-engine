#include "test_harness.hpp"

#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"
#include "morgana/domain/systems/BuiltInSystems.hpp"

using namespace morgana::domain;
using namespace morgana::domain::sim;

namespace {

map::MapDefinition openMap(int id, int w = 12, int h = 12, map::MapMoral moral = map::MapMoral::OPEN_PVP) {
    map::MapDefinition m;
    m.id = id;
    m.name = "Map" + std::to_string(id);
    m.width = w;
    m.height = h;
    m.moral = moral;
    m.cells.resize(static_cast<size_t>(w * h));
    return m;
}

entity::CharacterState makeHero(const std::string& id, int mapId, int x, int y, spatial::Direction dir = spatial::Direction::RIGHT) {
    entity::CharacterState c;
    c.id = id;
    c.accountId = "acc-" + id;
    c.name = id;
    c.classId = 1;
    c.level = 1;
    c.position = spatial::WorldPosition::fromTile(mapId, x, y, dir, 32);
    return c;
}

void testRebirthPromotionRespecAndDurability(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "rebirth, promotion, respec, class change, and durability", [] {
        auto def = game::BlankGame::definition();
        game::RebirthDefinition rb;
        rb.enabled = true;
        rb.minLevel = 10;
        rb.resetLevel = 1;
        rb.maxRebirths = 2;
        rb.bonusStatPointsPerRebirth = 5;
        def.rebirth = rb;

        game::PromotionDefinition pr;
        pr.enabled = true;
        game::PromotionTier pt;
        pt.name = "Knight";
        pt.minLevel = 5;
        pt.bonusStatPoints = 3;
        pr.tiers = {pt};
        def.promotion = pr;

        game::DurabilityDefinition dur;
        dur.enabled = true;
        dur.weaponWearChancePercent = 100;
        dur.armorWearChancePercent = 100;
        dur.wearPerHit = 15;
        def.durability = dur;

        WorldSimulation sim(std::make_unique<SeededRandomSource>(42), game::CompiledGame::compile(def));
        sim.install(systems::makeRebirthSystem());
        sim.install(systems::makePromotionSystem());
        sim.install(systems::makeDurabilitySystem());
        sim.install(systems::makeRespecSystem());

        item::ItemDefinition gold;
        gold.id = 1;
        gold.name = "Gold";
        gold.type = item::ItemType::CURRENCY;
        gold.stackable = true;
        sim.items[1] = gold;

        item::ItemDefinition sword;
        sword.id = 10;
        sword.name = "Blade";
        sword.type = item::ItemType::WEAPON;
        sword.price = 100;
        sword.attackDamage = 10;
        sim.items[10] = sword;

        content::ClassDefinition c1;
        c1.id = 1;
        c1.name = "Warrior";
        c1.statPointsPerLevel = 3;
        sim.classes[1] = c1;

        content::ClassDefinition c2;
        c2.id = 2;
        c2.name = "Mage";
        c2.statPointsPerLevel = 4;
        sim.classes[2] = c2;

        sim.registerMap(openMap(1));
        auto p = makeHero("p1", 1, 2, 2);
        p.level = 10;
        p.inventory = p.inventory.addItem(gold, 5000).updatedInventory;
        item::ItemStack w;
        w.itemId = 10;
        w.amount = 1;
        w.durability = 100;
        p.equipment.equipped[item::EquipmentSlot{"WEAPON"}] = w;
        sim.spawnOrUpdatePlayer(p);

        std::vector<WorldSimulationEvent> out;
        MORGANA_CHECK(sim.runSystemCommand("p1", event::cmd::Promote{}, out));
        MORGANA_CHECK_EQ(sim.players["p1"].variables["promotion"], 1);
        MORGANA_CHECK_EQ(sim.players["p1"].unspentStatPoints, 3);

        MORGANA_CHECK(sim.runSystemCommand("p1", event::cmd::Rebirth{2}, out));
        MORGANA_CHECK_EQ(sim.players["p1"].level, 1);
        MORGANA_CHECK_EQ(sim.players["p1"].classId, 2);
        MORGANA_CHECK_EQ(sim.players["p1"].variables["rebirths"], 1);

        sim.afterAttack("p1", out);
        MORGANA_CHECK_EQ(sim.players["p1"].equipment.getEquipped(item::EquipmentSlot{"WEAPON"})->durability, 85);

        MORGANA_CHECK(sim.runSystemCommand("p1", event::cmd::RepairGear{1}, out));
        MORGANA_CHECK_EQ(sim.players["p1"].equipment.getEquipped(item::EquipmentSlot{"WEAPON"})->durability, 100);

        MORGANA_CHECK(sim.runSystemCommand("p1", event::cmd::ChangeClass{1, 1, 0}, out));
        MORGANA_CHECK_EQ(sim.players["p1"].classId, 1);
    });
}

void testBountyStanceBoonsSkillsGrappleAndThreat(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "bounty, combat stance, boons, skill tree, grapple, threat, boss & companion", [] {
        auto def = game::BlankGame::definition();
        game::CombatStanceDefinition cs;
        cs.defaultPermission = game::StancePermission::OPTIONAL;
        cs.armTicks = 0;
        cs.disarmTicks = 0;
        cs.switchTicks = 0;
        def.combatStance = cs;

        game::BoonDefinition b;
        b.id = "fury";
        b.name = "Fury";
        b.maxStacks = 2;
        b.runOnly = true;
        b.weight = 100;
        b.attackDamageBonus = 5;
        def.boons = {b};

        game::SkillTreeDefinition st;
        st.enabled = true;
        st.pointsPerLevel = 1;
        game::SkillNodeDefinition sn;
        sn.id = "slash";
        sn.name = "Heavy Slash";
        sn.maxRank = 2;
        sn.minLevel = 1;
        sn.attackDamageBonus = 4;
        st.nodes = {sn};
        def.skillTree = st;

        def.combat.npcs.threatSwitchPercent = 110;
        def.combat.npcs.tauntThreatPercent = 120;

        WorldSimulation sim(std::make_unique<SeededRandomSource>(9), game::CompiledGame::compile(def));
        sim.install(systems::makeBountySystem());
        sim.install(systems::makeCombatStanceSystem());
        sim.install(systems::makeBoonSystem());
        sim.install(systems::makeSkillTreeSystem());
        sim.install(systems::makeGrappleSystem());
        sim.install(systems::makeThreatSystem());
        sim.install(systems::makeBossEncounterSystem());
        sim.install(systems::makeCompanionSystem());

        item::ItemDefinition gold;
        gold.id = 1;
        gold.name = "Gold";
        gold.type = item::ItemType::CURRENCY;
        gold.stackable = true;
        sim.items[1] = gold;

        auto m = openMap(1);
        m.cells[static_cast<size_t>(2 * 12 + 3)].attribute = map::tile_attr::Blocked{};
        m.cells[static_cast<size_t>(2 * 12 + 5)].attribute = map::tile_attr::GrappleAnchor{};
        sim.registerMap(m);

        auto p1 = makeHero("p1", 1, 2, 2, spatial::Direction::RIGHT);
        p1.level = 2;
        p1.inventory = p1.inventory.addItem(gold, 200).updatedInventory;
        auto p2 = makeHero("p2", 1, 8, 2, spatial::Direction::LEFT);
        sim.spawnOrUpdatePlayer(p1);
        sim.spawnOrUpdatePlayer(p2);

        std::vector<WorldSimulationEvent> out;
        MORGANA_CHECK(sim.runChatCommand(sim.players["p1"], {"bounty", "set", "p2", "50"}, out));
        MORGANA_CHECK_EQ(sim.bounties["p2"], int64_t(50));
        systems::bountyOnPlayerKilled(sim, "p1", sim.players["p2"], out);
        MORGANA_CHECK_EQ(sim.players["p1"].inventory.totalCountOf(1), 200);
        MORGANA_CHECK(!sim.bounties.contains("p2"));

        MORGANA_CHECK(sim.runChatCommand(sim.players["p1"], {"stance", "pvp"}, out));
        MORGANA_CHECK(sim.players["p1"].stance == entity::Stance::PVP);

        MORGANA_CHECK(sim.runChatCommand(sim.players["p1"], {"boon", "offer"}, out));
        MORGANA_CHECK(sim.runChatCommand(sim.players["p1"], {"boon", "pick", "1"}, out));
        MORGANA_CHECK_EQ(game::BuildBonuses::boonStacks(sim.players["p1"], "fury"), 1);
        systems::clearRunOnlyBoons(sim, "p1", out);
        MORGANA_CHECK_EQ(game::BuildBonuses::boonStacks(sim.players["p1"], "fury"), 0);

        MORGANA_CHECK(sim.runChatCommand(sim.players["p1"], {"skills", "learn", "slash"}, out));
        MORGANA_CHECK_EQ(game::BuildBonuses::skillRank(sim.players["p1"], "slash"), 1);

        auto gr = systems::grappleCharacter(sim, "p1", 6);
        MORGANA_CHECK(!gr.empty());
        MORGANA_CHECK_EQ(sim.players["p1"].position.tileX, 5);

        entity::MapNpcInstance npc;
        npc.instanceId = "n1";
        npc.mapId = 1;
        npc.vitals["hp"] = {100, 100};
        auto hit = sim.monsterHit(npc, sim.players["p1"], 40);
        MORGANA_CHECK(hit.has_value());
        MORGANA_CHECK_EQ(hit->threat.at("p1"), 40);
        auto taunted = sim.tauntedMonster(*hit, sim.players["p2"]);
        MORGANA_CHECK(taunted.threat.at("p2") > 40);
    });
}

void testArenaQueueAndMatch(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "arena queue, pairing, match start, and combat arbitration", [] {
        auto def = game::BlankGame::definition();
        game::ArenaDefinition arena;
        arena.enabled = true;
        arena.mapId = 2;
        arena.teamSizes = {1};
        arena.teamASpawns = {{1, 1}};
        arena.teamBSpawns = {{8, 8}};
        arena.countdownTicks = 2;
        arena.matchTicks = 100;
        def.arena = arena;

        WorldSimulation sim(std::make_unique<SeededRandomSource>(5), game::CompiledGame::compile(def));
        sim.install(systems::makeArenaSystem());
        sim.registerMap(openMap(1));
        sim.registerMap(openMap(2));
        sim.spawnOrUpdatePlayer(makeHero("a", 1, 2, 2));
        sim.spawnOrUpdatePlayer(makeHero("b", 1, 4, 2));

        std::vector<WorldSimulationEvent> out;
        MORGANA_CHECK(sim.runChatCommand(sim.players["a"], {"arena", "join", "1"}, out));
        MORGANA_CHECK(sim.runChatCommand(sim.players["b"], {"arena", "join", "1"}, out));
        MORGANA_CHECK_EQ(sim.arenaQueue.size(), size_t(2));

        sim.currentTick = 20;
        sim.tickSystems(TickStage::AFTER_EVENTS, out);
        MORGANA_CHECK_EQ(sim.arenaMatches.size(), size_t(1));
        MORGANA_CHECK(sim.arenaQueue.empty());
        // Before countdown ends, cannot fight
        auto beforeFight = sim.arbitratedMayFight(sim.players["a"], sim.players["b"]);
        MORGANA_CHECK(beforeFight.has_value() && !*beforeFight);
        sim.currentTick = 22;
        auto duringFight = sim.arbitratedMayFight(sim.players["a"], sim.players["b"]);
        MORGANA_CHECK(duringFight.has_value() && *duringFight);
    });
}

} // namespace

void runSystemsCombatTests(morgana::test::TestContext& ctx) {
    testRebirthPromotionRespecAndDurability(ctx);
    testBountyStanceBoonsSkillsGrappleAndThreat(ctx);
    testArenaQueueAndMatch(ctx);
}
