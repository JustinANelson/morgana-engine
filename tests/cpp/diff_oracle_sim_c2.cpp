#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/sim/EventAdminOps.hpp"
#include "morgana/domain/sim/InventoryEconomyOps.hpp"
#include "morgana/domain/sim/ScriptOps.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"

#include <nlohmann/json.hpp>
#include <string>

using nlohmann::json;
using namespace morgana::domain;
using namespace morgana::domain::sim;

namespace {

std::optional<int> firstSlotOf(const item::Inventory& inv, int itemId) {
    for (size_t i = 0; i < inv.slots.size(); ++i) {
        if (inv.slots[i].has_value() && inv.slots[i]->itemId == itemId) return static_cast<int>(i);
    }
    return std::nullopt;
}

} // namespace

json runSlice8c2Oracle(const json& req) {
    auto def = game::BlankGame::definition();
    const int64_t seed = req.value("seed", int64_t(42));
    WorldSimulation sim(std::make_unique<SeededRandomSource>(seed), game::CompiledGame::compile(def));

    if (req.contains("items")) {
        for (const auto& ij : req["items"]) {
            auto it = schema::fromJson<item::ItemDefinition>(ij);
            sim.items[it.id] = it;
        }
    }
    if (req.contains("shops")) {
        for (const auto& sj : req["shops"]) {
            auto sh = schema::fromJson<content::ShopDefinition>(sj);
            sim.shops[sh.id] = sh;
        }
    }
    if (req.contains("recipes")) {
        for (const auto& rj : req["recipes"]) {
            auto rc = schema::fromJson<content::RecipeDefinition>(rj);
            sim.recipes[rc.id] = rc;
        }
    }
    if (req.contains("resources")) {
        for (const auto& rj : req["resources"]) {
            auto rs = schema::fromJson<content::ResourceDefinition>(rj);
            sim.resources[rs.id] = rs;
        }
    }
    if (req.contains("quests")) {
        for (const auto& qj : req["quests"]) {
            auto q = schema::fromJson<event::QuestDefinition>(qj);
            sim.quests[q.id] = q;
        }
    }
    if (req.contains("events")) {
        for (const auto& ej : req["events"]) {
            auto ev = schema::fromJson<event::EventDefinition>(ej);
            sim.events[ev.id] = ev;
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
        ch.accessLevel = h.contains("accessLevel")
            ? schema::fromJson<access::AccessLevel>(h["accessLevel"])
            : access::AccessLevel::PLAYER;
        const auto dir = h.contains("dir") ? schema::fromJson<spatial::Direction>(h["dir"]) : spatial::Direction::RIGHT;
        ch.position = spatial::WorldPosition::fromTile(
            h.at("mapId").get<int>(), h.at("x").get<int>(), h.at("y").get<int>(), dir, 32
        );
        if (h.contains("startItems")) {
            for (const auto& si : h["startItems"]) {
                const int itemId = si.at("itemId").get<int>();
                const int amount = si.at("amount").get<int>();
                ch.inventory = ch.inventory.addItem(sim.items.at(itemId), amount).updatedInventory;
            }
        }
        sim.spawnOrUpdatePlayer(ch);
    }

    const auto& lifeId = sim.game.lifeVitalId();
    json trace = json::array();
    for (const auto& step : req.at("steps")) {
        const std::string kind = step.at("kind").get<std::string>();
        if (kind == "tick") {
            sim.stepTick(step.value("deltaMs", 50));
        } else if (kind == "interact") {
            (void)playerInteractFacingImpl(sim, step.at("id").get<std::string>());
        } else if (kind == "openShop") {
            std::vector<WorldSimulationEvent> out;
            openShopFor(sim, step.at("id").get<std::string>(), step.at("shopId").get<int>(), out);
        } else if (kind == "buy") {
            (void)shopBuyImpl(sim, step.at("id").get<std::string>(), step.at("shopId").get<int>(), step.at("entry").get<int>(), step.value("qty", 1));
        } else if (kind == "sell") {
            const auto slot = firstSlotOf(sim.players.at(step.at("id").get<std::string>()).inventory, step.at("itemId").get<int>());
            if (slot.has_value()) {
                (void)shopSellImpl(sim, step.at("id").get<std::string>(), step.at("shopId").get<int>(), *slot, step.value("qty", 1));
            }
        } else if (kind == "craft") {
            (void)craftRecipeImpl(sim, step.at("id").get<std::string>(), step.at("recipeId").get<int>());
        } else if (kind == "choice") {
            (void)selectDialogueChoiceImpl(sim, step.at("id").get<std::string>(), step.at("eventId").get<int>(), step.at("index").get<int>());
        } else if (kind == "admin") {
            (void)executeAdminSlashCommandImpl(sim, step.at("id").get<std::string>(), step.at("cmd").get<std::string>());
        } else if (kind == "visitMap") {
            std::vector<WorldSimulationEvent> out;
            checkQuestVisitMap(sim, sim.players.at(step.at("id").get<std::string>()), step.at("mapId").get<int>(), out);
            completeQuestIfEligible(sim, step.at("id").get<std::string>(), step.at("questId").get<int>(), out);
        } else if (kind == "scriptGive") {
            script::effect::GiveItem gi;
            gi.playerId = step.at("id").get<std::string>();
            gi.itemId = step.at("itemId").get<int>();
            gi.amount = step.at("amount").get<int>();
            (void)applyScriptEffectImpl(sim, gi);
        }

        const auto& p = sim.players.at("p1");
        json row = json::object();
        row["gold"] = p.inventory.totalCountOf(1);
        row["ore"] = p.inventory.totalCountOf(2);
        row["tonic"] = p.inventory.totalCountOf(3);
        row["blade"] = p.inventory.totalCountOf(4);
        row["hp"] = p.vitals.at(lifeId).cur;
        row["xp"] = std::to_string(p.xp);
        row["sw"] = p.switches.count("met") ? p.switches.at("met") : false;
        row["var"] = p.variables.count("favors") ? p.variables.at("favors") : 0;
        row["tick"] = sim.currentTick;
        trace.push_back(row);
    }

    json out = json::object();
    out["trace"] = trace;
    return out;
}
