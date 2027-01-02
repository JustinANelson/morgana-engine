#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/replay/ReplayEngine.hpp"
#include "morgana/domain/sim/MasteryPhysicsSwarmOps.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"

#include <cmath>
#include <nlohmann/json.hpp>
#include <string>

using nlohmann::json;
using namespace morgana::domain;
using namespace morgana::domain::sim;
using namespace morgana::domain::replay;

json runSlice8c3Oracle(const json& req) {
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

    game::TrainingConfig tr;
    tr.enabled = true;
    tr.offlineHitsPerMinute = 10;
    tr.onlineAfkDailyLimitMinutes = 30;
    tr.onlineAfkHitsPerMinute = 60;
    tr.onlineAfkIntervalTicks = 20;
    def.training = tr;

    game::WeaponProficiencyConfig wp;
    wp.enabled = true;
    wp.maxLevel = 20;
    wp.hitsPerLevel = 5;
    wp.levelCurveExponent = 1.0;
    def.weaponProficiency = wp;

    const int64_t seed = req.value("seed", int64_t(42));
    WorldSimulation sim(std::make_unique<SeededRandomSource>(seed), game::CompiledGame::compile(def));
    for (const auto& mj : req.at("maps")) {
        sim.registerMap(schema::fromJson<map::MapDefinition>(mj));
    }

    entity::CharacterState hero;
    hero.id = "p1";
    hero.accountId = "acc1";
    hero.name = "Hero";
    hero.classId = 1;
    hero.level = 1;
    hero.position = spatial::WorldPosition::fromTile(1, 4, 9, spatial::Direction::RIGHT, 32);
    sim.spawnOrUpdatePlayer(hero);

    json trace = json::array();
    const auto& lifeId = sim.game.lifeVitalId();
    for (const auto& step : req.at("steps")) {
        const std::string kind = step.at("kind").get<std::string>();
        std::vector<WorldSimulationEvent> out;
        if (kind == "moveInput") {
            setKinematicInput(sim, "p1", step.at("ix").get<float>(), step.at("iy").get<float>());
        } else if (kind == "jump") {
            requestKinematicJump(sim, "p1", step.value("drop", false));
        } else if (kind == "physTick") {
            stepKinematicPhysics(sim, out);
        } else if (kind == "spawnSwarm") {
            (void)spawnSwarm(
                sim, step.at("mapId").get<int>(), step.at("swarmKind").get<std::string>(),
                1, step.at("x").get<float>(), step.at("y").get<float>(),
                step.at("count").get<int>(), 0.5f, 10, 4.0f, 2, 0.4f, &out
            );
        } else if (kind == "swarmTick") {
            tickSwarms(sim, out);
        } else if (kind == "weaponHits") {
            (void)awardWeaponMasteryHits(sim, "p1", "sword", step.at("hits").get<int>(), out, false);
        } else if (kind == "tick") {
            (void)sim.stepTick(step.value("deltaMs", 50));
        }

        const auto& p = sim.players.at("p1");
        json row = json::object();
        row["px"] = static_cast<int>(std::lround(p.position.pixelX));
        row["py"] = static_cast<int>(std::lround(p.position.pixelY));
        row["hp"] = p.vitals.at(lifeId).cur;
        row["swarms"] = swarmCount(sim, 1);
        row["wpLv"] = p.weaponProficiencyLevel("sword");
        row["wpHits"] = p.weaponProficiencyHitsFor("sword");
        row["tick"] = sim.currentTick;
        trace.push_back(row);
    }

    json out = json::object();
    out["trace"] = trace;
    out["fnvTest"] = StateHasher::fnv1a64("morgana-replay-test");
    return out;
}
