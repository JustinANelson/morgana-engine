#include "morgana/domain/Fnv1a.hpp"
#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/game/Formula.hpp"
#include "morgana/domain/game/GameDefinitionCore.hpp"

#include <cstdint>
#include <fstream>
#include <iostream>
#include <map>
#include <nlohmann/json.hpp>
#include <string>

using nlohmann::json;

json runRngOracle(const json& req);
json runPathfindOracle(const json& req);
json runReachableOracle(const json& req);
json runFlowFieldOracle(const json& req);
json runVisibilityOracle(const json& req);
json runExploreOracle(const json& req);
json runRpChatOracle(const json& req);
json runItemRollOracle(const json& req);
json runInventoryOracle(const json& req);
json runEquipmentOracle(const json& req);
json runGuildMailMarketOracle(const json& req);
json runContentSlice3Oracle(const json& req);
json runMapSlice4Oracle(const json& req);
json runGameSlice5aOracle(const json& req);
json runGameSlice5bOracle(const json& req);
json runSlice6Oracle(const json& req);
json runSlice7Oracle(const json& req);
json runSlice8aOracle(const json& req);
json runSlice8bOracle(const json& req);
json runSlice8c1Oracle(const json& req);
json runSlice8c2Oracle(const json& req);
json runSlice8c3Oracle(const json& req);
json runSlice9aOracle(const json& req);
json runSlice9bOracle(const json& req);
json runSlice9cOracle(const json& req);
json runPhase2Slice1Oracle(const json& req);
json runPhase2Slice2Oracle(const json& req);
json runPhase3a1Oracle(const json& req);
json runPhase3a2Oracle(const json& req);
json runPhase3bOracle(const json& req);
json runPhase4a1Oracle(const json& req);
json runPhase4a2Oracle(const json& req);
json runPhase4a3Oracle(const json& req);
json runPhase4bOracle(const json& req);
using morgana::domain::fnv1a64Hex;
using morgana::domain::game::CompiledGameCore;
using morgana::domain::game::Formula;
using morgana::domain::game::GameDefinitionCore;

namespace {

json runFormulaCase(const json& c) {
    const std::string expr = c.at("expr").get<std::string>();
    std::map<std::string, int64_t> env;
    if (c.contains("env")) {
        for (auto it = c["env"].begin(); it != c["env"].end(); ++it) {
            env[it.key()] = it.value().get<int64_t>();
        }
    }
    try {
        auto f = Formula::parse(expr);
        const int64_t val = f.evaluate([&](std::string_view k) -> std::optional<int64_t> {
            auto it = env.find(std::string(k));
            return it == env.end() ? std::nullopt : std::optional<int64_t>(it->second);
        });
        return json{{"ok", true}, {"value", std::to_string(val)}};
    } catch (const std::exception& e) {
        return json{{"ok", false}, {"error", e.what()}};
    }
}

json runGameCase(const json& c) {
    auto def = morgana::domain::schema::fromJson<GameDefinitionCore>(c.at("game"));
    auto compiled = CompiledGameCore::compile(def);
    json out = json::array();
    for (const auto& call : c.at("calls")) {
        const std::string kind = call.at("kind").get<std::string>();
        auto readAttrs = [](const json& obj) {
            std::map<std::string, int> m;
            for (auto it = obj.begin(); it != obj.end(); ++it) {
                m[it.key()] = it.value().get<int>();
            }
            return m;
        };
        if (kind == "vitalMax") {
            const auto v = compiled.vitalMax(
                call.at("vitalId").get<std::string>(),
                call.at("level").get<int>(),
                readAttrs(call.at("attrs")),
                call.value("bonus", int64_t(0))
            );
            out.push_back(std::to_string(v));
        } else if (kind == "regenAmount") {
            const auto v = compiled.regenAmount(
                call.at("vitalId").get<std::string>(),
                call.at("level").get<int>(),
                readAttrs(call.at("attrs"))
            );
            out.push_back(v.has_value() ? json(std::to_string(*v)) : json(nullptr));
        } else if (kind == "xpToNext") {
            const auto v = compiled.xpToNext(call.at("level").get<int>());
            out.push_back(v.has_value() ? json(std::to_string(*v)) : json(nullptr));
        } else if (kind == "melee") {
            const auto v = compiled.meleeDamage(
                readAttrs(call.at("attacker")),
                readAttrs(call.at("defender")),
                call.at("weapon").get<int64_t>(),
                call.at("armor").get<int64_t>(),
                call.at("crit").get<bool>()
            );
            out.push_back(std::to_string(v));
        } else if (kind == "ranged") {
            const auto v = compiled.rangedDamage(
                readAttrs(call.at("attacker")),
                readAttrs(call.at("defender")),
                call.at("weapon").get<int64_t>(),
                call.at("ammo").get<int64_t>(),
                call.at("armor").get<int64_t>(),
                call.at("crit").get<bool>()
            );
            out.push_back(std::to_string(v));
        } else if (kind == "spell") {
            const auto v = compiled.spellOutput(
                readAttrs(call.at("attacker")),
                readAttrs(call.at("defender")),
                call.at("basePower").get<int64_t>(),
                call.at("scales").get<bool>(),
                call.at("heals").get<bool>()
            );
            out.push_back(std::to_string(v));
        } else if (kind == "critBp") {
            out.push_back(std::to_string(compiled.critChanceBp(readAttrs(call.at("attacker")))));
        } else if (kind == "dodgeBp") {
            out.push_back(std::to_string(compiled.dodgeChanceBp(readAttrs(call.at("attacker")), readAttrs(call.at("defender")))));
        }
    }
    return out;
}

} // namespace

int main(int argc, char** argv) {
    json req;
    if (argc >= 2) {
        std::ifstream ifs(argv[1]);
        if (!ifs) {
            std::cerr << "Cannot open input file: " << argv[1] << "\n";
            return 2;
        }
        ifs >> req;
    } else {
        std::cin >> req;
    }

    json res = json::object();
    if (req.contains("formulas")) {
        json formulas = json::array();
        for (const auto& c : req["formulas"]) {
            formulas.push_back(runFormulaCase(c));
        }
        res["formulas"] = std::move(formulas);
    }
    if (req.contains("hashes")) {
        json hashes = json::array();
        for (const auto& s : req["hashes"]) {
            hashes.push_back(fnv1a64Hex(s.get<std::string>()));
        }
        res["hashes"] = std::move(hashes);
    }
    if (req.contains("gameTest")) {
        res["gameTest"] = runGameCase(req["gameTest"]);
    }
    if (req.contains("rng")) res["rng"] = runRngOracle(req["rng"]);
    if (req.contains("pathfind")) res["pathfind"] = runPathfindOracle(req["pathfind"]);
    if (req.contains("reachable")) res["reachable"] = runReachableOracle(req["reachable"]);
    if (req.contains("flowField")) res["flowField"] = runFlowFieldOracle(req["flowField"]);
    if (req.contains("visibility")) res["visibility"] = runVisibilityOracle(req["visibility"]);
    if (req.contains("explore")) res["explore"] = runExploreOracle(req["explore"]);
    if (req.contains("rpChat")) res["rpChat"] = runRpChatOracle(req["rpChat"]);
    if (req.contains("itemRoll")) res["itemRoll"] = runItemRollOracle(req["itemRoll"]);
    if (req.contains("inventory")) res["inventory"] = runInventoryOracle(req["inventory"]);
    if (req.contains("equipment")) res["equipment"] = runEquipmentOracle(req["equipment"]);
    if (req.contains("guildMailMarket")) res["guildMailMarket"] = runGuildMailMarketOracle(req["guildMailMarket"]);
    if (req.contains("contentSlice3")) res["contentSlice3"] = runContentSlice3Oracle(req["contentSlice3"]);
    if (req.contains("mapSlice4")) res["mapSlice4"] = runMapSlice4Oracle(req["mapSlice4"]);
    if (req.contains("gameSlice5a")) res["gameSlice5a"] = runGameSlice5aOracle(req["gameSlice5a"]);
    if (req.contains("gameSlice5b")) res["gameSlice5b"] = runGameSlice5bOracle(req["gameSlice5b"]);
    if (req.contains("slice6")) res["slice6"] = runSlice6Oracle(req["slice6"]);
    if (req.contains("slice7")) res["slice7"] = runSlice7Oracle(req["slice7"]);
    if (req.contains("slice8a")) res["slice8a"] = runSlice8aOracle(req["slice8a"]);
    if (req.contains("slice8b")) res["slice8b"] = runSlice8bOracle(req["slice8b"]);
    if (req.contains("slice8c1")) res["slice8c1"] = runSlice8c1Oracle(req["slice8c1"]);
    if (req.contains("slice8c2")) res["slice8c2"] = runSlice8c2Oracle(req["slice8c2"]);
    if (req.contains("slice8c3")) res["slice8c3"] = runSlice8c3Oracle(req["slice8c3"]);
    if (req.contains("slice9a")) res["slice9a"] = runSlice9aOracle(req["slice9a"]);
    if (req.contains("slice9b")) res["slice9b"] = runSlice9bOracle(req["slice9b"]);
    if (req.contains("slice9c")) res["slice9c"] = runSlice9cOracle(req["slice9c"]);
    if (req.contains("phase2a")) res["phase2a"] = runPhase2Slice1Oracle(req["phase2a"]);
    if (req.contains("phase2b")) res["phase2b"] = runPhase2Slice2Oracle(req["phase2b"]);
    if (req.contains("phase3a1")) res["phase3a1"] = runPhase3a1Oracle(req["phase3a1"]);
    if (req.contains("phase3a2")) res["phase3a2"] = runPhase3a2Oracle(req["phase3a2"]);
    if (req.contains("phase3b")) res["phase3b"] = runPhase3bOracle(req["phase3b"]);
    if (req.contains("phase4a1")) res["phase4a1"] = runPhase4a1Oracle(req["phase4a1"]);
    if (req.contains("phase4a2")) res["phase4a2"] = runPhase4a2Oracle(req["phase4a2"]);
    if (req.contains("phase4a3")) res["phase4a3"] = runPhase4a3Oracle(req["phase4a3"]);
    if (req.contains("phase4b")) res["phase4b"] = runPhase4bOracle(req["phase4b"]);
    std::cout << res.dump() << "\n";
    return 0;
}
