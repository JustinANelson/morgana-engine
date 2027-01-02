#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/item/ItemRolls.hpp"
#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace morgana::domain::systems {

namespace {

const item::RarityDefinition* nextRarityOf(const sim::WorldSimulation& sim, const item::ItemStack& stack) {
    const auto& loot = sim.game.definition().loot;
    if (!loot.has_value()) return nullptr;
    const auto& rarities = loot->rarities;
    if (rarities.empty()) return nullptr;
    int currentIdx = -1;
    if (stack.rolls.has_value()) {
        for (size_t i = 0; i < rarities.size(); ++i) {
            if (rarities[i].id == stack.rolls->rarity) { currentIdx = static_cast<int>(i); break; }
        }
    } else {
        currentIdx = 0;
        for (size_t i = 0; i < rarities.size(); ++i) {
            if (rarities[i].unlabeled) { currentIdx = static_cast<int>(i); break; }
        }
    }
    if (currentIdx < 0 || static_cast<size_t>(currentIdx + 1) >= rarities.size()) return nullptr;
    return &rarities[static_cast<size_t>(currentIdx + 1)];
}

std::vector<sim::WorldSimulationEvent> upgradeAlongChain(
    sim::WorldSimulation& sim, std::string_view characterId, const item::EquipmentSlot& slot,
    const item::ItemStack& stack, const item::ItemDefinition& def, const std::string& name
) {
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return {};
    auto player = pit->second;
    auto warn = [&](std::string text) -> std::vector<sim::WorldSimulationEvent> {
        return {sim.tellPlayer(player, std::move(text), "WARNING")};
    };
    if (!def.upgradeCost.has_value()) return {};
    const auto& cost = *def.upgradeCost;
    auto nit = sim.items.find(def.nextTierItemId);
    if (def.nextTierItemId <= 0 || nit == sim.items.end()) return warn(name + " cannot be upgraded to a higher level.");
    const auto& next = nit->second;
    if (player.level < next.levelReq) return warn("You need level " + std::to_string(next.levelReq) + " to wear " + next.name + ".");
    if (auto ref = sim.itemRefusal(player, next); ref.has_value()) return warn(*ref);

    const item::ItemDefinition* currency = nullptr;
    if (auto c1 = sim.items.find(1); c1 != sim.items.end() && c1->second.type == item::ItemType::CURRENCY) {
        currency = &c1->second;
    } else {
        for (const auto& [_, idef] : sim.items) {
            if (idef.type == item::ItemType::CURRENCY) { currency = &idef; break; }
        }
    }

    auto inventory = player.inventory;
    std::string missing;
    auto addMissing = [&](const std::string& s) {
        if (!missing.empty()) missing += ", ";
        missing += s;
    };
    for (const auto& [id, amount] : cost.materials) {
        if (!inventory.hasItem(id, amount)) {
            auto mit = sim.items.find(id);
            addMissing(std::to_string(amount) + " " + (mit != sim.items.end() ? mit->second.name : ("item " + std::to_string(id))));
        }
    }
    if (cost.gold > 0 && (!currency || !inventory.hasItem(currency->id, cost.gold))) {
        addMissing(std::to_string(cost.gold) + " " + (currency ? currency->name : "gold"));
    }
    if (!missing.empty()) return warn("Upgrading " + name + " to " + next.name + " needs " + missing + ".");

    for (const auto& [id, amount] : cost.materials) inventory = *inventory.removeByItemId(id, amount);
    if (cost.gold > 0 && currency) inventory = *inventory.removeByItemId(currency->id, cost.gold);

    auto upgraded = stack;
    upgraded.itemId = next.id;
    upgraded.durability = 100;
    const auto fresh = next.freshSockets();
    if (fresh.size() > upgraded.sockets.size()) upgraded.sockets.resize(fresh.size(), 0);
    if (upgraded.rolls.has_value()) upgraded.rolls->itemLevel = std::max(upgraded.rolls->itemLevel, next.levelReq);

    player.inventory = std::move(inventory);
    player.equipment.equipped[slot] = upgraded;
    player = player.recalculateVitals(sim.game.toCore(), sim.items, false, sim.game.definition().gearRules());
    sim.players[cid] = player;
    const std::string newName = item::ItemRollText::displayName(
        next, upgraded.rolls ? &(*upgraded.rolls) : nullptr, sim.game.definition().loot ? &(*sim.game.definition().loot) : nullptr, upgraded.plus
    );
    return {sim.tellPlayer(player, name + " is upgraded to " + newName + "!", "GOOD"), sim::ev::CharacterUpdated{player}};
}

std::vector<sim::WorldSimulationEvent> enhanceGear(
    sim::WorldSimulation& sim, std::string_view characterId, const event::cmd::UpgradeGear& cmd,
    const game::GearUpgradeDefinition& cfg, const item::ItemStack& stack, const std::string& name
) {
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return {};
    auto player = pit->second;
    auto warn = [&](std::string text) -> std::vector<sim::WorldSimulationEvent> {
        return {sim.tellPlayer(player, std::move(text), "WARNING")};
    };
    if (!cfg.enhancement.has_value()) return warn("Gear cannot be enhanced here.");
    const auto& ladder = *cfg.enhancement;
    const int target = stack.plus + 1;
    const game::EnhancementTier* tier = nullptr;
    for (const auto& t : ladder.tiers) {
        if (t.plus == target) { tier = &t; break; }
    }
    if (!tier) return warn(name + " is already at its highest +" + std::to_string(stack.plus) + ".");
    auto mit = sim.items.find(tier->materialItemId);
    if (mit == sim.items.end()) return warn("That enhancement needs a material that does not exist.");
    if (sim.game.definition().durability.has_value() && sim.game.definition().durability->enabled && stack.durability <= 0) {
        return warn(name + " is broken. Repair it first.");
    }
    auto paid = player.inventory.removeByItemId(tier->materialItemId, tier->materialAmount);
    if (!paid.has_value()) {
        return warn("To reach +" + std::to_string(target) + " you need " + std::to_string(tier->materialAmount) + " " + mit->second.name + ".");
    }

    const bool chancy = tier->chanceBasisPoints < 10'000;
    const int stacks = player.upgradePityStacks;
    const int chance = chancy ? std::min(10'000, tier->chanceBasisPoints + stacks * ladder.pityBonusBasisPointsPerStack) : 10'000;
    const bool success = !chancy || chance >= 10'000 || sim.rng->rollBasisPoints(chance);

    player.inventory = std::move(*paid);
    auto stackAfter = stack;
    std::string message;
    std::string tone;
    if (success) {
        stackAfter.plus = target;
        player.upgradePityStacks = chancy ? 0 : stacks;
        const std::string disp = item::ItemRollText::displayName(
            sim.items.at(stack.itemId), stack.rolls ? &(*stack.rolls) : nullptr, sim.game.definition().loot ? &(*sim.game.definition().loot) : nullptr, target
        );
        message = disp + " is enhanced to +" + std::to_string(target) + "!" +
                  ((chancy && stacks > 0) ? (" The " + std::to_string(stacks) + " pity stacks are spent.") : "");
        tone = "GOOD";
    } else {
        const int newStacks = std::min(ladder.maxPityStacks, stacks + ladder.pityGainPerFailure);
        const bool drops = ladder.dropPlusOnFailFrom >= 1 && ladder.dropPlusOnFailFrom <= target && stack.plus > 0;
        if (drops) stackAfter.plus = stack.plus - 1;
        stackAfter.durability = std::max(0, stack.durability - ladder.failDurabilityLoss);
        player.upgradePityStacks = newStacks;
        const int nextChance = std::min(10'000, tier->chanceBasisPoints + newStacks * ladder.pityBonusBasisPointsPerStack);
        message = "The enhancement of " + name + " to +" + std::to_string(target) + " failed" +
                  (drops ? (" and it falls back to +" + std::to_string(stackAfter.plus)) : "") +
                  ". Pity " + std::to_string(newStacks) + ": the next try is " + std::to_string(nextChance / 100) + "%.";
        tone = "WARNING";
    }
    player.equipment.equipped[cmd.slot] = stackAfter;
    player = player.recalculateVitals(sim.game.toCore(), sim.items, false, sim.game.definition().gearRules());
    sim.players[cid] = player;
    return {sim.tellPlayer(player, message, tone), sim::ev::CharacterUpdated{player}};
}

std::vector<sim::WorldSimulationEvent> raiseQuality(
    sim::WorldSimulation& sim, std::string_view characterId, const event::cmd::UpgradeGear& cmd,
    const game::GearUpgradeDefinition& cfg, const item::ItemStack& stack, const std::string& name
) {
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return {};
    auto player = pit->second;
    auto warn = [&](std::string text) -> std::vector<sim::WorldSimulationEvent> {
        return {sim.tellPlayer(player, std::move(text), "WARNING")};
    };
    if (!cfg.quality.has_value()) return {};
    const auto& rules = *cfg.quality;
    auto dit = sim.items.find(stack.itemId);
    if (dit == sim.items.end()) return {};
    const auto& def = dit->second;
    const auto& loot = sim.game.definition().loot;
    if (!loot.has_value() || !item::ItemRoller::canRoll(def)) return warn(name + " cannot change quality.");
    const auto* next = nextRarityOf(sim, stack);
    if (!next) return warn(name + " is already of the best quality.");
    const game::QualityStep* step = nullptr;
    for (const auto& s : rules.steps) {
        if (s.rarityId == next->id) { step = &s; break; }
    }
    if (!step) return warn(name + " cannot be raised to " + next->name + " this way.");
    const int materialId = step->materialItemId > 0 ? step->materialItemId : cmd.materialItemId;
    auto mit = sim.items.find(materialId);
    if (mit == sim.items.end()) return warn("That upgrade needs a material that does not exist.");
    auto paid = player.inventory.removeByItemId(materialId, step->materialAmount);
    if (!paid.has_value()) {
        return warn("Raising " + name + " to " + next->name + " needs " + std::to_string(step->materialAmount) + " " + mit->second.name + ".");
    }

    const bool chancy = step->chanceBasisPoints < 10'000;
    const int stacks = player.upgradePityStacks;
    const int chance = chancy ? std::min(10'000, step->chanceBasisPoints + stacks * rules.pityBonusBasisPointsPerStack) : 10'000;
    const bool success = !chancy || chance >= 10'000 || sim.rng->rollBasisPoints(chance);
    player.inventory = std::move(*paid);
    if (!success) {
        const int newStacks = std::min(rules.maxPityStacks, stacks + rules.pityGainPerFailure);
        player.upgradePityStacks = newStacks;
        sim.players[cid] = player;
        const int nextChance = std::min(10'000, step->chanceBasisPoints + newStacks * rules.pityBonusBasisPointsPerStack);
        return {
            sim.tellPlayer(player, "The attempt failed and the " + mit->second.name + " crumbled away. Pity " +
                std::to_string(newStacks) + ": the next try is " + std::to_string(nextChance / 100) + "%.", "WARNING"),
            sim::ev::CharacterUpdated{player}
        };
    }

    const int level = stack.rolls.has_value() ? stack.rolls->itemLevel : def.levelReq;
    const auto rolls = item::ItemRoller::rollAtRarity(def, level, &(*loot), *next, *sim.rng);
    auto raised = stack;
    raised.rolls = rolls;
    std::string message = name + " is refined to " + next->name + " quality: " +
                          item::ItemRollText::displayName(def, raised.rolls ? &(*raised.rolls) : nullptr, &(*loot), stack.plus) + "!";
    if (rules.socketChanceBasisPoints > 0 && static_cast<int>(raised.sockets.size()) < cfg.maxSockets &&
        sim.rng->rollBasisPoints(rules.socketChanceBasisPoints)) {
        raised.sockets.push_back(0);
        message += " It also gains a socket (" + std::to_string(raised.sockets.size()) + "/" + std::to_string(cfg.maxSockets) + ")!";
    }
    player.upgradePityStacks = chancy ? 0 : stacks;
    player.equipment.equipped[cmd.slot] = raised;
    sim.players[cid] = player;
    return {sim.tellPlayer(player, message, "GOOD"), sim::ev::CharacterUpdated{player}};
}

std::vector<sim::WorldSimulationEvent> upgradeGear(
    sim::WorldSimulation& sim, std::string_view characterId, const event::cmd::UpgradeGear& cmd
) {
    const auto& cfgOpt = sim.game.definition().gearUpgrade;
    if (!cfgOpt.has_value() || !cfgOpt->enabled) return {};
    const auto& cfg = *cfgOpt;
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return {};
    auto player = pit->second;
    auto warn = [&](std::string text) -> std::vector<sim::WorldSimulationEvent> {
        return {sim.tellPlayer(player, std::move(text), "WARNING")};
    };
    const auto stackOpt = player.equipment.getEquipped(cmd.slot);
    if (!stackOpt.has_value()) return warn("You are not wearing anything in that slot.");
    const auto& stack = *stackOpt;
    auto dit = sim.items.find(stack.itemId);
    if (dit == sim.items.end()) return {};
    const auto& def = dit->second;
    if (cmd.slot.id == "AMMO" || def.isEffectivelyStackable()) return warn(def.name + " cannot be upgraded.");
    const int amount = std::max(1, cmd.amount);
    const auto* lootPtr = sim.game.definition().loot ? &(*sim.game.definition().loot) : nullptr;
    const std::string name = item::ItemRollText::displayName(def, stack.rolls ? &(*stack.rolls) : nullptr, lootPtr, stack.plus);
    if (cmd.kind == event::GearUpgradeKind::ENHANCE) return enhanceGear(sim, cid, cmd, cfg, stack, name);
    const bool uniqueRefused = cmd.kind == event::GearUpgradeKind::ADD_SOCKET ||
                               cmd.kind == event::GearUpgradeKind::SOCKET_GEM ||
                               cmd.kind == event::GearUpgradeKind::UPGRADE_QUALITY;
    if (def.unique && uniqueRefused) return warn(name + " is a unique: it takes no sockets or gems and its quality is fixed.");
    if (cmd.kind == event::GearUpgradeKind::UPGRADE_QUALITY && cfg.quality.has_value()) {
        return raiseQuality(sim, cid, cmd, cfg, stack, name);
    }
    if (cmd.kind == event::GearUpgradeKind::UPGRADE_LEVEL && cmd.materialItemId <= 0 && def.upgradeCost.has_value()) {
        return upgradeAlongChain(sim, cid, cmd.slot, stack, def, name);
    }

    int materialId = cmd.materialItemId;
    if (cmd.kind == event::GearUpgradeKind::SOCKET_GEM && materialId <= 0) {
        for (const auto& sOpt : player.inventory.slots) {
            if (sOpt.has_value() && sim.items.contains(sOpt->itemId) && sim.items.at(sOpt->itemId).gem.has_value()) {
                materialId = sOpt->itemId;
                break;
            }
        }
        if (materialId <= 0) return warn("You are not carrying a gem.");
    }
    const game::SocketCost* socketCost = (cmd.kind == event::GearUpgradeKind::ADD_SOCKET && stack.sockets.size() < cfg.socketCosts.size())
        ? &cfg.socketCosts[stack.sockets.size()] : nullptr;
    if (socketCost && !socketCost->materials.empty()) materialId = socketCost->materials.begin()->first;
    auto mit = sim.items.find(materialId);
    if (mit == sim.items.end()) return warn("That upgrade needs a material that does not exist.");
    const auto& materialDef = mit->second;

    if (cmd.kind == event::GearUpgradeKind::ADD_SOCKET) {
        if (static_cast<int>(stack.sockets.size()) >= cfg.maxSockets) {
            return warn(name + " already has the most sockets (" + std::to_string(cfg.maxSockets) + ").");
        }
    } else if (cmd.kind == event::GearUpgradeKind::SOCKET_GEM) {
        if (!materialDef.gem.has_value()) return warn(materialDef.name + " is not a gem.");
        if (std::find(stack.sockets.begin(), stack.sockets.end(), 0) == stack.sockets.end()) {
            return warn(name + " has no empty socket. Open one first.");
        }
    } else if (cmd.kind == event::GearUpgradeKind::UPGRADE_LEVEL) {
        auto nit = sim.items.find(def.nextTierItemId);
        if (def.nextTierItemId <= 0 || nit == sim.items.end()) return warn(name + " cannot be upgraded to a higher level.");
        if (player.level < nit->second.levelReq) return warn("You need level " + std::to_string(nit->second.levelReq) + " to wear " + nit->second.name + ".");
        if (auto ref = sim.itemRefusal(player, nit->second); ref.has_value()) return warn(*ref);
    } else if (cmd.kind == event::GearUpgradeKind::UPGRADE_QUALITY) {
        if (!lootPtr || !item::ItemRoller::canRoll(def)) return warn(name + " cannot change quality.");
        if (!nextRarityOf(sim, stack)) return warn(name + " is already of the best quality.");
    }

    std::map<int, int> cost = socketCost ? socketCost->materials : std::map<int, int>{{materialId, amount}};
    std::string costText;
    for (const auto& [id, n] : cost) {
        if (!costText.empty()) costText += " and ";
        auto cit = sim.items.find(id);
        costText += std::to_string(n) + " " + (cit != sim.items.end() ? cit->second.name : ("item " + std::to_string(id)));
    }
    auto paid = player.inventory;
    for (const auto& [id, n] : cost) {
        auto rem = paid.removeByItemId(id, n);
        if (!rem.has_value()) return warn("You need " + costText + " for that.");
        paid = std::move(*rem);
    }
    player.inventory = std::move(paid);
    const int roll = cmd.successPercent >= 100 ? 1 : sim.rng->nextIntInclusive(1, 100);
    if (roll > cmd.successPercent) {
        sim.players[cid] = player;
        return {
            sim.tellPlayer(player, "The attempt failed and the " + materialDef.name + " crumbled away.", "WARNING"),
            sim::ev::CharacterUpdated{player}
        };
    }

    auto upgradedStack = stack;
    std::string msg;
    if (cmd.kind == event::GearUpgradeKind::ADD_SOCKET) {
        upgradedStack.sockets.push_back(0);
        msg = name + " gains a socket (" + std::to_string(upgradedStack.sockets.size()) + "/" + std::to_string(cfg.maxSockets) + ")!";
    } else if (cmd.kind == event::GearUpgradeKind::SOCKET_GEM) {
        auto it = std::find(upgradedStack.sockets.begin(), upgradedStack.sockets.end(), 0);
        if (it != upgradedStack.sockets.end()) *it = materialId;
        msg = materialDef.name + " is set into " + name + "!";
    } else if (cmd.kind == event::GearUpgradeKind::UPGRADE_LEVEL) {
        const auto& next = sim.items.at(def.nextTierItemId);
        upgradedStack.itemId = next.id;
        upgradedStack.durability = 100;
        if (upgradedStack.rolls.has_value()) upgradedStack.rolls->itemLevel = std::max(upgradedStack.rolls->itemLevel, next.levelReq);
        msg = name + " is upgraded to " + item::ItemRollText::displayName(next, upgradedStack.rolls ? &(*upgradedStack.rolls) : nullptr, lootPtr, upgradedStack.plus) + "!";
    } else if (cmd.kind == event::GearUpgradeKind::UPGRADE_QUALITY) {
        const int level = stack.rolls.has_value() ? stack.rolls->itemLevel : def.levelReq;
        const auto* next = nextRarityOf(sim, stack);
        upgradedStack.rolls = item::ItemRoller::rollAtRarity(def, level, lootPtr, *next, *sim.rng);
        msg = name + " is refined to " + next->name + " quality: " +
              item::ItemRollText::displayName(def, upgradedStack.rolls ? &(*upgradedStack.rolls) : nullptr, lootPtr, stack.plus) + "!";
    }
    player.equipment.equipped[cmd.slot] = upgradedStack;
    if (cmd.kind == event::GearUpgradeKind::UPGRADE_LEVEL || cmd.kind == event::GearUpgradeKind::SOCKET_GEM) {
        player = player.recalculateVitals(sim.game.toCore(), sim.items, false, sim.game.definition().gearRules());
    }
    sim.players[cid] = player;
    return {sim.tellPlayer(player, msg, "GOOD"), sim::ev::CharacterUpdated{player}};
}

class GearUpgradeSystemImpl final : public sim::EventCommandHandler, public sim::GameSystem {
public:
    std::string_view key() const noexcept override { return sim::optionalModuleKey(sim::OptionalModule::GEAR_UPGRADES); }

    bool handle(
        sim::WorldSimulation& sim, std::string_view characterId, const event::EventCommand& cmd,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        const auto* ug = std::get_if<event::cmd::UpgradeGear>(&cmd.data);
        if (!ug) return false;
        auto evs = upgradeGear(sim, characterId, *ug);
        out.insert(out.end(), evs.begin(), evs.end());
        return true;
    }
};

} // namespace

std::shared_ptr<sim::SystemObject> makeGearUpgradeSystem() {
    static auto inst = std::make_shared<GearUpgradeSystemImpl>();
    return inst;
}

} // namespace morgana::domain::systems
