#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/sim/ScriptOps.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"
#include "morgana/script/LuaScriptRuntime.hpp"
#include "morgana/script/LuaScriptValidator.hpp"

#include <nlohmann/json.hpp>
#include <string>
#include <variant>
#include <vector>

using nlohmann::json;
using namespace morgana::domain;
using namespace morgana::domain::sim;
using namespace morgana::domain::script;
using morgana::script::LuaScriptRuntime;
using morgana::script::LuaScriptValidator;
using morgana::script::ScriptValidationInvalid;
using morgana::script::ScriptValidationValid;

json runPhase2Slice2Oracle(const json& req) {
    json out = json::object();

    if (req.contains("validator")) {
        json arr = json::array();
        for (const auto& item : req["validator"]) {
            const auto res = LuaScriptValidator::validate(
                item.at("id").get<std::string>(),
                item.at("source").get<std::string>()
            );
            if (const auto* ok = std::get_if<ScriptValidationValid>(&res)) {
                arr.push_back(json{{"valid", true}, {"id", ok->moduleId}});
            } else {
                const auto& err = std::get<ScriptValidationInvalid>(res);
                arr.push_back(json{
                    {"valid", false},
                    {"id", err.moduleId},
                    {"hasLine", err.line.has_value()},
                    {"line", err.line.value_or(-1)},
                    {"hasForbidden", err.message.find("Forbidden sandbox symbol") != std::string::npos}
                });
            }
        }
        out["validator"] = std::move(arr);
    }

    if (req.contains("runtime")) {
        const auto& r = req["runtime"];
        auto rtPtr = std::make_unique<LuaScriptRuntime>();
        auto* rt = rtPtr.get();
        WorldSimulation sim(
            std::make_unique<SeededRandomSource>(r.value("seed", int64_t(42))),
            game::CompiledGame::compile(game::BlankGame::definition()),
            std::move(rtPtr)
        );
        map::MapDefinition m;
        m.id = 1;
        m.name = "Stage1";
        m.width = 10;
        m.height = 10;
        m.cells.resize(100);
        sim.registerMap(m);

        entity::CharacterState hero;
        hero.id = "p1";
        hero.accountId = "acc1";
        hero.name = "Aria";
        hero.classId = 1;
        hero.level = 5;
        hero.position = spatial::WorldPosition::fromTile(1, 2, 2, spatial::Direction::DOWN, 32);
        hero.vitals["hp"] = stats::VitalState{100, 100};
        sim.spawnOrUpdatePlayer(hero);

        auto view = buildScriptWorldView(sim);
        const auto loadRes = rt->loadModule("mod", r.at("source").get<std::string>(), *view);
        const bool loadedOk = std::holds_alternative<ScriptCompileSuccess>(loadRes);

        const auto pSnap = *view->getPlayer("p1");
        const int64_t formulaVal = rt->registry().evaluateFormula("score", {{"base", 10}}, *view).value_or(0);
        const bool condVal = rt->registry().checkEventCondition("lvl_ok", pSnap, 1, {}, *view).value_or(false);
        const auto cmd = rt->registry().getCommand("greet");
        std::string cmdFeedback;
        int cmdEffects = 0;
        if (cmd) {
            const auto cres = cmd->handler(pSnap, {"world"}, *view);
            cmdFeedback = cres.feedbackMessage.value_or("");
            cmdEffects = static_cast<int>(cres.effects.size());
        }
        const auto evalRes = rt->evalSnippet("world.set_flag('f', true); return 2 + 3", *view);

        for (int i = 0; i < LuaScriptRuntime::kMaxConsecutiveFailures; ++i) {
            (void)rt->registry().evaluateFormula("boom", {}, *view);
        }
        const auto healthBad = rt->probeHealth();
        rt->reset();
        const auto healthGood = rt->probeHealth();

        out["runtime"] = json{
            {"cmdEffects", cmdEffects},
            {"cmdFeedback", cmdFeedback},
            {"condVal", condVal},
            {"evalOk", evalRes.ok},
            {"evalRet", evalRes.returnValue},
            {"formulaVal", formulaVal},
            {"healthAfterReset", healthGood.healthy},
            {"healthWhenTripped", healthBad.healthy},
            {"loadedOk", loadedOk},
            {"trippedDisabled", healthBad.disabledModules}
        };
    }

    return out;
}
