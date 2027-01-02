#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <limits>
#include <string>
#include <vector>

namespace morgana::domain::systems {

namespace {

int wornDurability(int cur, int by) noexcept {
    return std::max(0, cur - by);
}

void announceWear(
    const sim::WorldSimulation& sim, const entity::CharacterState& player,
    const item::ItemStack& before, const item::ItemStack& after,
    std::vector<sim::WorldSimulationEvent>& out
) {
    auto iit = sim.items.find(after.itemId);
    const std::string name = iit != sim.items.end() ? iit->second.name : "gear";
    if (after.durability <= 0 && before.durability > 0) {
        out.push_back(sim.tellPlayer(player, "Your " + name + " broke! Repair it at an Armorer.", "WARNING"));
    } else if (after.durability <= 10 && before.durability > 10) {
        out.push_back(sim.tellPlayer(player, "Your " + name + " is nearly broken (" + std::to_string(after.durability) + "%).", "WARNING"));
    }
}

void wearWeapon(sim::WorldSimulation& sim, std::string_view characterId, std::vector<sim::WorldSimulationEvent>& out) {
    const auto& cfg = sim.game.definition().durability;
    if (!cfg.has_value() || !cfg->enabled) return;
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return;
    const item::EquipmentSlot weaponSlot{"WEAPON"};
    const auto beforeOpt = pit->second.equipment.getActive(weaponSlot);
    if (!beforeOpt.has_value()) return;
    if (cfg->weaponWearChancePercent <= 0 || sim.rng->nextIntInclusive(1, 100) > cfg->weaponWearChancePercent) return;
    auto after = *beforeOpt;
    after.durability = wornDurability(after.durability, cfg->wearPerHit);
    pit->second.equipment.equipped[weaponSlot] = after;
    announceWear(sim, pit->second, *beforeOpt, after, out);
    out.push_back(sim::ev::CharacterUpdated{pit->second});
}

entity::CharacterState wearArmor(
    sim::WorldSimulation& sim, const entity::CharacterState& player, std::vector<sim::WorldSimulationEvent>& out
) {
    const auto& cfg = sim.game.definition().durability;
    if (!cfg.has_value() || !cfg->enabled || cfg->armorWearChancePercent <= 0) return player;
    static const char* const kArmorSlots[] = {"ARMOR", "HELMET", "SHIELD", "BOOTS"};
    std::vector<item::EquipmentSlot> candidates;
    for (const char* name : kArmorSlots) {
        item::EquipmentSlot s{name};
        if (player.equipment.getActive(s).has_value()) candidates.push_back(std::move(s));
    }
    if (candidates.empty() || sim.rng->nextIntInclusive(1, 100) > cfg->armorWearChancePercent) return player;
    const auto& slot = candidates[static_cast<size_t>(sim.rng->nextIntInclusive(0, static_cast<int>(candidates.size()) - 1))];
    const auto before = *player.equipment.getEquipped(slot);
    auto after = before;
    after.durability = wornDurability(after.durability, cfg->wearPerHit);
    auto updated = player;
    updated.equipment.equipped[slot] = after;
    announceWear(sim, updated, before, after, out);
    return updated;
}

std::vector<sim::WorldSimulationEvent> repairGear(sim::WorldSimulation& sim, std::string_view characterId, int currencyItemId) {
    const auto& cfg = sim.game.definition().durability;
    if (!cfg.has_value() || !cfg->enabled) return {};
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return {};
    auto player = pit->second;

    auto costOf = [&](const item::ItemStack& stack) -> int {
        if (stack.durability >= 100) return 0;
        auto iit = sim.items.find(stack.itemId);
        if (iit == sim.items.end()) return 0;
        return cfg->repairCost(iit->second.price, 100 - stack.durability);
    };
    int total = 0;
    for (const auto& [_, st] : player.equipment.equipped) total += costOf(st);
    for (const auto& stOpt : player.inventory.slots) {
        if (stOpt.has_value()) total += costOf(*stOpt);
    }
    if (total <= 0) return {sim.tellPlayer(player, "Nothing needs repairing.", "INFO")};
    auto cit = sim.items.find(currencyItemId);
    const std::string currencyName = cit != sim.items.end() ? cit->second.name : "currency";
    auto paid = player.inventory.removeByItemId(currencyItemId, total);
    if (!paid.has_value()) {
        return {sim.tellPlayer(player, "Repairs cost " + std::to_string(total) + " " + currencyName + "; you don't have enough.", "WARNING")};
    }
    player.inventory = std::move(*paid);
    for (auto& stOpt : player.inventory.slots) {
        if (stOpt.has_value() && stOpt->durability < 100) stOpt->durability = 100;
    }
    for (auto& [_, st] : player.equipment.equipped) {
        if (st.durability < 100) st.durability = 100;
    }
    sim.players[cid] = player;
    return {
        sim.tellPlayer(player, "Repaired all gear for " + std::to_string(total) + " " + currencyName + ".", "GOOD"),
        sim::ev::CharacterUpdated{player}
    };
}

std::vector<sim::WorldSimulationEvent> respecAttributes(
    sim::WorldSimulation& sim, std::string_view characterId, int currencyItemId, int pricePerPoint
) {
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return {};
    auto player = pit->second;
    auto cit = sim.classes.find(player.classId);
    const content::ClassDefinition* cls = cit != sim.classes.end() ? &cit->second : nullptr;
    const int levelsGained = std::max(0, player.level - 1);

    std::map<std::string, int> floorAttrs;
    int spent = 0;
    for (const auto& a : sim.game.definition().attributes) {
        int base = a.base;
        if (cls) {
            auto bit = cls->baseAttributes.find(a.id);
            if (bit != cls->baseAttributes.end()) base = bit->second;
            auto git = cls->autoStatGrowthPerLevel.find(a.id);
            if (git != cls->autoStatGrowthPerLevel.end()) base += git->second * levelsGained;
        }
        floorAttrs[a.id] = base;
        auto ait = player.attributes.find(a.id);
        const int cur = ait != player.attributes.end() ? ait->second : base;
        spent += std::max(0, cur - base);
    }
    if (spent <= 0) return {sim.tellPlayer(player, "You have no spent attribute points to take back.", "INFO")};
    const int64_t cost = static_cast<int64_t>(spent) * std::max(0, pricePerPoint);
    if (cost > 0) {
        auto iit = sim.items.find(currencyItemId);
        const std::string name = iit != sim.items.end() ? iit->second.name : "currency";
        auto paid = player.inventory.removeByItemId(currencyItemId, static_cast<int>(std::min<int64_t>(cost, std::numeric_limits<int>::max())));
        if (!paid.has_value()) {
            return {sim.tellPlayer(player, "Taking back " + std::to_string(spent) + " points costs " + std::to_string(cost) + " " + name + "; you don't have enough.", "WARNING")};
        }
        player.inventory = std::move(*paid);
    }
    for (const auto& [k, v] : floorAttrs) player.attributes[k] = v;
    player.unspentStatPoints += spent;
    player = player.recalculateVitals(sim.game.toCore(), sim.items, false, sim.game.definition().gearRules());
    sim.players[cid] = player;
    return {
        sim.tellPlayer(
            player,
            "Your attributes are reset: " + std::to_string(spent) + " points are yours to place again" +
            (cost > 0 ? (" (paid " + std::to_string(cost) + ").") : "."),
            "GOOD"
        ),
        sim::ev::CharacterUpdated{player}
    };
}

std::vector<sim::WorldSimulationEvent> changeClassTemplate(
    sim::WorldSimulation& sim, std::string_view characterId, int classId, int currencyItemId, int cost
) {
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return {};
    auto player = pit->second;
    auto cit = sim.classes.find(classId);
    if (cit == sim.classes.end()) {
        return {sim.tellPlayer(player, "Unknown build template #" + std::to_string(classId) + ".", "WARNING")};
    }
    const auto& newCls = cit->second;
    if (player.classId == classId) {
        return {sim.tellPlayer(player, "You are already using the " + newCls.name + " build template.", "INFO")};
    }
    const int price = std::max(0, cost);
    if (price > 0) {
        auto iit = sim.items.find(currencyItemId);
        const std::string name = iit != sim.items.end() ? iit->second.name : "currency";
        auto paid = player.inventory.removeByItemId(currencyItemId, price);
        if (!paid.has_value()) {
            return {sim.tellPlayer(player, "Switching to " + newCls.name + " costs " + std::to_string(price) + " " + name + "; you don't have enough.", "WARNING")};
        }
        player.inventory = std::move(*paid);
    }
    const int levelsGained = std::max(0, player.level - 1);
    for (const auto& a : sim.game.definition().attributes) {
        auto bit = newCls.baseAttributes.find(a.id);
        const int base = bit != newCls.baseAttributes.end() ? bit->second : a.base;
        auto git = newCls.autoStatGrowthPerLevel.find(a.id);
        const int growth = (git != newCls.autoStatGrowthPerLevel.end() ? git->second : 0) * levelsGained;
        player.attributes[a.id] = base + growth;
    }
    int paragonPoints = 0;
    const auto& paragon = sim.game.definition().paragon;
    if (paragon.has_value() && paragon->enabled) {
        paragonPoints = std::max(0, paragon->level(player)) * paragon->statPointsPerLevel;
    }
    const int levelPoints = newCls.autoStatGrowthPerLevel.empty() ? (newCls.statPointsPerLevel * levelsGained) : 0;
    player.classId = newCls.id;
    player.unspentStatPoints = levelPoints + paragonPoints;
    player = player.recalculateVitals(sim.game.toCore(), sim.items, true, sim.game.definition().gearRules());
    sim.players[cid] = player;
    const std::string msg = newCls.autoStatGrowthPerLevel.empty()
        ? ("Switched to " + newCls.name + " (Manual): you have " + std::to_string(player.unspentStatPoints) + " stat points to allocate!")
        : ("Switched to " + newCls.name + ": attributes updated for Lv " + std::to_string(player.level) + ".");
    return {sim.tellPlayer(player, msg, "GOOD"), sim::ev::CharacterUpdated{player}};
}

class DurabilitySystemImpl final : public sim::CombatObserver, public sim::EventCommandHandler, public sim::GameSystem {
public:
    std::string_view key() const noexcept override { return sim::optionalModuleKey(sim::OptionalModule::DURABILITY); }

    void afterAttack(sim::WorldSimulation& sim, std::string_view attackerId, std::vector<sim::WorldSimulationEvent>& out) override {
        wearWeapon(sim, attackerId, out);
    }

    entity::CharacterState afterStruck(
        sim::WorldSimulation& sim, const entity::CharacterState& victim, std::vector<sim::WorldSimulationEvent>& out
    ) override {
        return wearArmor(sim, victim, out);
    }

    bool handle(
        sim::WorldSimulation& sim, std::string_view characterId, const event::EventCommand& cmd,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        const auto* rg = std::get_if<event::cmd::RepairGear>(&cmd.data);
        if (!rg) return false;
        auto evs = repairGear(sim, characterId, rg->currencyItemId);
        out.insert(out.end(), evs.begin(), evs.end());
        return true;
    }
};

class RespecSystemImpl final : public sim::EventCommandHandler, public sim::GameSystem {
public:
    std::string_view key() const noexcept override { return sim::optionalModuleKey(sim::OptionalModule::RESPEC); }

    bool handle(
        sim::WorldSimulation& sim, std::string_view characterId, const event::EventCommand& cmd,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        if (const auto* r = std::get_if<event::cmd::RespecAttributes>(&cmd.data)) {
            auto evs = respecAttributes(sim, characterId, r->currencyItemId, r->pricePerPoint);
            out.insert(out.end(), evs.begin(), evs.end());
            return true;
        }
        if (const auto* c = std::get_if<event::cmd::ChangeClass>(&cmd.data)) {
            auto evs = changeClassTemplate(sim, characterId, c->classId, c->currencyItemId, c->cost);
            out.insert(out.end(), evs.begin(), evs.end());
            return true;
        }
        return false;
    }
};

} // namespace

std::shared_ptr<sim::SystemObject> makeDurabilitySystem() {
    static auto inst = std::make_shared<DurabilitySystemImpl>();
    return inst;
}

std::shared_ptr<sim::SystemObject> makeRespecSystem() {
    static auto inst = std::make_shared<RespecSystemImpl>();
    return inst;
}

} // namespace morgana::domain::systems
