#include "morgana/domain/chat/RolePlayChat.hpp"
#include "morgana/domain/explore/Exploration.hpp"
#include "morgana/domain/sim/RandomSource.hpp"
#include "morgana/domain/spatial/GridPathfinder.hpp"
#include "morgana/domain/spatial/GridProjection.hpp"
#include "morgana/domain/spatial/GridVisibility.hpp"

#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <string>
#include <vector>

using nlohmann::json;
namespace schema = morgana::domain::schema;
using namespace morgana::domain::chat;
using namespace morgana::domain::explore;
using namespace morgana::domain::sim;
using namespace morgana::domain::spatial;

namespace {

MapProjection parseProjection(const std::string& s) {
    if (s == "isometric") return MapProjection::ISOMETRIC;
    if (s == "hex") return MapProjection::HEX;
    return MapProjection::ORTHOGONAL;
}

Direction parseDirection(const std::string& s) {
    for (Direction d : kAllDirections) {
        if (s == directionName(d)) return d;
    }
    return Direction::DOWN;
}

ChatStyle parseChatStyle(const std::string& s) {
    if (s == "ACTION") return ChatStyle::ACTION;
    if (s == "OOC") return ChatStyle::OOC;
    if (s == "SHOUT") return ChatStyle::SHOUT;
    if (s == "QUIET") return ChatStyle::QUIET;
    if (s == "NARRATION") return ChatStyle::NARRATION;
    return ChatStyle::NORMAL;
}

std::set<TileCoord> readCoords(const json& arr) {
    std::set<TileCoord> s;
    for (const auto& item : arr) {
        s.insert({item.at(0).get<int>(), item.at(1).get<int>()});
    }
    return s;
}

} // namespace

json runRngOracle(const json& req) {
    SeededRandomSource rng(req.at("seed").get<int64_t>());
    json values = json::array();
    for (const auto& step : req.at("steps")) {
        const std::string op = step.at("op").get<std::string>();
        if (op == "nextInt") {
            values.push_back(rng.nextInt(step.at("bound").get<int>()));
        } else if (op == "nextIntInclusive") {
            values.push_back(rng.nextIntInclusive(step.at("min").get<int>(), step.at("max").get<int>()));
        } else if (op == "rollBp") {
            values.push_back(rng.rollBasisPoints(step.at("bp").get<int>()));
        } else if (op == "rollPpm") {
            values.push_back(rng.rollPerMillion(step.at("ppm").get<int64_t>()));
        }
    }
    return json{{"values", std::move(values)}, {"fingerprint", std::to_string(rng.stateFingerprint())}};
}

json runPathfindOracle(const json& req) {
    const int w = req.at("width").get<int>();
    const int h = req.at("height").get<int>();
    const auto blocked = readCoords(req.at("blocked"));
    std::map<TileCoord, int> weights;
    if (req.contains("weights")) {
        for (const auto& item : req["weights"]) {
            weights[{item.at(0).get<int>(), item.at(1).get<int>()}] = item.at(2).get<int>();
        }
    }
    const TileCoord start{req.at("start").at(0).get<int>(), req.at("start").at(1).get<int>()};
    const TileCoord goal{req.at("goal").at(0).get<int>(), req.at("goal").at(1).get<int>()};
    const auto res = GridPathfinder::findPath(
        w, h, start, goal,
        req.value("maxNodes", 256),
        req.value("allowDiagonal", false),
        req.value("stopDistance", 0),
        [&](TileCoord, TileCoord to, Direction) { return !blocked.contains(to); },
        [&](TileCoord t) {
            auto it = weights.find(t);
            return it == weights.end() ? 1 : it->second;
        },
        parseProjection(req.value("projection", std::string("orthogonal")))
    );
    json pathJson = json::array();
    for (const auto& c : res.path) pathJson.push_back(json::array({c.x, c.y}));
    return json{{"reachedGoal", res.reachedGoal}, {"expandedNodes", res.expandedNodes}, {"path", std::move(pathJson)}};
}

json runReachableOracle(const json& req) {
    const int w = req.at("width").get<int>();
    const int h = req.at("height").get<int>();
    const auto blocked = readCoords(req.at("blocked"));
    std::map<TileCoord, int> weights;
    if (req.contains("weights")) {
        for (const auto& item : req["weights"]) {
            weights[{item.at(0).get<int>(), item.at(1).get<int>()}] = item.at(2).get<int>();
        }
    }
    const TileCoord start{req.at("start").at(0).get<int>(), req.at("start").at(1).get<int>()};
    const auto list = GridPathfinder::reachableTiles(
        w, h, start, req.at("maxSteps").get<int>(),
        parseProjection(req.value("projection", std::string("orthogonal"))),
        req.value("allowDiagonal", false),
        [&](TileCoord, TileCoord to, Direction) { return !blocked.contains(to); },
        [&](TileCoord t) {
            auto it = weights.find(t);
            return it == weights.end() ? 1 : it->second;
        }
    );
    json out = json::array();
    for (const auto& [c, cost] : list) out.push_back(json::array({c.x, c.y, cost}));
    return out;
}

json runFlowFieldOracle(const json& req) {
    const int w = req.at("width").get<int>();
    const int h = req.at("height").get<int>();
    const auto blocked = readCoords(req.at("blocked"));
    std::vector<TileCoord> goals;
    for (const auto& g : req.at("goals")) goals.push_back({g.at(0).get<int>(), g.at(1).get<int>()});
    const auto ff = GridPathfinder::buildFlowField(
        1, w, h, goals, req.value("maxRange", 64),
        [&](TileCoord, TileCoord to, Direction) { return !blocked.contains(to); }
    );
    json dists = json::array();
    json dirs = json::array();
    for (int d : ff.distance) dists.push_back(d);
    for (const auto& dir : ff.nextDir) dirs.push_back(dir ? json(directionName(*dir)) : json(nullptr));
    return json{{"distance", std::move(dists)}, {"nextDir", std::move(dirs)}};
}

json runVisibilityOracle(const json& req) {
    const int w = req.at("width").get<int>();
    const int h = req.at("height").get<int>();
    const auto opaque = readCoords(req.at("opaque"));
    auto isOpaque = [&](int x, int y) { return opaque.contains({x, y}); };

    const auto hit = GridVisibility::raycast(
        w, h, req.at("x0").get<int>(), req.at("y0").get<int>(),
        req.at("x1").get<int>(), req.at("y1").get<int>(), req.value("maxSteps", 128), isOpaque);
    const bool los = GridVisibility::hasLineOfSight(
        w, h, req.at("x0").get<int>(), req.at("y0").get<int>(),
        req.at("x1").get<int>(), req.at("y1").get<int>(), isOpaque);
    std::optional<Direction> facing;
    if (req.contains("facing") && !req["facing"].is_null()) {
        facing = parseDirection(req["facing"].get<std::string>());
    }
    const auto vis = GridVisibility::visibleTiles(
        w, h, req.at("x0").get<int>(), req.at("y0").get<int>(),
        req.at("radius").get<int>(), isOpaque, facing, req.value("coneHalfAngleDeg", 180));
    json visJson = json::array();
    for (const auto& c : vis) visJson.push_back(json::array({c.x, c.y}));
    return json{
        {"raycast", {{"hit", hit.hit}, {"tileX", hit.tileX}, {"tileY", hit.tileY},
                     {"lastOpenX", hit.lastOpenX}, {"lastOpenY", hit.lastOpenY}, {"steps", hit.steps}}},
        {"los", los},
        {"visible", std::move(visJson)},
    };
}

json runExploreOracle(const json& req) {
    const int w = req.at("width").get<int>();
    const int h = req.at("height").get<int>();
    std::optional<ExploredMap> current;
    for (const auto& op : req.at("ops")) {
        const std::string kind = op.at("kind").get<std::string>();
        const ExploredMap* ptr = current ? &(*current) : nullptr;
        std::optional<ExploredMap> next;
        if (kind == "reveal") {
            next = Exploration::reveal(ptr, w, h, op.at("x").get<int>(), op.at("y").get<int>(), op.value("radius", 7));
        } else if (kind == "revealRect") {
            next = Exploration::revealRect(ptr, w, h, op.at("x").get<int>(), op.at("y").get<int>(),
                                           op.at("w").get<int>(), op.at("h").get<int>());
        }
        if (next) current = std::move(next);
    }
    json bits = json::array();
    if (current) {
        for (int64_t word : current->chunkBits) bits.push_back(std::to_string(word));
    }
    const ExploredMap* ptr = current ? &(*current) : nullptr;
    return json{{"chunkBits", std::move(bits)}, {"explored", Exploration::exploredChunks(ptr)},
                {"percent", Exploration::percent(ptr, w, h)}};
}

json runRpChatOracle(const json& req) {
    const auto& s = req.at("settings");
    const RolePlayChatSettings cfg(s.at("sayRadius").get<int>(), s.at("quietRadius").get<int>(),
                                   s.at("shoutReachesNeighbors").get<bool>());
    std::vector<Listener> everyone;
    for (const auto& l : req.at("listeners")) {
        everyone.push_back({l.at("id").get<std::string>(), l.at("mapId").get<int>(),
                            l.at("x").get<int>(), l.at("y").get<int>()});
    }
    json parsed = json::array();
    for (const auto& cmd : req.at("commands")) {
        auto r = RolePlayChat::parseCommand(cmd.get<std::string>());
        if (!r) parsed.push_back(nullptr);
        else parsed.push_back(json{{"style", schema::toJson(r->style)}, {"text", r->text}, {"command", r->command}});
    }
    json recips = json::array();
    const auto speaker = everyone.at(0);
    for (const auto& st : req.at("recipientStyles")) {
        const auto style = parseChatStyle(st.get<std::string>());
        const auto ids = RolePlayChat::recipients(speaker, everyone, style, cfg, [](int mapId) {
            return mapId == 1 ? std::set<int>{2} : std::set<int>{};
        });
        recips.push_back(ids);
    }
    return json{{"parsed", std::move(parsed)}, {"recipients", std::move(recips)}};
}
