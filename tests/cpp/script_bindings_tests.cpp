#include "test_harness.hpp"

#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/script/ScriptEffect.hpp"
#include "morgana/domain/sim/MasteryPhysicsSwarmOps.hpp"
#include "morgana/domain/sim/ScriptOps.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"
#include "morgana/domain/systems/BuiltInSystems.hpp"
#include "morgana/script/LuaPatternLiteralCheck.hpp"
#include "morgana/script/LuaSandbox.hpp"

#include <string>
#include <variant>
#include <vector>

namespace {

using namespace morgana::domain;
using namespace morgana::domain::sim;
using namespace morgana::domain::script;
namespace se = morgana::domain::script::effect;
using morgana::script::LuaPatternLiteralCheck;
using morgana::script::LuaSandbox;

map::MapDefinition buildTestMap() {
    map::MapDefinition m;
    m.id = 1;
    m.name = "Meadow";
    m.width = 10;
    m.height = 10;
    m.cells.resize(100);
    m.cells[static_cast<size_t>(2 * 10 + 5)].attribute = map::tile_attr::Blocked{};
    return m;
}

entity::CharacterState buildHero() {
    entity::CharacterState c;
    c.id = "hero-1";
    c.accountId = "acc-1";
    c.name = "Aria";
    c.classId = 1;
    c.level = 5;
    c.position = spatial::WorldPosition::fromTile(1, 2, 2, spatial::Direction::RIGHT, 32);
    item::ItemStack berry;
    berry.itemId = 10;
    berry.amount = 3;
    c.inventory.slots[0] = berry;
    c.vitals["hp"] = stats::VitalState{80, 100};
    return c;
}

void testPatternLiteralCheck(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "LuaPatternLiteralCheck matches comments, long strings, plain find, and method syntax", [] {
        const std::string okSrc =
            "-- string.match(s, '(a+)+-')\n"
            "--[[ s:gsub('(a+)+-', '') ]]\n"
            "local a = string.match(s, '%a+')\n"
            "local b = string.find(s, 'a+b+c+d+', 1, true)\n"
            "local c = s:match('^%d+$')\n";
        MORGANA_CHECK(LuaPatternLiteralCheck::check(okSrc).empty());

        const std::string badSrc =
            "local x = string.match(s, 'a+b+c+d+')\n"
            "local y = s:match 'a*b*c*d*'\n"
            "local z = string.find(s, [[a+b+c+d+]], 1, false)\n"
            "local w = s:gsub('a-b-c-d-', '')\n";
        const auto v = LuaPatternLiteralCheck::check(badSrc);
        MORGANA_CHECK_EQ(v.size(), static_cast<size_t>(4));
        MORGANA_CHECK_EQ(v[0].line, 1);
        MORGANA_CHECK_EQ(v[1].line, 2);
        MORGANA_CHECK_EQ(v[2].line, 3);
        MORGANA_CHECK_EQ(v[3].line, 4);
    });
}

void testWorldBindingsReadAndEffects(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "LuaSandbox world.* bindings read WorldSimulation and emit typed ScriptEffects", [] {
        auto def = game::BlankGame::definition();
        game::ClockDefinition clk;
        clk.dayLengthTicks = 1200;
        def.clock = clk;

        game::SwarmRulesDefinition sr;
        sr.enabled = true;
        sr.maxEntitiesPerMap = 64;
        def.swarm = sr;

        game::TurnRulesDefinition tr;
        tr.enabled = true;
        tr.phases = {"player", "enemy"};
        def.turns = tr;

        game::WorldObjectKind crate;
        crate.id = "crate";
        crate.name = "Crate";
        crate.maxHp = 40;
        game::WorldObjectsDefinition wo;
        wo.kinds = {crate};
        def.worldObjects = wo;

        WorldSimulation sim(std::make_unique<SeededRandomSource>(77), game::CompiledGame::compile(def));
        sim.registerMap(buildTestMap());

        item::ItemDefinition potion;
        potion.id = 10;
        potion.name = "Berry";
        potion.type = item::ItemType::CONSUMABLE;
        potion.price = 12;
        potion.stackable = true;
        potion.maxStack = 99;
        sim.items[10] = potion;

        sim.spawnOrUpdatePlayer(buildHero());
        std::vector<WorldSimulationEvent> simEvs;
        (void)spawnSwarm(sim, 1, "bat", 1, 4.0f, 4.0f, 3, 0.5f, 10, 2.0f, 2, 0.4f, &simEvs);
        (void)systems::turnStart(sim, 1, {"hero-1"}, "player", &simEvs);

        auto view = buildScriptWorldView(sim);
        std::vector<ScriptEffect> effects;
        LuaSandbox sandbox;
        sandbox.bindWorldView(*view, effects);

        const std::string script = R"(
            local p = world.get_player("hero-1")
            local m = world.get_map(1)
            local b = world.bag("hero-1")
            local it = world.get_item(10)
            local path = world.find_path(1, 2, 2, 4, 2)
            local step = world.next_step(1, 2, 2, 4, 2)
            local ray = world.raycast(1, 2, 2, 8, 2)
            local vis = world.visible_tiles(1, 2, 2, 3)
            local reach = world.reachable_tiles(1, 2, 2, 2)
            local ts = world.turn_state(1)
            local sc = world.swarm_count(1, "bat")
            local okWalk = world.is_walkable(1, 5, 2)

            world.damage_player("hero-1", 5, "hp", "trap")
            world.remove_item("hero-1", 10, 1, 1)
            world.open_window("hero-1", {
                name = "status",
                title = "Status",
                layout = "modal",
                tabs = { { id = "t1", label = "Main", active = true } },
                bars = { { label = "HP", value = 80, max = 100 } },
                cards = { { id = "c1", title = "Card", badge = "NEW", selected = true } },
                canvas_nodes = { { id = "n1", kind = "label", x = 10, y = 20, text = "Hi" } },
                canvas_width = 800,
                canvas_height = 600,
                buttons = { { id = "ok", label = "OK" } }
            })
            world.start_quest("hero-1", 3)
            world.show_message("hero-1", "Hello!")
            world.set_tile(1, 3, 3, "ground", { tileset = 1, x = 2, y = 1 })
            world.set_tile_attribute(1, 3, 3, "blocked")
            world.place_object("crate", 1, 4, 4, "hero-1", { tag = "loot" })
            world.spawn_swarm(1, { kind = "bee", count = 999, spread = 1.5, hp = 5, speed = 2, damage = 1, radius = 0.05 })
            world.physics_impulse("hero-1", 10, -20)
            world.spawn_bullet_pattern(1, { pattern = "radial", count = 6, damage = 4 })
            local spawned = world.spawn_npc(1, 1, 3, 4, { id = "guard", variant = "elite" })
            world.set_state("quest.flag", { done = true, count = 3 })
            world.skill_effect(1, "slash", 2, 3, 4, 5)

            return table.concat({
                p.name, m.width, b[1].slot, b[1].item_id, it.type,
                #path, step.dir, tostring(ray.hit), ray.x, #vis > 0 and "v" or "n",
                #reach > 0 and "r" or "n", ts.phase, sc, tostring(okWalk), spawned,
                world.clock and world.clock.phase or "none"
            }, "|")
        )";

        const auto res = sandbox.execute(script, "bindings_test");
        MORGANA_CHECK(res.ok());
        MORGANA_CHECK_EQ(
            res.value,
            std::string("Aria|10|1|10|CONSUMABLE|2|RIGHT|true|5|v|r|player|3|false|spawn-1-guard|day")
        );
        MORGANA_CHECK_EQ(effects.size(), static_cast<size_t>(14));

        // Verify 1-based Lua bag slot converted to 0-based RemoveItem slot.
        const auto* rem = std::get_if<se::RemoveItem>(&effects[1].data);
        MORGANA_CHECK(rem != nullptr && rem->slot.has_value() && *rem->slot == 0);

        // Verify OpenWindow rich parts + canvas nodes.
        const auto* win = std::get_if<se::OpenWindow>(&effects[2].data);
        MORGANA_CHECK(win != nullptr);
        MORGANA_CHECK_EQ(win->window.tabs.size(), static_cast<size_t>(1));
        MORGANA_CHECK_EQ(win->window.bars.size(), static_cast<size_t>(1));
        MORGANA_CHECK_EQ(win->window.cards.size(), static_cast<size_t>(1));
        MORGANA_CHECK_EQ(win->window.canvasNodes.size(), static_cast<size_t>(1));
        MORGANA_CHECK_EQ(win->window.canvasWidth, 800);

        // Verify SpawnSwarm clamping (count <= 512, radius >= 0.15f).
        const auto* sw = std::get_if<se::SpawnSwarm>(&effects[8].data);
        MORGANA_CHECK(sw != nullptr);
        MORGANA_CHECK_EQ(sw->count, 512);
        MORGANA_CHECK(sw->radiusTiles >= 0.149f && sw->radiusTiles <= 0.151f);

        // Verify skill_effect tile->pixel conversion ((x + 0.5) * 32).
        const auto* sk = std::get_if<se::EmitSkillEffect>(&effects[13].data);
        MORGANA_CHECK(sk != nullptr);
        MORGANA_CHECK(sk->fromX == 80.0f && sk->fromY == 112.0f && sk->toX == 144.0f && sk->toY == 176.0f);

        // Verify set_state string normalization.
        const auto* st = std::get_if<se::SetState>(&effects[12].data);
        MORGANA_CHECK(st != nullptr);
        MORGANA_CHECK_EQ(st->values.at("done"), std::string("1"));
        MORGANA_CHECK_EQ(st->values.at("count"), std::string("3"));
    });
}

void testWorldBindingValidationErrors(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "LuaSandbox world.* rejects invalid layer, non-settable tile attribute, and bad event command", [] {
        WorldSimulation sim(std::make_unique<SeededRandomSource>(1), game::CompiledGame::compile(game::BlankGame::definition()));
        sim.registerMap(buildTestMap());
        auto view = buildScriptWorldView(sim);
        std::vector<ScriptEffect> effects;
        LuaSandbox sandbox;
        sandbox.bindWorldView(*view, effects);

        const auto badLayer = sandbox.execute("world.set_tile(1, 0, 0, 'sky', { tileset = 1, x = 0, y = 0 })");
        MORGANA_CHECK(!badLayer.ok());
        MORGANA_CHECK(badLayer.error.find("unknown layer") != std::string::npos);

        const auto badAttr = sandbox.execute("world.set_tile_attribute(1, 0, 0, { type = 'resource_node', resourceId = 1 })");
        MORGANA_CHECK(!badAttr.ok());
        MORGANA_CHECK(badAttr.error.find("cannot be set by a script") != std::string::npos);

        const auto badCmd = sandbox.execute("world.run_command('hero-1', { _type = 'does_not_exist' })");
        MORGANA_CHECK(!badCmd.ok());
        MORGANA_CHECK(badCmd.error.find("not a valid event command") != std::string::npos);
        MORGANA_CHECK(effects.empty());
    });
}

} // namespace

void runScriptBindingsTests(morgana::test::TestContext& ctx) {
    testPatternLiteralCheck(ctx);
    testWorldBindingsReadAndEffects(ctx);
    testWorldBindingValidationErrors(ctx);
}
