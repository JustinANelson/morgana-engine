#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/script/ScriptEffect.hpp"
#include "morgana/domain/sim/MasteryPhysicsSwarmOps.hpp"
#include "morgana/domain/sim/ScriptOps.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"
#include "morgana/domain/systems/BuiltInSystems.hpp"
#include "morgana/script/LuaPatternLiteralCheck.hpp"
#include "morgana/script/LuaSandbox.hpp"

#include <nlohmann/json.hpp>
#include <string>
#include <variant>
#include <vector>

using nlohmann::json;
using namespace morgana::domain;
using namespace morgana::domain::sim;
using namespace morgana::domain::script;
namespace se = morgana::domain::script::effect;
using morgana::script::LuaPatternLiteralCheck;
using morgana::script::LuaSandbox;

namespace {

std::string summarizeEffect(const ScriptEffect& eff) {
    return std::visit([](const auto& e) -> std::string {
        using T = std::decay_t<decltype(e)>;
        if constexpr (std::is_same_v<T, se::DamagePlayer>) {
            return "DamagePlayer:" + e.targetId + ":" + std::to_string(e.amount) + ":" + e.vitalId;
        } else if constexpr (std::is_same_v<T, se::RemoveItem>) {
            return "RemoveItem:" + e.playerId + ":" + std::to_string(e.itemId) + ":" +
                   std::to_string(e.amount) + ":" + (e.slot.has_value() ? std::to_string(*e.slot) : "null");
        } else if constexpr (std::is_same_v<T, se::OpenWindow>) {
            return "OpenWindow:" + e.playerId + ":" + e.window.name + ":" +
                   std::to_string(e.window.tabs.size()) + ":" +
                   std::to_string(e.window.cards.size()) + ":" +
                   std::to_string(e.window.canvasNodes.size()) + ":" +
                   std::to_string(e.window.canvasWidth);
        } else if constexpr (std::is_same_v<T, se::RunEventCommands>) {
            return "RunEventCommands:" + e.playerId + ":" + std::to_string(e.commands.size());
        } else if constexpr (std::is_same_v<T, se::SetTileLayer>) {
            return "SetTileLayer:" + std::to_string(e.mapId) + ":" + std::to_string(e.x) + ":" + std::to_string(e.y);
        } else if constexpr (std::is_same_v<T, se::SetTileAttribute>) {
            return "SetTileAttribute:" + std::to_string(e.mapId) + ":" +
                   std::string(ScriptTileAttributes::typeOf(e.attribute));
        } else if constexpr (std::is_same_v<T, se::PlaceObject>) {
            return "PlaceObject:" + e.kind + ":" + std::to_string(e.x) + ":" + std::to_string(e.y);
        } else if constexpr (std::is_same_v<T, se::SpawnSwarm>) {
            return "SpawnSwarm:" + e.kind + ":" + std::to_string(e.count);
        } else if constexpr (std::is_same_v<T, se::PhysicsImpulse>) {
            return "PhysicsImpulse:" + e.entityId + ":" + std::to_string(static_cast<int>(e.vx)) + ":" +
                   std::to_string(static_cast<int>(e.vy));
        } else if constexpr (std::is_same_v<T, se::SpawnNpc>) {
            return "SpawnNpc:" + e.instanceId + ":" + e.variant.value_or("");
        } else if constexpr (std::is_same_v<T, se::SetState>) {
            std::string parts;
            for (const auto& [k, v] : e.values) {
                if (!parts.empty()) parts += ",";
                parts += k + "=" + v;
            }
            return "SetState:" + e.key + ":" + parts;
        } else if constexpr (std::is_same_v<T, se::EmitSkillEffect>) {
            return "EmitSkillEffect:" + e.effect + ":" + std::to_string(static_cast<int>(e.fromX)) + ":" +
                   std::to_string(static_cast<int>(e.fromY)) + ":" + std::to_string(static_cast<int>(e.toX)) + ":" +
                   std::to_string(static_cast<int>(e.toY));
        } else {
            return std::string(T::kType);
        }
    }, eff.data);
}

} // namespace

json runPhase2Slice1Oracle(const json& req) {
    json out = json::object();

    if (req.contains("patternChecks")) {
        json checks = json::array();
        for (const auto& src : req["patternChecks"]) {
            const auto violations = LuaPatternLiteralCheck::check(src.get<std::string>());
            json arr = json::array();
            for (const auto& v : violations) {
                arr.push_back(json{{"line", v.line}, {"message", v.message}});
            }
            checks.push_back(std::move(arr));
        }
        out["patternChecks"] = std::move(checks);
    }

    if (req.contains("worldScript")) {
        const auto& ws = req["worldScript"];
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

        WorldSimulation sim(std::make_unique<SeededRandomSource>(ws.value("seed", int64_t(77))), game::CompiledGame::compile(def));
        map::MapDefinition m;
        m.id = 1;
        m.name = "Meadow";
        m.width = 10;
        m.height = 10;
        m.cells.resize(100);
        m.cells[static_cast<size_t>(2 * 10 + 5)].attribute = map::tile_attr::Blocked{};
        sim.registerMap(m);

        item::ItemDefinition potion;
        potion.id = 10;
        potion.name = "Berry";
        potion.type = item::ItemType::CONSUMABLE;
        potion.price = 12;
        potion.stackable = true;
        potion.maxStack = 99;
        sim.items[10] = potion;

        entity::CharacterState hero;
        hero.id = "hero-1";
        hero.accountId = "acc-1";
        hero.name = "Aria";
        hero.classId = 1;
        hero.level = 5;
        hero.position = spatial::WorldPosition::fromTile(1, 2, 2, spatial::Direction::RIGHT, 32);
        item::ItemStack berry;
        berry.itemId = 10;
        berry.amount = 3;
        hero.inventory.slots[0] = berry;
        hero.vitals["hp"] = stats::VitalState{80, 100};
        sim.spawnOrUpdatePlayer(hero);

        std::vector<WorldSimulationEvent> simEvs;
        (void)spawnSwarm(sim, 1, "bat", 1, 4.0f, 4.0f, 3, 0.5f, 10, 2.0f, 2, 0.4f, &simEvs);
        (void)systems::turnStart(sim, 1, {"hero-1"}, "player", &simEvs);

        auto view = buildScriptWorldView(sim);
        std::vector<ScriptEffect> effects;
        LuaSandbox sandbox;
        sandbox.bindWorldView(*view, effects);

        const auto res = sandbox.execute(ws.at("source").get<std::string>(), "diff_p2a");
        json effArr = json::array();
        for (const auto& e : effects) {
            effArr.push_back(summarizeEffect(e));
        }
        out["worldScript"] = json{
            {"ok", res.ok()},
            {"value", res.value},
            {"effects", effArr}
        };
    }

    return out;
}
