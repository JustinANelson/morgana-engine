#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/content/ActionCombatModels.hpp"
#include "morgana/domain/content/WorldContentModels.hpp"
#include "morgana/domain/entity/RuntimeEntities.hpp"
#include "morgana/domain/event/EventCommand.hpp"
#include "morgana/domain/event/EventConditions.hpp"
#include "morgana/domain/event/EventDefinition.hpp"
#include "morgana/domain/game/GameDefinitionCore.hpp"

#include <map>
#include <nlohmann/json.hpp>
#include <string>

using nlohmann::json;
using namespace morgana::domain;

json runContentSlice3Oracle(const json& req) {
    json out = json::object();

    if (req.contains("inputTokens")) {
        json arr = json::array();
        for (const auto& s : req["inputTokens"]) {
            const std::string raw = s.get<std::string>();
            const auto canon = content::InputTokens::canonical(raw);
            arr.push_back(json{
                {"canonical", canon.has_value() ? json(*canon) : json(nullptr)},
                {"valid", content::InputTokens::isValid(raw)},
            });
        }
        out["inputTokens"] = std::move(arr);
    }

    if (req.contains("npcFootprints")) {
        json arr = json::array();
        for (const auto& c : req["npcFootprints"]) {
            content::NpcDefinition npc;
            npc.footprintWidth = c.at("w").get<int>();
            npc.footprintHeight = c.at("h").get<int>();
            const int ax = c.at("ax").get<int>();
            const int ay = c.at("ay").get<int>();
            const int tx = c.at("tx").get<int>();
            const int ty = c.at("ty").get<int>();
            const int ts = c.at("ts").get<int>();
            auto tiles = npc.footprintTiles(ax, ay);
            json tileArr = json::array();
            for (const auto& t : tiles) tileArr.push_back(json::array({t.x, t.y}));
            auto [cx, cy] = npc.footprintCenterPixels(static_cast<float>(ax * ts), static_cast<float>(ay * ts), ts);
            arr.push_back(json{
                {"centerX", static_cast<int>(cx)},
                {"centerY", static_cast<int>(cy)},
                {"extraRadius", static_cast<int>(npc.extraRadiusPixels(ts))},
                {"occupies", npc.occupies(ax, ay, tx, ty)},
                {"tiles", std::move(tileArr)},
            });
        }
        out["npcFootprints"] = std::move(arr);
    }

    if (req.contains("spellHits")) {
        json arr = json::array();
        for (const auto& c : req["spellHits"]) {
            content::SpellDefinition sp;
            sp.hitCount = c.at("hitCount").get<int>();
            sp.maxHitCount = c.at("maxHitCount").get<int>();
            sp.maxSpellLevel = c.at("maxSpellLevel").get<int>();
            arr.push_back(sp.effectiveHitCount(c.at("level").get<int>()));
        }
        out["spellHits"] = std::move(arr);
    }

    if (req.contains("comparisons")) {
        json arr = json::array();
        for (const auto& c : req["comparisons"]) {
            const auto cmp = schema::fromJson<event::Comparison>(c.at("op"));
            arr.push_back(event::comparisonHolds(cmp, c.at("left").get<int>(), c.at("right").get<int>()));
        }
        out["comparisons"] = std::move(arr);
    }

    if (req.contains("eventRoundTrip")) {
        const auto ev = schema::fromJson<event::EventDefinition>(req["eventRoundTrip"]);
        const auto cborBytes = schema::toCbor(ev);
        const auto evFromCbor = schema::fromCbor<event::EventDefinition>(cborBytes);
        const bool equal = (ev == evFromCbor);
        json cmdTypes = json::array();
        for (const auto& p : evFromCbor.pages) {
            for (const auto& cmd : p.commands) {
                cmdTypes.push_back(cmd.typeName());
            }
        }
        out["eventRoundTrip"] = json{
            {"cborEqual", equal},
            {"cmdTypes", std::move(cmdTypes)},
            {"id", evFromCbor.id},
            {"pageCount", evFromCbor.pages.size()},
            {"json", schema::toJson(evFromCbor)},
        };
    }

    if (req.contains("npcBodyPos")) {
        json arr = json::array();
        for (const auto& c : req["npcBodyPos"]) {
            entity::MapNpcInstance npc;
            npc.tileX = c.at("tileX").get<int>();
            npc.tileY = c.at("tileY").get<int>();
            npc.subPixel = c.at("subPixel").get<bool>();
            npc.pixelX = c.at("pixelX").get<float>();
            npc.pixelY = c.at("pixelY").get<float>();
            const int ts = c.at("ts").get<int>();
            arr.push_back(json::array({static_cast<int>(npc.bodyX(ts)), static_cast<int>(npc.bodyY(ts))}));
        }
        out["npcBodyPos"] = std::move(arr);
    }

    if (req.contains("characterProgression")) {
        const auto& c = req["characterProgression"];
        auto gameDef = schema::fromJson<game::GameDefinitionCore>(c.at("game"));
        auto compiled = game::CompiledGameCore::compile(gameDef);
        std::map<int, item::ItemDefinition> catalog;
        for (const auto& itemJ : c.at("items")) {
            auto itemDef = schema::fromJson<item::ItemDefinition>(itemJ);
            catalog[itemDef.id] = std::move(itemDef);
        }
        auto ch = schema::fromJson<entity::CharacterState>(c.at("character"));
        const int64_t xpGain = c.at("xpGain").get<int64_t>();
        const int spPerLv = c.at("statPointsPerLevel").get<int>();
        std::map<std::string, int> autoGrowth;
        if (c.contains("autoGrowth")) {
            for (auto it = c["autoGrowth"].begin(); it != c["autoGrowth"].end(); ++it) {
                autoGrowth[it.key()] = it.value().get<int>();
            }
        }
        ch = ch.recalculateVitals(compiled, catalog, true);
        auto [after, gained] = ch.gainExperience(compiled, xpGain, spPerLv, catalog, autoGrowth);
        auto eff = after.effectiveAttributes(compiled, catalog);
        json vitals = json::object();
        for (const auto& [k, v] : after.vitals) {
            vitals[k] = json::array({v.cur, v.max});
        }
        out["characterProgression"] = json{
            {"effAttrs", schema::toJson(eff)},
            {"gained", gained},
            {"level", after.level},
            {"unspent", after.unspentStatPoints},
            {"vitals", std::move(vitals)},
            {"xp", std::to_string(after.xp)},
        };
    }

    return out;
}
