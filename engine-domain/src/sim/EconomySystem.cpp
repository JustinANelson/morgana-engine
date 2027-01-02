#include "morgana/domain/sim/InventoryEconomyOps.hpp"
#include "morgana/domain/sim/CombatOps.hpp"
#include "morgana/domain/sim/EventAdminOps.hpp"
#include "morgana/domain/sim/SimExtensionHooks.hpp"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cstdlib>

namespace morgana::domain::sim {

namespace {

std::string lowerSpaceName(std::string s) {
    for (char& c : s) {
        if (c == '_') c = ' ';
        else c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

template <typename E>
std::string enumName(E value) {
    for (const auto& e : schema::EnumTraits<E>::entries()) {
        if (e.value == value) return e.name;
    }
    return {};
}

WorldSimulationEvent recordBuybacks(
    WorldSimulation& sim, const std::string& characterId, int shopId, const std::vector<ShopBuybackEntry>& sold
) {
    std::vector<ShopBuybackEntry> combined;
    if (auto it = sim.shopBuybacks.find(characterId); it != sim.shopBuybacks.end() && it->second.shopId == shopId) {
        combined = it->second.entries;
    }
    combined.insert(combined.end(), sold.begin(), sold.end());
    if (combined.size() > kShopBuybackLimit) {
        combined.erase(combined.begin(), combined.begin() + static_cast<ptrdiff_t>(combined.size() - kShopBuybackLimit));
    }
    sim.shopBuybacks[characterId] = ShopBuybackList{shopId, combined};
    return ev::ShopBuybackChanged{characterId, shopId, std::move(combined)};
}

std::optional<std::string> shopRefusal(const WorldSimulation& sim, const entity::CharacterState& player, int shopId) {
    auto it = sim.shopSessions.find(player.id);
    if (it == sim.shopSessions.end() || it->second.shopId != shopId) return "Open the shop first.";
    const auto& s = it->second;
    const auto& p = player.position;
    if (s.mapId != p.mapId ||
        std::max(std::abs(s.tileX - p.tileX), std::abs(s.tileY - p.tileY)) > sim.game.definition().gameplayTuning().shopRangeTiles) {
        return "You are too far from the shop.";
    }
    return std::nullopt;
}

} // namespace

void openShopFor(WorldSimulation& sim, std::string_view characterId, int shopId, std::vector<WorldSimulationEvent>& out) {
    const std::string id(characterId);
    auto pit = sim.players.find(id);
    if (pit != sim.players.end()) {
        sim.shopSessions[id] = ShopSession{shopId, pit->second.position.mapId, pit->second.position.tileX, pit->second.position.tileY};
    }
    out.push_back(ev::OpenUiRequested{id, "SHOP", shopId, content::CraftingStationType::ANYWHERE, 0, "", "", {}});
    if (pit != sim.players.end()) {
        auto bit = sim.shopBuybacks.find(id);
        if (bit != sim.shopBuybacks.end() && bit->second.shopId != shopId) sim.shopBuybacks.erase(bit);
        std::vector<ShopBuybackEntry> cur;
        if (auto bit2 = sim.shopBuybacks.find(id); bit2 != sim.shopBuybacks.end()) cur = bit2->second.entries;
        out.push_back(ev::ShopBuybackChanged{id, shopId, std::move(cur)});
    }
}

std::vector<WorldSimulationEvent> shopBuyImpl(
    WorldSimulation& sim, std::string_view characterId, int shopId, int entryIndex, int quantity
) {
    if (quantity <= 0) return {};
    const std::string id(characterId);
    auto pit = sim.players.find(id);
    auto sit = sim.shops.find(shopId);
    if (pit == sim.players.end() || sit == sim.shops.end()) return {};
    auto player = pit->second;
    const auto& shop = sit->second;
    if (auto ref = shopRefusal(sim, player, shopId); ref.has_value()) {
        return {sim.tellPlayer(player, *ref, "WARNING")};
    }
    if (entryIndex < 0 || static_cast<size_t>(entryIndex) >= shop.entries.size()) return {};
    const auto& entry = shop.entries[static_cast<size_t>(entryIndex)];
    auto iit = sim.items.find(entry.itemId);
    if (iit == sim.items.end()) return {};
    const auto& itemDef = iit->second;
    const int count = std::min(quantity, kMaxTradeQuantity);

    const int unitPrice = entry.priceOverride > 0
        ? entry.priceOverride
        : std::max(1, (itemDef.price * shop.buyRatePercent) / 100);
    const int totalCost = unitPrice * count;
    const int currencyId = entry.currencyItemId > 0 ? entry.currencyItemId : shop.currencyItemId;
    auto cit = sim.items.find(currencyId);
    const std::string currencyName = cit != sim.items.end() ? cit->second.name : "gold";

    auto afterPay = player.inventory.removeByItemId(currencyId, totalCost);
    if (!afterPay.has_value()) {
        return {sim.tellPlayer(player, "You need " + std::to_string(totalCost) + " " + currencyName + " for that.", "WARNING")};
    }
    auto addRes = afterPay->addItem(itemDef, entry.amount * count);
    if (addRes.overflowAmount > 0) {
        return {sim.tellPlayer(player, "Your bag is too full for that. Sell or drop something first.", "WARNING")};
    }
    player.inventory = std::move(addRes.updatedInventory);
    sim.players[id] = player;
    const int bought = entry.amount * count;
    const std::string qtyPrefix = bought > 1 ? (std::to_string(bought) + " x ") : "";
    return {
        ev::CharacterUpdated{player},
        sim.tellPlayer(player, "Bought " + qtyPrefix + itemDef.name + " for " + std::to_string(totalCost) + " " + currencyName + ".", "GOOD")
    };
}

std::vector<WorldSimulationEvent> shopSellImpl(
    WorldSimulation& sim, std::string_view characterId, int shopId,
    int inventorySlotIndex, int quantity, const std::vector<int>& slotIndices
) {
    const std::string id(characterId);
    auto pit = sim.players.find(id);
    auto sit = sim.shops.find(shopId);
    if (pit == sim.players.end() || sit == sim.shops.end()) return {};
    auto player = pit->second;
    const auto& shop = sit->second;
    if (auto ref = shopRefusal(sim, player, shopId); ref.has_value()) {
        return {sim.tellPlayer(player, *ref, "WARNING")};
    }
    auto cit = sim.items.find(shop.currencyItemId);
    if (cit == sim.items.end()) return {};
    const auto& currencyDef = cit->second;
    const item::LootRules* lootPtr = sim.game.definition().loot.has_value() ? &(*sim.game.definition().loot) : nullptr;

    if (!slotIndices.empty()) {
        auto workingInv = player.inventory;
        int totalPayout = 0;
        int totalItems = 0;
        int soldStacks = 0;
        std::string lastSoldName;
        std::vector<ShopBuybackEntry> soldEntries;
        std::set<int> seen;
        for (int slotIdx : slotIndices) {
            if (!seen.insert(slotIdx).second) continue;
            auto stackOpt = workingInv.getSlot(slotIdx);
            if (!stackOpt.has_value()) continue;
            auto iit = sim.items.find(stackOpt->itemId);
            if (iit == sim.items.end()) continue;
            if (iit->second.boundOnPickup || iit->second.id == shop.currencyItemId) continue;
            const int sellQty = std::clamp(stackOpt->amount, 1, kMaxTradeQuantity);
            const item::ItemRolls* rollsPtr = stackOpt->rolls.has_value() ? &(*stackOpt->rolls) : nullptr;
            const int unitValue = std::max(1, (item::ItemRollText::price(iit->second.price, rollsPtr, lootPtr, stackOpt->plus) * shop.sellRatePercent) / 100);
            auto rem = workingInv.removeFromSlot(slotIdx, sellQty);
            if (!rem.has_value()) continue;
            workingInv = std::move(rem->first);
            soldEntries.push_back(ShopBuybackEntry{rem->second, unitValue * sellQty});
            totalPayout = static_cast<int>(std::min<int64_t>(INT_MAX, static_cast<int64_t>(totalPayout) + static_cast<int64_t>(unitValue) * sellQty));
            totalItems += sellQty;
            ++soldStacks;
            lastSoldName = iit->second.name;
        }
        if (soldStacks == 0) return {};
        auto pay = workingInv.addItem(currencyDef, totalPayout);
        if (pay.overflowAmount > 0) {
            return {sim.tellPlayer(player, "Your bag has no room for the " + currencyDef.name + ". Free a slot first.", "WARNING")};
        }
        player.inventory = std::move(pay.updatedInventory);
        sim.players[id] = player;
        const std::string msg = soldStacks == 1
            ? ("Sold " + (totalItems > 1 ? std::to_string(totalItems) + " x " : "") + lastSoldName + " for " + std::to_string(totalPayout) + " " + currencyDef.name + ".")
            : ("Sold " + std::to_string(totalItems) + " items for " + std::to_string(totalPayout) + " " + currencyDef.name + ".");
        return {ev::CharacterUpdated{player}, sim.tellPlayer(player, msg, "GOOD"), recordBuybacks(sim, id, shopId, soldEntries)};
    }

    if (quantity <= 0) return {};
    auto stackOpt = player.inventory.getSlot(inventorySlotIndex);
    if (!stackOpt.has_value()) return {};
    auto iit = sim.items.find(stackOpt->itemId);
    if (iit == sim.items.end()) return {};
    const auto& itemDef = iit->second;
    if (itemDef.boundOnPickup) {
        return {sim.tellPlayer(player, itemDef.name + " is bound to you and cannot be sold.", "WARNING")};
    }
    if (itemDef.id == shop.currencyItemId) return {};
    const int sellQty = std::clamp(quantity, 1, std::min(stackOpt->amount, kMaxTradeQuantity));
    const item::ItemRolls* rollsPtr = stackOpt->rolls.has_value() ? &(*stackOpt->rolls) : nullptr;
    const int unitValue = std::max(1, (item::ItemRollText::price(itemDef.price, rollsPtr, lootPtr, stackOpt->plus) * shop.sellRatePercent) / 100);
    const int totalPayout = unitValue * sellQty;
    auto rem = player.inventory.removeFromSlot(inventorySlotIndex, sellQty);
    if (!rem.has_value()) return {};
    auto pay = rem->first.addItem(currencyDef, totalPayout);
    if (pay.overflowAmount > 0) {
        return {sim.tellPlayer(player, "Your bag has no room for the " + currencyDef.name + ". Free a slot first.", "WARNING")};
    }
    player.inventory = std::move(pay.updatedInventory);
    sim.players[id] = player;
    const std::string qtyPrefix = sellQty > 1 ? (std::to_string(sellQty) + " x ") : "";
    return {
        ev::CharacterUpdated{player},
        sim.tellPlayer(player, "Sold " + qtyPrefix + itemDef.name + " for " + std::to_string(totalPayout) + " " + currencyDef.name + ".", "GOOD"),
        recordBuybacks(sim, id, shopId, {ShopBuybackEntry{rem->second, totalPayout}})
    };
}

std::vector<WorldSimulationEvent> shopBuybackImpl(WorldSimulation& sim, std::string_view characterId, int shopId, int entryIndex) {
    const std::string id(characterId);
    auto pit = sim.players.find(id);
    auto sit = sim.shops.find(shopId);
    if (pit == sim.players.end() || sit == sim.shops.end()) return {};
    auto player = pit->second;
    const auto& shop = sit->second;
    if (auto ref = shopRefusal(sim, player, shopId); ref.has_value()) {
        return {sim.tellPlayer(player, *ref, "WARNING")};
    }
    auto bit = sim.shopBuybacks.find(id);
    if (bit == sim.shopBuybacks.end() || bit->second.shopId != shopId) return {};
    auto& entries = bit->second.entries;
    if (entryIndex < 0 || static_cast<size_t>(entryIndex) >= entries.size()) return {};
    const auto entry = entries[static_cast<size_t>(entryIndex)];
    auto iit = sim.items.find(entry.stack.itemId);
    if (iit == sim.items.end()) return {};
    const auto& itemDef = iit->second;
    auto cit = sim.items.find(shop.currencyItemId);
    const std::string currencyName = cit != sim.items.end() ? cit->second.name : "gold";

    auto afterPay = player.inventory.removeByItemId(shop.currencyItemId, entry.price);
    if (!afterPay.has_value()) {
        return {sim.tellPlayer(player, "You need " + std::to_string(entry.price) + " " + currencyName + " to buy that back.", "WARNING")};
    }
    auto added = afterPay->addStack(itemDef, entry.stack);
    if (added.overflowAmount > 0) {
        return {sim.tellPlayer(player, "Your bag is too full for that. Sell or drop something first.", "WARNING")};
    }
    player.inventory = std::move(added.updatedInventory);
    sim.players[id] = player;
    entries.erase(entries.begin() + entryIndex);
    const std::string qtyPrefix = entry.stack.amount > 1 ? (std::to_string(entry.stack.amount) + " x ") : "";
    return {
        ev::CharacterUpdated{player},
        sim.tellPlayer(player, "Bought back " + qtyPrefix + itemDef.name + " for " + std::to_string(entry.price) + " " + currencyName + ".", "GOOD"),
        ev::ShopBuybackChanged{id, shopId, entries}
    };
}

std::vector<WorldSimulationEvent> sortInventoryImpl(WorldSimulation& sim, std::string_view characterId) {
    const std::string id(characterId);
    auto pit = sim.players.find(id);
    if (pit == sim.players.end()) return {};
    auto sorted = pit->second.inventory.sorted(sim.items);
    if (sorted == pit->second.inventory) return {};
    pit->second.inventory = std::move(sorted);
    return {ev::CharacterUpdated{pit->second}};
}

std::vector<WorldSimulationEvent> bankDepositImpl(WorldSimulation& sim, std::string_view characterId, int inventorySlotIndex, int amount) {
    const std::string id(characterId);
    auto pit = sim.players.find(id);
    if (pit == sim.players.end()) return {};
    auto player = pit->second;
    auto stackOpt = player.inventory.getSlot(inventorySlotIndex);
    if (!stackOpt.has_value()) return {};
    auto iit = sim.items.find(stackOpt->itemId);
    if (iit == sim.items.end()) return {};
    const int transferQty = std::clamp(amount, 1, stackOpt->amount);
    auto rem = player.inventory.removeFromSlot(inventorySlotIndex, transferQty);
    if (!rem.has_value()) return {};
    auto bankRes = player.bank.addStack(iit->second, rem->second);
    if (bankRes.overflowAmount > 0) return {};
    player.inventory = std::move(rem->first);
    player.bank = std::move(bankRes.updatedInventory);
    sim.players[id] = player;
    return {ev::CharacterUpdated{player}};
}

std::vector<WorldSimulationEvent> bankWithdrawImpl(WorldSimulation& sim, std::string_view characterId, int bankSlotIndex, int amount) {
    const std::string id(characterId);
    auto pit = sim.players.find(id);
    if (pit == sim.players.end()) return {};
    auto player = pit->second;
    auto stackOpt = player.bank.getSlot(bankSlotIndex);
    if (!stackOpt.has_value()) return {};
    auto iit = sim.items.find(stackOpt->itemId);
    if (iit == sim.items.end()) return {};
    const int transferQty = std::clamp(amount, 1, stackOpt->amount);
    auto rem = player.bank.removeFromSlot(bankSlotIndex, transferQty);
    if (!rem.has_value()) return {};
    auto invRes = player.inventory.addStack(iit->second, rem->second);
    if (invRes.overflowAmount > 0) return {};
    player.bank = std::move(rem->first);
    player.inventory = std::move(invRes.updatedInventory);
    sim.players[id] = player;
    return {ev::CharacterUpdated{player}};
}

std::vector<WorldSimulationEvent> craftRecipeImpl(WorldSimulation& sim, std::string_view characterId, int recipeId) {
    const std::string id(characterId);
    auto pit = sim.players.find(id);
    auto rit = sim.recipes.find(recipeId);
    if (pit == sim.players.end() || rit == sim.recipes.end()) return {};
    auto player = pit->second;
    const auto& recipe = rit->second;
    if (player.level < recipe.levelReq) return {};
    if (auto& fn = simExtensionHooks().checkLifeskillRecipeRequirement) {
        if (auto ref = fn(sim, player, recipe); ref.has_value()) {
            return {sim.tellPlayer(player, *ref, "WARNING")};
        }
    }
    if (recipe.stationType != content::CraftingStationType::ANYWHERE) {
        auto ait = sim.craftingAnchors.find(id);
        const bool atStation = ait != sim.craftingAnchors.end() &&
            ait->second.stationType == recipe.stationType &&
            ait->second.mapId == player.position.mapId &&
            ait->second.tileX == player.position.tileX &&
            ait->second.tileY == player.position.tileY;
        if (!atStation) {
            return {ev::ChatEmitted{
                "SYSTEM", player.position.mapId, "system", "System", id,
                "You need to be at a " + lowerSpaceName(enumName(recipe.stationType)) + " to craft " + recipe.name + ".",
                false, "#E2E8F0", "WARNING"
            }};
        }
    }
    auto oit = sim.items.find(recipe.outputItemId);
    if (oit == sim.items.end()) return {};
    const auto& outputDef = oit->second;

    auto workingInv = player.inventory;
    for (const auto& ing : recipe.ingredients) {
        auto next = workingInv.removeByItemId(ing.itemId, ing.amount);
        if (!next.has_value()) return {};
        workingInv = std::move(*next);
    }
    auto addRes = workingInv.addItem(outputDef, recipe.outputAmount);
    if (addRes.overflowAmount > 0) return {};

    std::vector<WorldSimulationEvent> out;
    player.inventory = std::move(addRes.updatedInventory);
    sim.players[id] = player;
    int bonusPct = 0;
    if (auto& fn = simExtensionHooks().onLifeskillRecipeCrafted) {
        bonusPct = fn(sim, id, recipe, out);
    }
    if (recipe.bonusEligible && bonusPct > 0 && sim.rng->rollBasisPoints(bonusPct * 100)) {
        auto latest = sim.players.at(id);
        if (outputDef.isEffectivelyStackable()) {
            auto bonusAdd = latest.inventory.addItem(outputDef, 1);
            if (bonusAdd.overflowAmount == 0) {
                latest.inventory = std::move(bonusAdd.updatedInventory);
                sim.players[id] = latest;
                out.push_back(ev::CharacterUpdated{latest});
                out.push_back(ev::FloatingTextEmitted{
                    latest.position.mapId, latest.position.tileX, latest.position.tileY,
                    "+1 Bonus " + outputDef.name + "!", "RESOURCE", "#FACC15", std::nullopt
                });
            }
        } else if (!recipe.ingredients.empty()) {
            if (auto rdefIt = sim.items.find(recipe.ingredients.front().itemId); rdefIt != sim.items.end()) {
                auto refundAdd = latest.inventory.addItem(rdefIt->second, 1);
                if (refundAdd.overflowAmount == 0) {
                    latest.inventory = std::move(refundAdd.updatedInventory);
                    sim.players[id] = latest;
                    out.push_back(ev::CharacterUpdated{latest});
                    out.push_back(ev::FloatingTextEmitted{
                        latest.position.mapId, latest.position.tileX, latest.position.tileY,
                        "Saved 1 " + rdefIt->second.name + "!", "RESOURCE", "#FACC15", std::nullopt
                    });
                }
            }
        }
    }
    grantXpToCharacter(sim, id, recipe.xpReward, out);
    advanceQuestProgress(sim, id, event::QuestObjectiveType::CRAFT_RECIPE, recipe.id, 1, out);
    return out;
}

std::vector<WorldSimulationEvent> mergeGearImpl(
    WorldSimulation& sim, std::string_view characterId, int targetSlotIndex, int materialSlotIndex
) {
    const std::string id(characterId);
    auto pit = sim.players.find(id);
    if (pit == sim.players.end()) return {};
    auto player = pit->second;
    if (!player.isAlive(sim.game.lifeVitalId()) || targetSlotIndex == materialSlotIndex) return {};

    auto targetOpt = player.inventory.getSlot(targetSlotIndex);
    auto matOpt = player.inventory.getSlot(materialSlotIndex);
    if (!targetOpt.has_value() || !matOpt.has_value()) return {};
    auto tit = sim.items.find(targetOpt->itemId);
    auto mit = sim.items.find(matOpt->itemId);
    if (tit == sim.items.end() || mit == sim.items.end()) return {};
    const auto& targetDef = tit->second;
    const auto& matDef = mit->second;
    const auto targetSlot = targetDef.equipmentSlotOrNull();
    const auto matSlot = matDef.equipmentSlotOrNull();
    const item::LootRules* lootPtr = sim.game.definition().loot.has_value() ? &(*sim.game.definition().loot) : nullptr;
    auto warn = [&](std::string msg) -> std::vector<WorldSimulationEvent> {
        return {sim.tellPlayer(player, std::move(msg), "WARNING")};
    };

    const auto& gu = sim.game.definition().gearUpgrade;
    if (gu.has_value() && gu->composition.has_value() && gu->composition->enabled) {
        const auto& comp = *gu->composition;
        if (!targetSlot.has_value() || targetSlot->id == "AMMO" || targetDef.isEffectivelyStackable()) {
            return warn("Only equippable gear can be composed.");
        }
        const int effectiveMaxPlus = std::clamp(comp.maxPlus, 1, item::ItemStack::kMaxPlus);
        if (targetOpt->plus >= effectiveMaxPlus) {
            return warn(targetDef.name + " is already at maximum +" + std::to_string(effectiveMaxPlus) + ".");
        }
        auto stIt = comp.stonePointsByItemId.find(matOpt->itemId);
        const bool isStone = stIt != comp.stonePointsByItemId.end();
        if (!isStone) {
            if (!matSlot.has_value() || matSlot->id == "AMMO" || matDef.isEffectivelyStackable()) {
                return warn("Use same-slot gear or a Composition Stone.");
            }
            if (*targetSlot != *matSlot) return warn("You can only compose gear of the same slot.");
        }
        const int fodderPts = (!comp.fodderPointsByPlus.empty())
            ? (static_cast<size_t>(matOpt->plus) < comp.fodderPointsByPlus.size()
                ? comp.fodderPointsByPlus[static_cast<size_t>(matOpt->plus)]
                : comp.fodderPointsByPlus.back())
            : 10;
        const int gained = isStone ? stIt->second : fodderPts;
        if (gained <= 0) return warn(matDef.name + " grants no composition points.");

        auto neededFor = [&](int p) {
            if (comp.pointsForNextPlus.empty()) return 5000;
            const int v = (p >= 0 && static_cast<size_t>(p) < comp.pointsForNextPlus.size())
                ? comp.pointsForNextPlus[static_cast<size_t>(p)]
                : comp.pointsForNextPlus.back();
            return std::max(1, v);
        };
        int newPlus = targetOpt->plus;
        int newPts = targetOpt->compositionPoints + gained;
        while (newPlus < effectiveMaxPlus) {
            const int need = neededFor(newPlus);
            if (newPts < need) break;
            newPts -= need;
            ++newPlus;
        }
        if (newPlus >= effectiveMaxPlus) newPts = 0;

        auto upgraded = *targetOpt;
        upgraded.plus = newPlus;
        upgraded.compositionPoints = newPts;
        player.inventory.slots[static_cast<size_t>(targetSlotIndex)] = upgraded;
        if (isStone && matOpt->amount > 1) {
            auto nextMat = *matOpt;
            nextMat.amount -= 1;
            player.inventory.slots[static_cast<size_t>(materialSlotIndex)] = nextMat;
        } else {
            player.inventory.slots[static_cast<size_t>(materialSlotIndex)] = std::nullopt;
        }
        sim.players[id] = player;
        const item::ItemRolls* rPtr = upgraded.rolls.has_value() ? &(*upgraded.rolls) : nullptr;
        const std::string upgradedName = item::ItemRollText::displayName(targetDef, rPtr, lootPtr, upgraded.plus);
        const std::string msg = newPlus >= effectiveMaxPlus
            ? (upgradedName + " reached maximum +" + std::to_string(effectiveMaxPlus) + "!")
            : (upgradedName + " (+" + std::to_string(gained) + " pts: " + std::to_string(newPts) + "/" +
               std::to_string(neededFor(newPlus)) + " toward +" + std::to_string(newPlus + 1) + ")");
        return {ev::CharacterUpdated{player}, sim.tellPlayer(player, msg, "GOOD")};
    }

    if (gu.has_value() && gu->enhancement.has_value()) {
        return warn("Gear is enhanced with materials at the Gear Master, not merged.");
    }
    if (!targetSlot.has_value() || targetSlot->id == "AMMO" || targetDef.isEffectivelyStackable() ||
        !matSlot.has_value() || matSlot->id == "AMMO" || matDef.isEffectivelyStackable()) {
        return warn("Only equippable gear can be merged.");
    }
    if (*targetSlot != *matSlot) return warn("You can only merge gear of the same slot.");
    if (targetOpt->plus >= item::ItemStack::kMaxPlus) {
        return warn(targetDef.name + " is already at maximum +" + std::to_string(item::ItemStack::kMaxPlus) + ".");
    }
    if (matOpt->plus < targetOpt->plus) {
        const std::string slotLabel = lowerSpaceName(targetSlot->id);
        return warn("Need a +" + std::to_string(targetOpt->plus) + " or higher " + slotLabel +
                    " to upgrade +" + std::to_string(targetOpt->plus) + " gear.");
    }
    auto upgraded = *targetOpt;
    upgraded.plus += 1;
    player.inventory.slots[static_cast<size_t>(targetSlotIndex)] = upgraded;
    player.inventory.slots[static_cast<size_t>(materialSlotIndex)] = std::nullopt;
    sim.players[id] = player;
    const item::ItemRolls* rPtr = upgraded.rolls.has_value() ? &(*upgraded.rolls) : nullptr;
    const std::string upgradedName = item::ItemRollText::displayName(targetDef, rPtr, lootPtr, upgraded.plus);
    return {ev::CharacterUpdated{player}, sim.tellPlayer(player, "Merged " + matDef.name + " into " + upgradedName + "!", "GOOD")};
}

} // namespace morgana::domain::sim
