#include "morgana/domain/combat/ActionCombatModule.hpp"
#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/sim/CombatOps.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"

#include <nlohmann/json.hpp>
#include <string>

using nlohmann::json;
using namespace morgana::domain;
using namespace morgana::domain::sim;

json runSlice8c1Oracle(const json& req) {
    auto def = game::BlankGame::definition();
    const int64_t seed = req.value("seed", int64_t(42));
    WorldSimulation sim(std::make_unique<SeededRandomSource>(seed), game::CompiledGame::compile(def));

    if (req.contains("npcs")) {
        for (const auto& nj : req["npcs"]) {
            auto n = schema::fromJson<content::NpcDefinition>(nj);
            sim.npcs[n.id] = n;
        }
    }
    if (req.contains("items")) {
        for (const auto& ij : req["items"]) {
            auto it = schema::fromJson<item::ItemDefinition>(ij);
            sim.items[it.id] = it;
        }
    }
    if (req.contains("spells")) {
        for (const auto& sj : req["spells"]) {
            auto sp = schema::fromJson<content::SpellDefinition>(sj);
            sim.spells[sp.id] = sp;
        }
    }
    for (const auto& mj : req.at("maps")) {
        sim.registerMap(schema::fromJson<map::MapDefinition>(mj));
    }

    if (req.contains("hero")) {
        const auto& h = req["hero"];
        entity::CharacterState ch;
        ch.id = h.at("id").get<std::string>();
        ch.accountId = h.value("accountId", std::string("acc1"));
        ch.name = h.at("name").get<std::string>();
        ch.classId = h.value("classId", 1);
        ch.level = h.value("level", 1);
        const auto dir = h.contains("dir") ? schema::fromJson<spatial::Direction>(h["dir"]) : spatial::Direction::RIGHT;
        ch.position = spatial::WorldPosition::fromTile(
            h.at("mapId").get<int>(), h.at("x").get<int>(), h.at("y").get<int>(), dir, 32
        );
        if (h.contains("weaponId")) {
            item::ItemStack stk;
            stk.itemId = h["weaponId"].get<int>();
            stk.amount = 1;
            ch.equipment.equipped[item::EquipmentSlot{"WEAPON"}] = stk;
        }
        sim.spawnOrUpdatePlayer(ch);
    }

    const auto& lifeId = sim.game.lifeVitalId();
    json trace = json::array();
    for (const auto& step : req.at("steps")) {
        const std::string kind = step.at("kind").get<std::string>();
        if (kind == "tick") {
            sim.stepTick(step.value("deltaMs", 50));
        } else if (kind == "attack") {
            sim.combat->onPlayerAttack(sim, step.at("id").get<std::string>());
        } else if (kind == "cast") {
            std::optional<std::string_view> tid;
            std::string tidBuf;
            if (step.contains("targetId") && !step["targetId"].is_null()) {
                tidBuf = step["targetId"].get<std::string>();
                tid = tidBuf;
            }
            sim.combat->onPlayerCastSpell(sim, step.at("id").get<std::string>(), step.at("spellId").get<int>(), tid, step.value("tx", 0), step.value("ty", 0));
        } else if (kind == "pattern") {
            script::effect::SpawnBulletPattern pat;
            pat.mapId = step.at("mapId").get<int>();
            pat.tileX = step.at("x").get<int>();
            pat.tileY = step.at("y").get<int>();
            pat.pattern = step.at("pattern").get<std::string>();
            pat.count = step.at("count").get<int>();
            pat.damage = step.at("damage").get<int>();
            pat.speedPxPerTick = step.value("speed", 4.0f);
            pat.rangePx = step.value("rangePx", 128.0f);
            pat.isFromPlayer = step.value("isFromPlayer", false);
            pat.sourceEntityId = step.value("sourceId", std::string("boss-1"));
            std::vector<WorldSimulationEvent> tmp;
            spawnBulletPattern(sim, pat, tmp);
        }
        const auto& p = sim.players.at("p1");
        int npcHp = -1;
        int npcX = -1;
        int npcY = -1;
        if (sim.mapNpcs.count(1) && !sim.mapNpcs.at(1).empty()) {
            const auto& n = sim.mapNpcs.at(1).front();
            auto vit = n.vitals.find(lifeId);
            npcHp = vit != n.vitals.end() ? vit->second.cur : 0;
            npcX = n.tileX;
            npcY = n.tileY;
        }
        const int pHp = p.vitals.count(lifeId) ? p.vitals.at(lifeId).cur : 0;
        const size_t projCount = sim.mapProjectiles.count(1) ? sim.mapProjectiles.at(1).size() : 0;
        json row = json::object();
        row["tick"] = sim.currentTick;
        row["heroHp"] = pHp;
        row["heroXp"] = std::to_string(p.xp);
        row["heroLv"] = p.level;
        row["npcHp"] = npcHp;
        row["npcX"] = npcX;
        row["npcY"] = npcY;
        row["projCount"] = projCount;
        trace.push_back(std::move(row));
    }

    return json{{"trace", trace}};
}
