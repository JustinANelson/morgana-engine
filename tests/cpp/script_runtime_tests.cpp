#include "test_harness.hpp"

#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/script/ScriptEffect.hpp"
#include "morgana/domain/sim/EventAdminOps.hpp"
#include "morgana/domain/sim/ScriptOps.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"
#include "morgana/script/LuaScriptRuntime.hpp"
#include "morgana/script/LuaScriptValidator.hpp"

#include <fstream>
#include <sstream>
#include <string>
#include <variant>
#include <vector>

namespace {

using namespace morgana::domain;
using namespace morgana::domain::sim;
using namespace morgana::domain::script;
namespace se = morgana::domain::script::effect;
using morgana::script::LuaScriptRuntime;
using morgana::script::LuaScriptValidator;
using morgana::script::ScriptValidationInvalid;
using morgana::script::ScriptValidationValid;

std::string readRepoFile(const std::string& relPath) {
    const std::string full = std::string(MORGANA_REPO_ROOT) + "/" + relPath;
    std::ifstream ifs(full);
    if (!ifs) return {};
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

map::MapDefinition openMap(int id = 1) {
    map::MapDefinition m;
    m.id = id;
    m.name = "Stage" + std::to_string(id);
    m.width = 10;
    m.height = 10;
    m.cells.resize(100);
    return m;
}

entity::CharacterState makeHero(const std::string& id = "p1", const std::string& name = "Hero") {
    entity::CharacterState c;
    c.id = id;
    c.accountId = "acc1";
    c.name = name;
    c.classId = 1;
    c.level = 5;
    c.position = spatial::WorldPosition::fromTile(1, 2, 2, spatial::Direction::DOWN, 32);
    c.vitals["hp"] = stats::VitalState{100, 100};
    return c;
}

void testValidator(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "LuaScriptValidator checks forbidden tokens, syntax errors, and pattern limits", [] {
        const auto ok = LuaScriptValidator::validate("mod_ok", "return 1 + 2");
        MORGANA_CHECK(std::holds_alternative<ScriptValidationValid>(ok));

        const auto badTok = LuaScriptValidator::validate("mod_io", "io.open('x')");
        MORGANA_CHECK(std::holds_alternative<ScriptValidationInvalid>(badTok));
        MORGANA_CHECK(std::get<ScriptValidationInvalid>(badTok).message.find("io.") != std::string::npos);

        const auto badSyn = LuaScriptValidator::validate("mod_syn", "local a = 1\nif then end");
        MORGANA_CHECK(std::holds_alternative<ScriptValidationInvalid>(badSyn));
        MORGANA_CHECK_EQ(std::get<ScriptValidationInvalid>(badSyn).line.value_or(0), 2);

        const auto badPat = LuaScriptValidator::validate("mod_pat", "local x = string.match(s, 'a+b+c+d+')");
        MORGANA_CHECK(std::holds_alternative<ScriptValidationInvalid>(badPat));
        MORGANA_CHECK_EQ(std::get<ScriptValidationInvalid>(badPat).line.value_or(0), 1);
    });
}

void testBlankGameScriptEndToEnd(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "LuaScriptRuntime runs games/blank/scripts/main.lua inside WorldSimulation", [] {
        const std::string src = readRepoFile("games/blank/scripts/main.lua");
        MORGANA_CHECK(!src.empty());
        MORGANA_CHECK(std::holds_alternative<ScriptValidationValid>(LuaScriptValidator::validate("main", src)));

        auto rtPtr = std::make_unique<LuaScriptRuntime>();
        auto* rt = rtPtr.get();
        WorldSimulation sim(
            std::make_unique<SeededRandomSource>(42),
            game::CompiledGame::compile(game::BlankGame::definition()),
            std::move(rtPtr)
        );
        sim.registerMap(openMap(1));
        sim.spawnOrUpdatePlayer(makeHero("p1", "Aria"));

        auto view = buildScriptWorldView(sim);
        const auto loaded = rt->loadModule("main", src, *view);
        MORGANA_CHECK(std::holds_alternative<ScriptCompileSuccess>(loaded));
        MORGANA_CHECK(rt->hasModule("main"));
        MORGANA_CHECK_EQ(rt->loadedModules().size(), static_cast<size_t>(1));

        auto out = executeAdminSlashCommandImpl(sim, "p1", "/hello");
        bool sawGreet = false;
        for (const auto& ev : out) {
            if (const auto* chat = std::get_if<ev::ChatEmitted>(&ev)) {
                if (chat->message.find("Aria") != std::string::npos) sawGreet = true;
            }
        }
        MORGANA_CHECK(sawGreet);

        auto actEvs = handleActionImpl(sim, "p1", "scout", {});
        bool sawFloat = false;
        for (const auto& ev : actEvs) {
            if (const auto* fl = std::get_if<ev::FloatingTextEmitted>(&ev)) {
                if (fl->text == "*scouting*") sawFloat = true;
            }
        }
        MORGANA_CHECK(sawFloat);
    });
}

void testAllHooksAndValidation(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "LuaScriptRuntime registers and dispatches all core and world hooks", [] {
        LuaScriptRuntime rt;
        WorldSimulation sim(std::make_unique<SeededRandomSource>(7), game::CompiledGame::compile(game::BlankGame::definition()));
        sim.registerMap(openMap(1));
        sim.spawnOrUpdatePlayer(makeHero("p1", "Hero"));
        auto view = buildScriptWorldView(sim);

        const std::string pluginSrc = R"(
            register.plugin{
                id = "demo_plugin",
                name = "Demo",
                version = "1.0",
                requires = {"parties"},
                replaces = {"threat"}
            }
            register.formula("double_plus", function(p, w) return p.x * 2 + w.tick end)
            register.event_command("ping_ev", function(player, evId, params, w)
                w.send_message(player.id, "ev:" .. evId .. ":" .. (params.k or ""))
            end)
            register.event_condition("is_five", function(player, evId, params, w)
                return player.level == 5
            end)
            register.requirement(function(subj, player, w)
                if player.level < subj.level_req then return "Too low" end
                return nil
            end)
            register.may_fight(function(a, b, w) return a.id ~= b.id end)
            register.tick{ stage = "after_npcs", every = 10, run = function(w) w.set_flag("f", true) end }
            register.item_use{ items = {9}, use = function(item, player, slot, w)
                w.heal_player(player.id, slot * 5)
                return true
            end }
            register.action_gate{ activities = {"move"}, blocks = function(p, act, w) return p.level < 2 end }
            register.on_interrupt(function(p, w) w.send_message(p.id, "int") end)
            register.combat{
                on_attack = function(cid, w) w.send_message(cid, "atk") end,
                on_cast = function(cid, sid, tid, tx, ty, w) w.send_message(cid, "cast:" .. sid) end,
                on_tick_projectiles = function(w) w.set_flag("tp", true) end,
                on_tick_players = function(w) w.set_flag("pl", true) end,
                handle_action = function(cid, aid, params, w) w.send_message(cid, aid) end
            }
            register.combat_observer{
                after_attack = function(p, w) w.send_message(p.id, "aa") end,
                after_struck = function(p, w) w.send_message(p.id, "as") end,
                after_skill_hit = function(p, h, w) w.send_message(p.id, "sh:" .. h.skill_id) end
            }
            register.warp(function(p, req, w)
                if req.map_id == 99 then return false, "Closed" end
                if req.map_id == 50 then return 2 end
            end)
            register.on_enter_tile{ maps = {1}, tags = {"trap"}, run = function(p, tile, w) w.damage_player(p.id, 3) end }
            register.boss{
                npcs = {20},
                on_phase = function(b, phase, w) w.broadcast("p" .. phase) end,
                on_enrage = function(b, w) w.broadcast("enrage") end
            }
            register.on_kill(function(k, xp, w) w.award_xp(k.id, xp) end)
            register.schedule{ id = "daily", on_warning = function(s, w) w.broadcast(s.phase) end, on_fire = function(s, w) w.broadcast("go") end }
            register.object_gate{ kinds = {"wall"}, check = function(info, w) return false, "Blocked" end }
            register.object_use{ kinds = {"chest"}, gate = function(p, o, w) return false, "Locked" end, use = function(p, o, w) w.give_item(p.id, 1, 1) end }
            register.object_tick{ kinds = {"turret"}, interval = 5, on_tick = function(o, w) w.broadcast(o.id) end }
            register.npc_talk{ npcs = {7}, talk = function(p, n, w) w.npc_say(n.map_id, n.instance_id, "Hi") end }
            register.monster{
                npcs = {7},
                holds_still = function(n, w) return true end,
                variant = function(n, w) return { attack_percent = 150, move_speed_percent = 80 } end,
                retarget = function(n, w) return "p1" end,
                step = function(n, w) w.broadcast("step") end,
                may_be_elite = function(id, w) return false end,
                kill_lockout = function(id, w) return 120 end
            }
            register.unit_order(function(p, ids, act, tx, ty, tid, w) w.send_message(p.id, act .. ":" .. #ids) end)
            shared.count = 41
        )";

        MORGANA_CHECK(std::holds_alternative<ScriptCompileSuccess>(rt.loadModule("plug", pluginSrc, *view)));
        MORGANA_CHECK(rt.registry().hasReplacements());
        MORGANA_CHECK(rt.registry().pluginOf("plug") != nullptr);
        MORGANA_CHECK_EQ(rt.registry().pluginOf("plug")->id, std::string("demo_plugin"));

        const auto pSnap = *view->getPlayer("p1");
        MORGANA_CHECK_EQ(rt.registry().evaluateFormula("double_plus", {{"x", 10}}, *view).value_or(0), int64_t(20));
        MORGANA_CHECK(rt.registry().checkEventCondition("is_five", pSnap, 1, {}, *view).value_or(false));
        MORGANA_CHECK_EQ(rt.registry().executeEventCommand("ping_ev", pSnap, 4, {{"k", "v"}}, *view)->size(), static_cast<size_t>(1));
        MORGANA_CHECK_EQ(rt.registry().requirementHooks()[0].check({"item", 1, "Sword", 10}, pSnap, *view).value_or(""), std::string("Too low"));
        MORGANA_CHECK(!rt.registry().fightHooks()[0].check(pSnap, pSnap, *view).value_or(true));
        MORGANA_CHECK_EQ(rt.registry().tickHooks()[0].everyTicks, 10);
        MORGANA_CHECK(rt.registry().itemUseHooks()[0].use({9, "Herb", "CONSUMABLE", 1}, pSnap, 2, *view).handled);
        MORGANA_CHECK(!rt.registry().actionGateHooks()[0].blocks(pSnap, "move", *view));
        MORGANA_CHECK_EQ(rt.registry().interruptHooks()[0].run(pSnap, *view).size(), static_cast<size_t>(1));

        const auto* ch = rt.registry().getCombatHooks();
        MORGANA_CHECK(ch != nullptr);
        MORGANA_CHECK_EQ(ch->onPlayerAttack("p1", *view).size(), static_cast<size_t>(1));
        MORGANA_CHECK_EQ(ch->onPlayerCastSpell("p1", 3, std::nullopt, 1, 1, *view).size(), static_cast<size_t>(1));
        MORGANA_CHECK_EQ(ch->onTickProjectiles(*view).size(), static_cast<size_t>(1));
        MORGANA_CHECK_EQ(ch->onTickPlayers(*view).size(), static_cast<size_t>(1));
        MORGANA_CHECK_EQ(ch->handleAction("p1", "dash", {}, *view).size(), static_cast<size_t>(1));

        const auto refuse = rt.registry().warpHooks()[0].check(pSnap, {99, "Locked", 0, 0, false}, *view);
        MORGANA_CHECK(refuse.has_value() && std::holds_alternative<ScriptWarpRulingRefuse>(*refuse));
        MORGANA_CHECK_EQ(std::get<ScriptWarpRulingRefuse>(*refuse).message.value_or(""), std::string("Closed"));
        const auto redir = rt.registry().warpHooks()[0].check(pSnap, {50, "Alt", 0, 0, false}, *view);
        MORGANA_CHECK(redir.has_value() && std::get<ScriptWarpRulingRedirect>(*redir).mapId == 2);

        const auto& mh = rt.registry().monsterHooks()[0];
        ScriptNpcSnapshot npc;
        npc.npcId = 7;
        npc.instanceId = "n1";
        npc.mapId = 1;
        MORGANA_CHECK(mh.holdsStill(npc, *view));
        MORGANA_CHECK_EQ(mh.variant(npc, *view)->attackPercent, 150);
        MORGANA_CHECK_EQ(mh.retarget(npc, *view).value_or(""), std::string("p1"));
        MORGANA_CHECK_EQ(mh.step(npc, *view).size(), static_cast<size_t>(1));
        MORGANA_CHECK(!mh.mayBeElite(7, *view));
        MORGANA_CHECK_EQ(mh.killLockoutTicks(7, *view).value_or(0), int64_t(120));

        MORGANA_CHECK_EQ(rt.registry().objectGateHooks()[0].check({"wall", 1, 0, 0, "p1"}, *view).value_or(""), std::string("Blocked"));
        ScriptObjectSnapshot chest;
        chest.id = "o1";
        chest.kind = "chest";
        chest.mapId = 1;
        MORGANA_CHECK_EQ(rt.registry().objectUseHooks()[0].gate(pSnap, chest, *view).value_or(""), std::string("Locked"));
        MORGANA_CHECK_EQ(rt.registry().unitOrderHooks()[0].onOrder(pSnap, {"u1", "u2"}, "move", 3, 4, "", *view).size(), static_cast<size_t>(1));

        // Second module sees shared.count from first module while keeping locals isolated.
        const std::string mod2 = R"(
            local secret = 9
            register.formula("shared_plus", function(p, w) return shared.count + 1 end)
        )";
        MORGANA_CHECK(std::holds_alternative<ScriptCompileSuccess>(rt.loadModule("m2", mod2, *view)));
        MORGANA_CHECK_EQ(rt.registry().evaluateFormula("shared_plus", {}, *view).value_or(0), int64_t(42));
        MORGANA_CHECK(std::holds_alternative<ScriptCompileError>(
            rt.loadModule("bad_plugin", "register.plugin{ id = 'BAD' }", *view)
        ));
    });
}

void testEvalCircuitBreakerAndHealth(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "LuaScriptRuntime evalSnippet, circuit breaker, probeHealth, and reset", [] {
        LuaScriptRuntime rt;
        WorldSimulation sim(std::make_unique<SeededRandomSource>(123), game::CompiledGame::compile(game::BlankGame::definition()));
        auto view = buildScriptWorldView(sim);

        const auto okRes = rt.evalSnippet("world.set_flag('test_flag', true); return 2 + 3", *view);
        MORGANA_CHECK(okRes.ok);
        MORGANA_CHECK_EQ(okRes.returnValue, std::string("5"));
        MORGANA_CHECK(okRes.instructionsUsed > 0);
        MORGANA_CHECK(!okRes.effects.empty() && okRes.effects[0].find("test_flag") != std::string::npos);
        MORGANA_CHECK(!sim.worldSwitches.contains("test_flag"));

        const auto loopRes = rt.evalSnippet("while true do end", *view, 500);
        MORGANA_CHECK(!loopRes.ok);
        MORGANA_CHECK(!loopRes.error.empty());

        const auto synRes = rt.evalSnippet("if then end", *view);
        MORGANA_CHECK(!synRes.ok);
        MORGANA_CHECK(!synRes.error.empty());

        MORGANA_CHECK(rt.probeHealth().healthy);

        // Trigger circuit breaker after 5 consecutive failures.
        const std::string crashSrc = "register.formula('boom', function(p, w) error('kaboom') end)";
        MORGANA_CHECK(std::holds_alternative<ScriptCompileSuccess>(rt.loadModule("crashy", crashSrc, *view)));
        for (int i = 0; i < LuaScriptRuntime::kMaxConsecutiveFailures; ++i) {
            MORGANA_CHECK(!rt.isModuleDisabled("crashy"));
            (void)rt.registry().evaluateFormula("boom", {}, *view);
        }
        MORGANA_CHECK(rt.isModuleDisabled("crashy"));
        const auto unhealthy = rt.probeHealth();
        MORGANA_CHECK(!unhealthy.healthy);
        MORGANA_CHECK_EQ(unhealthy.disabledModules.size(), static_cast<size_t>(1));
        MORGANA_CHECK_EQ(unhealthy.disabledModules[0], std::string("crashy"));

        rt.reset();
        MORGANA_CHECK(!rt.isModuleDisabled("crashy"));
        MORGANA_CHECK(!rt.hasModule("crashy"));
        MORGANA_CHECK(rt.probeHealth().healthy);
    });
}

} // namespace

void runScriptRuntimeTests(morgana::test::TestContext& ctx) {
    testValidator(ctx);
    testBlankGameScriptEndToEnd(ctx);
    testAllHooksAndValidation(ctx);
    testEvalCircuitBreakerAndHealth(ctx);
}
