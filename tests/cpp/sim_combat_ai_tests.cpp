#include "test_harness.hpp"

#include "morgana/domain/combat/ActionCombatModule.hpp"
#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/sim/CombatOps.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"

using namespace morgana::domain;
using namespace morgana::domain::sim;

namespace {

map::MapDefinition openMap(int id, int w = 10, int h = 10, map::MapMoral moral = map::MapMoral::SAFE_ZONE) {
    map::MapDefinition m;
    m.id = id;
    m.name = "Arena" + std::to_string(id);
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

content::NpcDefinition makeGoblin(int id, int hp = 20, int atk = 4) {
    content::NpcDefinition n;
    n.id = id;
    n.name = "Goblin";
    n.behavior = content::NpcBehavior::ATTACK_ON_SIGHT;
    n.vitals["hp"] = hp;
    n.attackDamage = atk;
    n.attackSpeedTicks = 5;
    n.moveSpeedTicks = 5;
    n.aggroRangeTiles = 4;
    n.leashRangeTiles = 8;
    n.xpReward = 25;
    return n;
}

} // namespace

void runSimCombatAiTests(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "combat_module_factory_and_noop", []() {
        auto rt = combat::makeDefaultCombatModule("realtime");
        MORGANA_CHECK_EQ(rt->id(), std::string_view("realtime"));
        auto ac = combat::makeDefaultCombatModule("action_combat");
        MORGANA_CHECK_EQ(ac->id(), std::string_view("action"));
        auto lua = combat::makeDefaultCombatModule("lua");
        MORGANA_CHECK_EQ(lua->id(), std::string_view("lua_combat"));
        auto noop = combat::makeDefaultCombatModule("noop");
        MORGANA_CHECK_EQ(noop->id(), std::string_view("noop"));
        MORGANA_CHECK(!combat::CombatModule::isCombatEnabled("none"));
        MORGANA_CHECK(combat::CombatModule::isCombatEnabled("action"));
        MORGANA_CHECK_THROWS(std::invalid_argument, combat::makeDefaultCombatModule("invalid_xyz"));
    });

    morgana::test::runTest(ctx, "melee_attack_kills_npc_and_grants_xp", []() {
        auto def = game::BlankGame::definition();
        WorldSimulation sim(std::make_unique<SeededRandomSource>(42), game::CompiledGame::compile(def));
        sim.npcs[1] = makeGoblin(1, 5, 2);
        auto m = openMap(1);
        m.npcSpawns.push_back(map::MapNpcSpawnSlot{0, 1, 3, 2, 100});
        sim.registerMap(m);
        sim.spawnOrUpdatePlayer(makeHero("p1", 1, 2, 2, spatial::Direction::RIGHT));

        item::ItemDefinition sword;
        sword.id = 10;
        sword.name = "Iron Sword";
        sword.type = item::ItemType::WEAPON;
        sword.attackDamage = 20;
        sword.attackSpeedTicks = 1;
        sword.rangeTiles = 1;
        sim.items[10] = sword;
        item::ItemStack stk;
        stk.itemId = 10;
        stk.amount = 1;
        sim.players["p1"].equipment.equipped[item::EquipmentSlot{"WEAPON"}] = stk;

        sim.currentTick = 20;
        auto evs = sim.combat->onPlayerAttack(sim, "p1");
        MORGANA_CHECK(!evs.empty());
        MORGANA_CHECK(!sim.mapNpcs[1][0].isAlive());
        MORGANA_CHECK(sim.players["p1"].xp >= 25);
    });

    morgana::test::runTest(ctx, "bullet_pattern_radial_and_spread", []() {
        WorldSimulation sim(game::CompiledGame::compile(game::BlankGame::definition()));
        sim.registerMap(openMap(1, 16, 16));
        script::effect::SpawnBulletPattern pat;
        pat.mapId = 1;
        pat.tileX = 8;
        pat.tileY = 8;
        pat.pattern = "radial";
        pat.count = 8;
        pat.damage = 5;
        pat.speedPxPerTick = 4.0f;
        pat.rangePx = 128.0f;
        pat.isFromPlayer = false;
        pat.sourceEntityId = "boss-1";
        std::vector<WorldSimulationEvent> out;
        spawnBulletPattern(sim, pat, out);
        MORGANA_CHECK_EQ(sim.mapProjectiles[1].size(), size_t(8));
        sim.stepTick(50);
        MORGANA_CHECK(sim.mapProjectiles[1].size() == 8);
    });

    morgana::test::runTest(ctx, "spell_cast_heal_and_single_target", []() {
        WorldSimulation sim(std::make_unique<SeededRandomSource>(99), game::CompiledGame::compile(game::BlankGame::definition()));
        sim.npcs[1] = makeGoblin(1, 30, 3);
        auto m = openMap(1);
        m.npcSpawns.push_back(map::MapNpcSpawnSlot{0, 1, 4, 2, 100});
        sim.registerMap(m);
        sim.spawnOrUpdatePlayer(makeHero("p1", 1, 2, 2, spatial::Direction::RIGHT));

        content::SpellDefinition heal;
        heal.id = 1;
        heal.name = "Mend";
        heal.targetType = content::SpellTargetType::SELF;
        heal.isHealing = true;
        heal.basePower = 15;
        heal.scales = false;
        heal.cooldownTicks = 10;
        sim.spells[1] = heal;

        content::SpellDefinition bolt;
        bolt.id = 2;
        bolt.name = "Spark";
        bolt.targetType = content::SpellTargetType::SINGLE_TARGET;
        bolt.basePower = 12;
        bolt.scales = false;
        bolt.rangeTiles = 5;
        bolt.cooldownTicks = 5;
        sim.spells[2] = bolt;

        const auto& lifeId = sim.game.lifeVitalId();
        sim.players["p1"].vitals[lifeId].cur = 10;
        sim.currentTick = 10;
        sim.combat->onPlayerCastSpell(sim, "p1", 1, std::nullopt, 0, 0);
        MORGANA_CHECK(sim.players["p1"].vitals[lifeId].cur > 10);

        const int beforeHp = sim.mapNpcs[1][0].vitals[lifeId].cur;
        sim.combat->onPlayerCastSpell(sim, "p1", 2, std::nullopt, 0, 0);
        MORGANA_CHECK(sim.mapNpcs[1][0].vitals[lifeId].cur < beforeHp);
    });

    morgana::test::runTest(ctx, "npc_ai_aggro_chase_and_strike", []() {
        WorldSimulation sim(std::make_unique<SeededRandomSource>(7), game::CompiledGame::compile(game::BlankGame::definition()));
        sim.npcs[1] = makeGoblin(1, 50, 5);
        auto m = openMap(1);
        m.npcSpawns.push_back(map::MapNpcSpawnSlot{0, 1, 4, 2, 100});
        sim.registerMap(m);
        sim.spawnOrUpdatePlayer(makeHero("p1", 1, 2, 2, spatial::Direction::RIGHT));
        const int startHp = sim.players["p1"].vitals[sim.game.lifeVitalId()].cur;

        for (int i = 0; i < 20; ++i) sim.stepTick(50);
        MORGANA_CHECK(sim.mapNpcs[1][0].targetEntityId == std::optional<std::string>("p1"));
        MORGANA_CHECK(sim.players["p1"].vitals[sim.game.lifeVitalId()].cur < startHp);
    });

    morgana::test::runTest(ctx, "action_combat_combo_and_hitbox", []() {
        auto def = game::BlankGame::definition();
        def.combat.module = "action";
        WorldSimulation sim(std::make_unique<SeededRandomSource>(11), game::CompiledGame::compile(def));
        sim.npcs[1] = makeGoblin(1, 40, 0);
        auto m = openMap(1);
        m.npcSpawns.push_back(map::MapNpcSpawnSlot{0, 1, 3, 2, 100});
        sim.registerMap(m);
        sim.spawnOrUpdatePlayer(makeHero("p1", 1, 2, 2, spatial::Direction::RIGHT));

        content::ActionSkillDefinition slash;
        slash.id = 1;
        slash.name = "Slash";
        slash.startupTicks = 0;
        slash.activeTicks = 2;
        slash.recoveryTicks = 2;
        content::SkillHitbox hb;
        hb.fromTick = 0;
        hb.toTick = 1;
        hb.shape = content::HitboxShape::CIRCLE;
        hb.radiusPixels = 48;
        hb.forwardPixels = 20;
        hb.hit.damagePercent = 100;
        slash.hitboxes.push_back(hb);
        sim.actionSkills[1] = slash;

        content::WeaponSetDefinition ws;
        ws.id = 1;
        ws.name = "Unarmed";
        ws.entries.push_back(content::ComboEntry{"LMB", 1});
        sim.weaponSets[1] = ws;

        const int beforeHp = sim.mapNpcs[1][0].vitals[sim.game.lifeVitalId()].cur;
        sim.combat->handleAction(sim, "p1", "input", {{"token", "LMB"}});
        sim.stepTick(50);
        MORGANA_CHECK(sim.mapNpcs[1][0].vitals[sim.game.lifeVitalId()].cur < beforeHp);
    });
}
