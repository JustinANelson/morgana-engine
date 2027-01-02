#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/replay/ReplayEngine.hpp"
#include "morgana/domain/sim/MasteryPhysicsSwarmOps.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"
#include "morgana/domain/systems/BuiltInSystems.hpp"

#include <cmath>
#include <nlohmann/json.hpp>
#include <string>

using nlohmann::json;
using namespace morgana::domain;
using namespace morgana::domain::sim;
using namespace morgana::domain::replay;

json runSlice9cOracle(const json& req) {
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
    def.turns = tr;

    game::RunRulesDefinition rr;
    rr.enabled = true;
    rr.allowCustomSeed = true;
    def.runs = rr;

    const int64_t seed = req.value("seed", int64_t(42));
    WorldSimulation sim(std::make_unique<SeededRandomSource>(seed), game::CompiledGame::compile(def));

    map::MapDefinition m1;
    m1.id = 1;
    m1.name = "Stage1";
    m1.width = 12;
    m1.height = 12;
    m1.cells.resize(144);
    for (int x = 0; x < 12; ++x) m1.cells[static_cast<size_t>(10 * 12 + x)].attribute = map::tile_attr::Blocked{};
    sim.registerMap(m1);

    map::MapDefinition m2;
    m2.id = 2;
    m2.name = "Dungeon";
    m2.width = 12;
    m2.height = 12;
    m2.instanced = true;
    m2.cells.resize(144);
    sim.registerMap(m2);

    entity::CharacterState hero;
    hero.id = "p1";
    hero.accountId = "acc1";
    hero.name = "Hero";
    hero.classId = 1;
    hero.level = 1;
    hero.position = spatial::WorldPosition::fromTile(1, 4, 9, spatial::Direction::RIGHT, 32);
    sim.spawnOrUpdatePlayer(hero);

    std::vector<WorldSimulationEvent> out;
    setKinematicInput(sim, "p1", 1.0f, 0.0f);
    requestKinematicJump(sim, "p1", false);
    (void)spawnSwarm(sim, 1, "bat", 1, 5.0f, 9.0f, 4, 0.5f, 10, 4.0f, 2, 0.4f, &out);
    (void)sim.stepTick(50);

    const auto placed = systems::worldStatePlace(sim, "crate", 1, 6, 9, std::string_view("p1"), std::nullopt, {}, out);
    const auto oid = std::get<WorldObjectPlaced>(placed).obj.id;
    (void)systems::worldStateDamage(sim, oid, 15, out);

    (void)systems::turnStart(sim, 1, {"p1", "p2"}, "", &out);
    const auto adv = systems::turnAdvance(sim, 1, &out);
    const auto* routed = sim.routedMap(sim.players["p1"], sim.maps.at(2), 1, 1, out);
    const int instId = routed ? routed->id : 0;
    (void)sim.runChatCommand(sim.players["p1"], {"seed", "777"}, out);

    json keys = json::array();
    for (const auto& s : sim.systemStatus()) keys.push_back(s.key);

    const auto& p = sim.players.at("p1");
    json res = json::object();
    res["systemCount"] = static_cast<int>(keys.size());
    res["firstKey"] = keys.front();
    res["lastKey"] = keys.back();
    res["px"] = static_cast<int>(std::lround(p.position.pixelX));
    res["py"] = static_cast<int>(std::lround(p.position.pixelY));
    res["objHp"] = sim.worldObject(oid)->hp;
    res["turnPhase"] = adv.has_value() ? adv->phase : "";
    res["turnActive"] = adv.has_value() ? adv->activeParticipantId : "";
    res["turnRound"] = adv.has_value() ? adv->round : 0;
    res["isInstance"] = MapInstances::isInstanceId(instId);
    res["customSeed"] = sim.customRunSeeds["p1"];
    return res;
}
