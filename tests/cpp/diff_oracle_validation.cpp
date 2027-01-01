#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/combat/ActionCombatRules.hpp"
#include "morgana/domain/validation/ContentValidation.hpp"

#include <algorithm>
#include <nlohmann/json.hpp>
#include <string>
#include <tuple>
#include <vector>

using nlohmann::json;
using namespace morgana::domain;
using namespace morgana::domain::combat;
using namespace morgana::domain::validation;

namespace {

std::string colName(ContentCollection c) {
    for (const auto& e : schema::EnumTraits<ContentCollection>::entries()) {
        if (e.value == c) return e.name;
    }
    return "MAPS";
}

std::string sevName(IssueSeverity s) { return s == IssueSeverity::ERROR ? "ERROR" : "WARNING"; }

std::string playSevName(PlayabilitySeverity s) {
    if (s == PlayabilitySeverity::ERROR) return "ERROR";
    if (s == PlayabilitySeverity::WARNING) return "WARNING";
    return "INFO";
}

std::string dirName(spatial::Direction d) {
    for (const auto& e : schema::EnumTraits<spatial::Direction>::entries()) {
        if (e.value == d) return e.name;
    }
    return "DOWN";
}

ContentCatalog parseCatalog(const json& j) {
    ContentCatalog cat;
    auto loadMap = [&](const char* key, auto& dst) {
        if (!j.contains(key)) return;
        for (const auto& item : j[key]) {
            auto doc = schema::fromJson<typename std::decay_t<decltype(dst)>::mapped_type>(item);
            dst[doc.id] = std::move(doc);
        }
    };
    loadMap("maps", cat.maps);
    loadMap("classes", cat.classes);
    loadMap("items", cat.items);
    loadMap("npcs", cat.npcs);
    loadMap("spells", cat.spells);
    loadMap("shops", cat.shops);
    loadMap("resources", cat.resources);
    loadMap("recipes", cat.recipes);
    loadMap("quests", cat.quests);
    loadMap("events", cat.events);
    loadMap("commonEvents", cat.commonEvents);
    loadMap("animations", cat.animations);
    loadMap("actionSkills", cat.actionSkills);
    loadMap("weaponSets", cat.weaponSets);
    loadMap("tilesets", cat.tilesets);
    return cat;
}

} // namespace

json runSlice6Oracle(const json& req) {
    json out = json::object();

    if (req.contains("combatRules")) {
        const auto& c = req["combatRules"];
        json shapes = json::array();
        for (const auto& sc : c.at("shapes")) {
            const auto hb = schema::fromJson<content::SkillHitbox>(sc.at("hb"));
            shapes.push_back(json{
                {"inShape", ActionCombatRules::inShape(
                    hb, sc.at("cx").get<double>(), sc.at("cy").get<double>(),
                    sc.at("fx").get<double>(), sc.at("fy").get<double>(),
                    sc.at("tx").get<double>(), sc.at("ty").get<double>(),
                    sc.value("targetRadius", ActionCombatRules::kTargetRadius))},
                {"reachTiles", ActionCombatRules::reachTiles(
                    hb, sc.value("tileSize", 32),
                    sc.value("targetRadius", ActionCombatRules::kTargetRadius))},
            });
        }
        json fallbacks = json::array();
        for (const auto& tok : c.at("tokens")) {
            fallbacks.push_back(ActionCombatRules::tokenFallbacks(tok.get<std::string>()));
        }
        json dirs = json::array();
        for (const auto& d : c.at("dirs")) {
            dirs.push_back(dirName(ActionCombatRules::nearestDirection(d.at(0).get<double>(), d.at(1).get<double>())));
        }
        out["combatRules"] = json{
            {"dirs", std::move(dirs)},
            {"fallbacks", std::move(fallbacks)},
            {"shapes", std::move(shapes)},
        };
    }

    if (req.contains("validate")) {
        const auto& v = req["validate"];
        const auto game = v.contains("game")
            ? schema::fromJson<game::GameDefinition>(v["game"])
            : game::BlankGame::definition();
        const auto cat = parseCatalog(v.at("catalog"));
        const auto report = ContentValidator::validate(cat, game);
        std::vector<std::tuple<std::string, std::string, int, std::string, std::string>> rows;
        for (const auto& i : report.issues) {
            rows.emplace_back(sevName(i.severity), colName(i.collection), i.id, i.pointer, i.code);
        }
        std::sort(rows.begin(), rows.end());
        json arr = json::array();
        for (const auto& [sev, col, id, ptr, code] : rows) {
            arr.push_back(sev + "|" + col + "|" + std::to_string(id) + "|" + ptr + "|" + code);
        }
        out["validate"] = std::move(arr);
    }

    if (req.contains("salvage")) {
        const auto& sv = req["salvage"];
        const auto game = game::BlankGame::definition();
        const auto incoming = parseCatalog(sv.at("incoming"));
        const auto live = parseCatalog(sv.at("live"));
        const auto res = ContentSalvage::salvage(incoming, {}, live, game);
        json rej = json::array();
        for (const auto& r : res.rejected) {
            rej.push_back(colName(r.collection) + "|" + std::to_string(r.id) + "|" + (r.keptPrevious ? "kept" : "dropped"));
        }
        out["salvage"] = json{
            {"applicable", res.applicable},
            {"rejected", std::move(rej)},
        };
    }

    if (req.contains("playability")) {
        const auto cat = parseCatalog(req["playability"].at("catalog"));
        const auto report = PlayabilityLint::lint(cat);
        json iss = json::array();
        for (const auto& i : report.issues) {
            iss.push_back(playSevName(i.severity) + "|" + i.code + "|" + colName(i.collection) + "|" +
                          std::to_string(i.id) + "|" + std::to_string(i.mapId) + "|" +
                          std::to_string(i.x) + "|" + std::to_string(i.y));
        }
        out["playability"] = json{
            {"issues", std::move(iss)},
            {"ok", report.ok},
            {"stats", json{
                {"chokePoints", report.stats.chokePoints},
                {"maps", report.stats.maps},
                {"obtainableItems", report.stats.obtainableItems},
                {"reachableMaps", report.stats.reachableMaps},
                {"reachableTiles", report.stats.reachableTiles},
                {"walkableTiles", report.stats.walkableTiles},
            }},
        };
    }

    return out;
}
