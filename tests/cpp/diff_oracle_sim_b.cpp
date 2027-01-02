#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"

#include <nlohmann/json.hpp>
#include <string>

using nlohmann::json;
using namespace morgana::domain;
using namespace morgana::domain::sim;

json runSlice8bOracle(const json& req) {
    auto compiled = game::CompiledGame::compile(game::BlankGame::definition());
    WorldSimulation sim(compiled);

    for (const auto& mj : req.at("maps")) {
        auto m = schema::fromJson<map::MapDefinition>(mj);
        sim.registerMap(m);
    }

    if (req.contains("hero")) {
        const auto& h = req["hero"];
        entity::CharacterState ch;
        ch.id = h.at("id").get<std::string>();
        ch.name = h.at("name").get<std::string>();
        ch.classId = 1;
        ch.level = 1;
        ch.position = spatial::WorldPosition::fromTile(
            h.at("mapId").get<int>(), h.at("x").get<int>(), h.at("y").get<int>(), spatial::Direction::DOWN, 32
        );
        sim.spawnOrUpdatePlayer(ch);
    }

    json trace = json::array();
    for (const auto& step : req.at("steps")) {
        const std::string kind = step.at("kind").get<std::string>();
        if (kind == "tick") {
            sim.stepTick(step.value("deltaMs", 50));
        } else if (kind == "move") {
            const auto dir = schema::fromJson<spatial::Direction>(step.at("dir"));
            sim.movePlayer(step.at("id").get<std::string>(), dir);
        } else if (kind == "block") {
            map::MapCell c;
            c.attribute = map::tile_attr::Blocked{};
            sim.setTileCell(step.at("mapId").get<int>(), step.at("x").get<int>(), step.at("y").get<int>(), c);
        } else if (kind == "restore") {
            sim.restoreTile(step.at("mapId").get<int>(), step.at("x").get<int>(), step.at("y").get<int>());
        }
        const auto& p = sim.players.at("p1");
        trace.push_back(json{
            {"tick", sim.currentTick},
            {"mapId", p.position.mapId},
            {"x", p.position.tileX},
            {"y", p.position.tileY},
            {"dir", std::string(spatial::directionName(p.position.direction))},
            {"edited", sim.isTileEdited(1, 2, 1)}
        });
    }

    return json{{"trace", trace}};
}
