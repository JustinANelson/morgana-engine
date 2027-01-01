#include "morgana/domain/explore/WorldMapLayout.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"
#include "morgana/domain/mail/MailRules.hpp"
#include "morgana/domain/market/MarketRules.hpp"
#include "morgana/domain/sim/RandomSource.hpp"
#include "morgana/domain/social/GuildRules.hpp"

#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

using nlohmann::json;
using namespace morgana::domain::entity;
using namespace morgana::domain::explore;
using namespace morgana::domain::item;
using namespace morgana::domain::mail;
using namespace morgana::domain::market;
using namespace morgana::domain::sim;
using namespace morgana::domain::social;
namespace schema = morgana::domain::schema;

namespace {

std::map<int, ItemDefinition> readItemCatalog(const json& arr) {
    std::map<int, ItemDefinition> out;
    for (const auto& j : arr) {
        auto d = schema::fromJson<ItemDefinition>(j);
        out[d.id] = std::move(d);
    }
    return out;
}

} // namespace

json runItemRollOracle(const json& req) {
    const auto def = schema::fromJson<ItemDefinition>(req.at("item"));
    const auto rules = schema::fromJson<LootRules>(req.at("rules"));
    SeededRandomSource rng(req.at("seed").get<int64_t>());
    const auto rolls = ItemRoller::roll(def, req.at("itemLevel").get<int>(), &rules, rng);
    const auto sockets = ItemRoller::rollDropSockets(rolls ? &(*rolls) : nullptr, &rules, req.value("maxSockets", 0), rng);
    return json{
        {"rolls", rolls ? schema::toJson(*rolls) : json(nullptr)},
        {"sockets", sockets},
        {"displayName", ItemRollText::displayName(def, rolls ? &(*rolls) : nullptr, &rules, req.value("plus", 0))},
        {"price", ItemRollText::price(def.price, rolls ? &(*rolls) : nullptr, &rules, req.value("plus", 0))},
        {"rngFingerprint", std::to_string(rng.stateFingerprint())},
    };
}

json runInventoryOracle(const json& req) {
    const auto catalog = readItemCatalog(req.at("items"));
    Inventory inv(req.at("maxSlots").get<int>());
    json roomChecks = json::array();
    for (const auto& op : req.at("ops")) {
        const std::string kind = op.at("kind").get<std::string>();
        if (kind == "addItem") {
            inv = inv.addItem(catalog.at(op.at("itemId").get<int>()), op.at("amount").get<int>()).updatedInventory;
        } else if (kind == "addStack") {
            const auto st = schema::fromJson<ItemStack>(op.at("stack"));
            inv = inv.addStack(catalog.at(st.itemId), st).updatedInventory;
        } else if (kind == "removeByItemId") {
            if (auto n = inv.removeByItemId(op.at("itemId").get<int>(), op.at("amount").get<int>())) inv = std::move(*n);
        } else if (kind == "swapSlots") {
            inv = inv.swapSlots(op.at("from").get<int>(), op.at("to").get<int>());
        } else if (kind == "sorted") {
            inv = inv.sorted(catalog);
        } else if (kind == "roomFor") {
            roomChecks.push_back(inv.roomFor(catalog.at(op.at("itemId").get<int>())));
        }
    }
    json summary = json::array();
    for (const auto& s : inv.slots) {
        if (!s) summary.push_back(nullptr);
        else summary.push_back(json{{"itemId", s->itemId}, {"amount", s->amount}, {"durability", s->durability}, {"plus", s->plus}});
    }
    return json{{"slots", std::move(summary)}, {"roomChecks", std::move(roomChecks)}};
}

json runEquipmentOracle(const json& req) {
    const auto catalog = readItemCatalog(req.at("items"));
    const auto eq = schema::fromJson<EquipmentLoadout>(req.at("equipment"));
    GearRules gr;
    const auto& g = req.at("rules");
    gr.brokenPercent = g.value("brokenPercent", 0);
    gr.unarmedDamage = g.value("unarmedDamage", 2);
    gr.plusWeaponDamage = g.value("plusWeaponDamage", 3);
    gr.plusArmorDefense = g.value("plusArmorDefense", 2);
    gr.plusRingHp = g.value("plusRingHp", 15);
    gr.plusPercentPerLevel = g.value("plusPercentPerLevel", 0);
    gr.plusMinPerLevel = g.value("plusMinPerLevel", 0);
    gr.plusAllStats = g.value("plusAllStats", false);
    if (g.contains("rarityStatPercent")) {
        for (auto it = g["rarityStatPercent"].begin(); it != g["rarityStatPercent"].end(); ++it) {
            gr.rarityStatPercent[it.key()] = it.value().get<int>();
        }
    }
    json attrs = json::object();
    for (const auto& [k, v] : eq.totalAttributeBonuses(catalog, gr)) attrs[k] = v;

    std::optional<std::string> topRarity;
    if (req.contains("topRarity") && !req["topRarity"].is_null()) topRarity = req["topRarity"].get<std::string>();
    const auto layers = eq.resolvedPaperdollLayers(catalog, req.value("classId", 0), topRarity);
    json layersJson = json::array();
    for (const auto& l : layers) {
        layersJson.push_back(json{{"slot", schema::toJson(l.slot)}, {"spriteId", l.spriteId}, {"glow", l.glow}});
    }
    return json{
        {"attrs", std::move(attrs)},
        {"armor", eq.totalArmorDefense(catalog, gr)},
        {"hpBonus", eq.totalVitalMaxBonuses("hp", catalog, gr)},
        {"rolledAttack", eq.rolledAttackDamage(catalog, gr)},
        {"critBp", eq.totalCritBonusBp(catalog, gr)},
        {"dodgeBp", eq.totalDodgeBonusBp(catalog, gr)},
        {"leech", eq.totalLifeLeechPercent(catalog, gr)},
        {"mf", eq.totalMagicFindPercent(catalog, gr)},
        {"gemXp", eq.totalGemXpPercent(catalog, gr)},
        {"layers", std::move(layersJson)},
    };
}

json runGuildMailMarketOracle(const json& /*req*/) {
    // Guild succession scenario.
    auto g = GuildRules::create("g1", "Order", "ord", "alice");
    g = GuildRules::join(g, "bob").guild;
    g = GuildRules::join(g, "carol").guild;
    g = GuildRules::setRank(g, "alice", "carol", true).guild;
    g = GuildRules::leave(g, "alice").guild;
    g = GuildRules::setMotd(g, "carol", "Hail").guild;

    // Mail claim scenario.
    ItemDefinition potion;
    potion.id = 2; potion.name = "Salve"; potion.type = ItemType::CONSUMABLE; potion.maxStack = 999;
    MailMessageDocument msg;
    msg.id = "m1"; msg.subject = "Gift"; msg.attachedItem = ItemStack{2, 5, 100, std::nullopt, 0, 0, {}};
    const auto mailRes = MailRules::claim(msg, Inventory(2), &potion);

    // Market tax/proceeds/buy scenario.
    const auto marketTax = MarketRules::tax(1234);
    const auto marketProceeds = MarketRules::proceeds(1234);

    // WorldMapLayout scenario.
    const auto placed = WorldMapLayout::layout({
        {1, 0, 0, 2, 0}, {2, 0, 0, 3, 1}, {3, 0, 0, 0, 2}, {9, 0, 0, 0, 0}
    });
    json layoutJson = json::array();
    for (const auto& [id, p] : placed) layoutJson.push_back(json::array({id, p.x, p.y}));

    return json{
        {"guildFounder", g.founderCharacterId},
        {"guildMotd", g.motd},
        {"mailTaken", mailRes.taken},
        {"mailCount", mailRes.bag.totalCountOf(2)},
        {"marketTax", marketTax},
        {"marketProceeds", marketProceeds},
        {"layout", std::move(layoutJson)},
    };
}
