#include "morgana/domain/sim/OptionalModules.hpp"
#include "morgana/domain/sim/SimRules.hpp"

#include <cmath>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

using nlohmann::json;
using namespace morgana::domain;
using namespace morgana::domain::sim;

json runSlice8aOracle(const json& req) {
    json out = json::object();

    if (req.contains("modules")) {
        const auto& m = req["modules"];
        json keys = json::array();
        for (const auto& info : allOptionalModules()) {
            keys.push_back(std::string(info.configKey));
        }
        std::vector<std::string> disabled;
        for (const auto& d : m.at("disabled")) disabled.push_back(d.get<std::string>());
        const auto flags = ModuleFlags::fromDisabledKeys(disabled);
        json unmet = json::array();
        for (const auto& [sys, dep] : optionalModuleUnmetRequirements(disabled)) {
            unmet.push_back(std::string(optionalModuleKey(sys)) + ":" + std::string(optionalModuleKey(dep)));
        }
        json customIds = json::array();
        for (const auto& cid : m.at("customIds")) {
            customIds.push_back(ModuleRegistry::isCustomId(cid.get<std::string>()));
        }
        const auto disabledForGenre = SystemGroups::disabledKeysFor(m.at("genre").get<std::string>());
        json genreOff = json::array();
        for (const auto& k : disabledForGenre) genreOff.push_back(k);

        out["modules"] = json{
            {"keys", keys},
            {"disabledKeys", flags.disabledKeys()},
            {"unmet", unmet},
            {"customIds", customIds},
            {"genreOff", genreOff}
        };
    }

    if (req.contains("levelOffset")) {
        json res = json::array();
        for (const auto& c : req["levelOffset"]) {
            const int pl = c[0].get<int>();
            const int nl = c[1].get<int>();
            const int64_t xp = c[2].get<int64_t>();
            const int dmg = c[3].get<int>();
            std::string t;
            switch (LevelOffsetRules::tier(pl, nl)) {
                case EnemyLevelTier::GREEN: t = "GREEN"; break;
                case EnemyLevelTier::WHITE: t = "WHITE"; break;
                case EnemyLevelTier::RED: t = "RED"; break;
                case EnemyLevelTier::BLACK: t = "BLACK"; break;
            }
            res.push_back(json{
                {"tier", t},
                {"xpPct", LevelOffsetRules::xpPercent(pl, nl)},
                {"xp", LevelOffsetRules::scaleXp(xp, pl, nl)},
                {"p2n", LevelOffsetRules::scalePlayerDamageToNpc(dmg, pl, nl)},
                {"n2p", LevelOffsetRules::scaleNpcDamageToPlayer(dmg, pl, nl)}
            });
        }
        out["levelOffset"] = std::move(res);
    }

    if (req.contains("movement")) {
        json steps = json::array();
        for (const auto& s : req["movement"]) {
            const float dx = s.at("dx").get<float>();
            const float dy = s.at("dy").get<float>();
            std::optional<int> sp = s.at("sprint").is_null() ? std::nullopt : std::optional<int>(s.at("sprint").get<int>());
            const bool stam = s.at("stamina").get<bool>();
            const int basePct = s.at("basePct").get<int>();
            const int hz = s.at("hz").get<int>();
            const auto r = MovementRules::limitStep(dx, dy, sp, stam, basePct, hz);
            steps.push_back(json{
                {"dx", static_cast<int>(std::llround(r.dx * 1000.0f))},
                {"dy", static_cast<int>(std::llround(r.dy * 1000.0f))},
                {"sprinting", r.sprinting}
            });
        }
        out["movement"] = std::move(steps);
    }

    return out;
}
