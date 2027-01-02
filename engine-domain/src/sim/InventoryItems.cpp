#include "morgana/domain/sim/InventoryEconomyOps.hpp"
#include "morgana/domain/sim/CombatOps.hpp"
#include "morgana/domain/sim/EventAdminOps.hpp"

#include <algorithm>
#include <cctype>

namespace morgana::domain::sim {

namespace {

std::string toLowerCopy(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string toUpperCopy(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

bool containsInt(const std::vector<int>& v, int val) noexcept {
    return std::find(v.begin(), v.end(), val) != v.end();
}

} // namespace

bool wantsOffHand(const WorldSimulation& sim, const entity::CharacterState& player, const item::ItemDefinition& itemDef) {
    if (!sim.game.definition().dualWield.has_value()) return false;
    const auto& dw = *sim.game.definition().dualWield;
    if (!dw.allows(player.classId) || !sim.game.definition().hasSlot(item::EquipmentSlot{"SHIELD"}) || !itemDef.canDualWield()) {
        return false;
    }
    auto main = player.equipment.getEquipped(item::EquipmentSlot{"WEAPON"});
    if (!main.has_value()) return false;
    auto mit = sim.items.find(main->itemId);
    return mit != sim.items.end() && mit->second.canDualWield() &&
           !player.equipment.getEquipped(item::EquipmentSlot{"SHIELD"}).has_value();
}

std::optional<map::TownGateTown> townForGate(const WorldSimulation& sim, const entity::CharacterState& player) {
    if (!sim.game.definition().townGate.has_value() || !sim.game.definition().townGate->enabled) return std::nullopt;
    const auto& rules = *sim.game.definition().townGate;
    if (rules.disabledMapIds.contains(player.position.mapId)) return std::nullopt;
    return map::TownGates::nearest(sim.maps, player.position.mapId, rules.towns);
}

std::vector<WorldSimulationEvent> useInventorySlotImpl(WorldSimulation& sim, std::string_view characterId, int slotIndex) {
    const std::string id(characterId);
    auto pit = sim.players.find(id);
    if (pit == sim.players.end()) return {};
    auto player = pit->second;
    if (sim.actionBlocked(id, PlayerActivity::USE_ITEM)) return {};
    auto stackOpt = player.inventory.getSlot(slotIndex);
    if (!stackOpt.has_value()) return {};
    const auto& stack = *stackOpt;
    auto iit = sim.items.find(stack.itemId);
    if (iit == sim.items.end()) return {};
    const auto& itemDef = iit->second;

    const content::SpellDefinition* taughtSpell = nullptr;
    if (itemDef.type == item::ItemType::SPELL_SCROLL && itemDef.teachSpellId > 0) {
        if (auto sit = sim.spells.find(itemDef.teachSpellId); sit != sim.spells.end()) taughtSpell = &sit->second;
    }
    const int requiredLevel = std::max(itemDef.levelReq, taughtSpell ? taughtSpell->levelReq : 1);
    if (player.level < requiredLevel) {
        if (taughtSpell) {
            return {sim.tellPlayer(player, taughtSpell->name + " requires Lv " + std::to_string(requiredLevel) + ".", "WARN")};
        }
        return {};
    }
    if (!itemDef.classReqIds.empty() && !itemDef.classReqIds.contains(player.classId)) return {};
    if (auto ref = sim.itemRefusal(player, itemDef); ref.has_value()) {
        return {sim.tellPlayer(player, *ref, "WARN")};
    }
    if (taughtSpell && !taughtSpell->classReqIds.empty() && !taughtSpell->classReqIds.contains(player.classId)) {
        return {sim.tellPlayer(player, classRestrictionMessage(sim, taughtSpell->name, taughtSpell->classReqIds), "WARN")};
    }
    if (taughtSpell) {
        if (auto ref = sim.spellRefusal(player, *taughtSpell); ref.has_value()) {
            return {sim.tellPlayer(player, *ref, "WARN")};
        }
    }

    std::vector<WorldSimulationEvent> out;

    // Equip if equipment item.
    auto equipSlot = itemDef.equipmentSlotOrNull();
    if (equipSlot.has_value() && equipSlot->id == "WEAPON" && wantsOffHand(sim, player, itemDef)) {
        equipSlot = item::EquipmentSlot{"SHIELD"};
    }
    const item::EquipmentSlot ring2{"RING2"};
    if (equipSlot.has_value() && equipSlot->id == "RING" && itemDef.equipSlot.empty() &&
        sim.game.definition().hasSlot(ring2) &&
        player.equipment.getEquipped(item::EquipmentSlot{"RING"}).has_value() &&
        !player.equipment.getEquipped(ring2).has_value()) {
        equipSlot = ring2;
    }
    if (equipSlot.has_value() && !sim.game.definition().hasSlot(*equipSlot)) {
        return {sim.tellPlayer(player, "This game has no " + toLowerCopy(equipSlot->id) + " slot for " + itemDef.name + ".", "WARN")};
    }
    if (equipSlot.has_value()) {
        if (!itemDef.attributeReq.empty()) {
            const auto eff = player.effectiveAttributes(sim.game.toCore(), sim.items);
            for (const auto& [reqAttr, reqVal] : itemDef.attributeReq) {
                auto eit = eff.find(reqAttr);
                if ((eit != eff.end() ? eit->second : 0) < reqVal) return {};
            }
        }
        const auto prevEquipped = player.equipment.getEquipped(*equipSlot);
        std::optional<item::EquipmentSlot> extraUnequipSlot;
        if (equipSlot->id == "WEAPON" && itemDef.twoHanded && player.equipment.getEquipped(item::EquipmentSlot{"SHIELD"}).has_value()) {
            extraUnequipSlot = item::EquipmentSlot{"SHIELD"};
        } else if (equipSlot->id == "SHIELD") {
            if (auto main = player.equipment.getEquipped(item::EquipmentSlot{"WEAPON"})) {
                if (auto mit = sim.items.find(main->itemId); mit != sim.items.end() && mit->second.twoHanded) {
                    extraUnequipSlot = item::EquipmentSlot{"WEAPON"};
                }
            }
        }
        const auto extraUnequipped = extraUnequipSlot.has_value() ? player.equipment.getEquipped(*extraUnequipSlot) : std::nullopt;
        const int qtyToEquip = (equipSlot->id == "AMMO") ? stack.amount : 1;
        auto removedPair = player.inventory.removeFromSlot(slotIndex, qtyToEquip);
        if (!removedPair.has_value()) return {};
        auto finalInv = std::move(removedPair->first);
        const auto equippedStack = removedPair->second;
        if (prevEquipped.has_value()) {
            if (auto prevIt = sim.items.find(prevEquipped->itemId); prevIt != sim.items.end()) {
                auto res = finalInv.addStack(prevIt->second, *prevEquipped);
                if (res.overflowAmount > 0) return {};
                finalInv = std::move(res.updatedInventory);
            }
        }
        if (extraUnequipped.has_value()) {
            if (auto exIt = sim.items.find(extraUnequipped->itemId); exIt != sim.items.end()) {
                auto res = finalInv.addStack(exIt->second, *extraUnequipped);
                if (res.overflowAmount > 0) return {};
                finalInv = std::move(res.updatedInventory);
            }
        }
        player.inventory = std::move(finalInv);
        if (extraUnequipSlot.has_value()) player.equipment.equipped.erase(*extraUnequipSlot);
        player.equipment.equipped[*equipSlot] = equippedStack;
        player = player.recalculateVitals(sim.game.toCore(), sim.items, false);
        sim.players[id] = player;
        out.push_back(ev::CharacterUpdated{player});
        out.push_back(ev::ItemUsed{id, itemDef.id, slotIndex});
        const std::string itemStr = std::to_string(itemDef.id);
        fireCommonEvents(sim, id, event::CommonEventTrigger::ON_USE_ITEM, out, [itemStr](std::string_view f) { return f == itemStr; });
        return out;
    }

    // Systems and plugins may claim item use (pet whistle, furniture, seeds).
    if (sim.runItemUse(player, slotIndex, itemDef, out)) return out;

    if (itemDef.type == item::ItemType::CONSUMABLE) {
        if (itemDef.expandInventorySlots > 0 || itemDef.expandBankSlots > 0) {
            const int invCap = std::clamp(sim.game.definition().maxInventorySlots, 1, 200);
            const int bankCap = std::clamp(sim.game.definition().maxBankSlots, 1, 200);
            const bool canExpandInv = itemDef.expandInventorySlots > 0 && player.inventory.maxSlots < invCap;
            const bool canExpandBank = itemDef.expandBankSlots > 0 && player.bank.maxSlots < bankCap;
            if (!canExpandInv && !canExpandBank) {
                return {sim.tellPlayer(player, std::string("Your ") + (itemDef.expandBankSlots > 0 ? "vault" : "bag") + " is already at maximum capacity.", "WARNING")};
            }
            auto removedPair = player.inventory.removeFromSlot(slotIndex, 1);
            if (!removedPair.has_value()) return {};
            auto expandedInv = canExpandInv ? removedPair->first.expand(itemDef.expandInventorySlots, invCap) : removedPair->first;
            auto expandedBank = canExpandBank ? player.bank.expand(itemDef.expandBankSlots, bankCap) : player.bank;
            player.inventory = std::move(expandedInv);
            player.bank = std::move(expandedBank);
            sim.players[id] = player;
            out.push_back(ev::CharacterUpdated{player});
            out.push_back(ev::ItemUsed{id, itemDef.id, slotIndex});
            if (canExpandInv) {
                out.push_back(sim.tellPlayer(player, "Bag expanded to " + std::to_string(player.inventory.maxSlots) + " slots!", "INFO"));
            }
            if (canExpandBank) {
                out.push_back(sim.tellPlayer(player, "Vault expanded to " + std::to_string(player.bank.maxSlots) + " slots!", "INFO"));
            }
            return out;
        }
        const int oldMap = player.position.mapId;
        const auto town = itemDef.townGate ? townForGate(sim, player) : std::nullopt;
        if (itemDef.townGate && !town.has_value() && itemDef.restore.empty()) {
            out.push_back(ev::ChatEmitted{
                "SYSTEM", oldMap, "system", "System", id,
                "The portal fizzles: it cannot be used here.", false, "#E2E8F0", "WARNING"
            });
            return out;
        }
        const int warpMapId = town.has_value() ? town->mapId : itemDef.warpMapId;
        const int fromX = player.position.tileX;
        const int fromY = player.position.tileY;
        std::optional<entity::CharacterState> warped;
        if (warpMapId > 0) {
            warped = sim.warpedPlayer(
                player, warpMapId, town.has_value() ? town->x : itemDef.warpX,
                town.has_value() ? town->y : itemDef.warpY, spatial::Direction::DOWN, out
            );
        }
        if (warpMapId > 0 && !warped.has_value() && itemDef.restore.empty()) return out;
        if (itemDef.townGate && warped.has_value() && sim.game.definition().townGate.has_value() &&
            sim.game.definition().townGate->leaveReturnPortal && MapInstances::isInstanceId(oldMap)) {
            const std::string ownerKey = MapInstances::ownerKey(player);
            sim.returnPortals[ownerKey] = ReturnPortal{ownerKey, oldMap, fromX, fromY, sim.currentTick};
            out.push_back(sim.tellPlayer(*warped, "A return portal shimmers open behind you. Use /return in town to step back into the dungeon.", "INFO"));
        }
        auto basePlayer = warped.has_value() ? *warped : player;
        auto removedPair = basePlayer.inventory.removeFromSlot(slotIndex, 1);
        if (!removedPair.has_value()) return {};
        basePlayer.inventory = std::move(removedPair->first);
        for (const auto& [vitalId, gain] : itemDef.restore) {
            if (auto vit = basePlayer.vitals.find(vitalId); vit != basePlayer.vitals.end()) {
                vit->second = vit->second.heal(gain);
            }
        }
        sim.players[id] = basePlayer;
        for (const auto& [vitalId, gain] : itemDef.restore) {
            if (gain > 0) {
                out.push_back(ev::FloatingTextEmitted{
                    basePlayer.position.mapId, basePlayer.position.tileX, basePlayer.position.tileY,
                    "+" + std::to_string(gain) + " " + toUpperCopy(vitalId), "HEAL", "#22C55E", std::nullopt
                });
            }
        }
        if (itemDef.animationId > 0) {
            out.push_back(ev::AnimationTriggered{
                basePlayer.position.mapId, basePlayer.position.tileX, basePlayer.position.tileY,
                itemDef.animationId, "", "", 0
            });
        }
        if (warped.has_value()) {
            out.push_back(ev::PlayerMoved{basePlayer, oldMap, basePlayer.position.mapId});
            fireMapEntryEvents(sim, id, out);
            basePlayer = sim.players.at(id);
        }
        out.push_back(ev::CharacterUpdated{basePlayer});
        out.push_back(ev::ItemUsed{id, itemDef.id, slotIndex});
        const std::string itemStr = std::to_string(itemDef.id);
        fireCommonEvents(sim, id, event::CommonEventTrigger::ON_USE_ITEM, out, [itemStr](std::string_view f) { return f == itemStr; });
        return out;
    }

    if (itemDef.type == item::ItemType::SPELL_SCROLL && itemDef.teachSpellId > 0) {
        auto sit = sim.spells.find(itemDef.teachSpellId);
        const content::SpellDefinition* sp = sit != sim.spells.end() ? &sit->second : nullptr;
        if (!containsInt(player.knownSpellIds, itemDef.teachSpellId)) {
            auto removedPair = player.inventory.removeFromSlot(slotIndex, 1);
            if (!removedPair.has_value()) return {};
            player.inventory = std::move(removedPair->first);
            player.knownSpellIds.push_back(itemDef.teachSpellId);
            sim.players[id] = player;
            out.push_back(ev::CharacterUpdated{player});
            out.push_back(ev::ItemUsed{id, itemDef.id, slotIndex});
            const std::string itemStr = std::to_string(itemDef.id);
            fireCommonEvents(sim, id, event::CommonEventTrigger::ON_USE_ITEM, out, [itemStr](std::string_view f) { return f == itemStr; });
            if (sp) out.push_back(sim.tellPlayer(player, "Learned " + sp->name + "!", "GOOD"));
        } else if (sp) {
            out.push_back(sim.tellPlayer(player, "You already know " + sp->name + ".", "INFO"));
        }
        return out;
    }

    return out;
}

std::vector<WorldSimulationEvent> unequipSlotImpl(WorldSimulation& sim, std::string_view characterId, const item::EquipmentSlot& slot) {
    const std::string id(characterId);
    auto pit = sim.players.find(id);
    if (pit == sim.players.end()) return {};
    auto player = pit->second;
    auto eq = player.equipment.getEquipped(slot);
    if (!eq.has_value()) return {};
    auto iit = sim.items.find(eq->itemId);
    if (iit == sim.items.end()) return {};
    auto mut = player.inventory.addStack(iit->second, *eq);
    if (mut.overflowAmount > 0) return {};
    player.inventory = std::move(mut.updatedInventory);
    player.equipment.equipped.erase(slot);
    player = player.recalculateVitals(sim.game.toCore(), sim.items, false);
    sim.players[id] = player;
    return {ev::CharacterUpdated{player}};
}

std::vector<WorldSimulationEvent> dropInventorySlotImpl(WorldSimulation& sim, std::string_view characterId, int slotIndex, int amount) {
    const std::string id(characterId);
    auto pit = sim.players.find(id);
    if (pit == sim.players.end()) return {};
    auto player = pit->second;
    auto stackOpt = player.inventory.getSlot(slotIndex);
    if (!stackOpt.has_value()) return {};
    auto iit = sim.items.find(stackOpt->itemId);
    if (iit == sim.items.end() || iit->second.boundOnPickup) return {};
    const int actualAmount = std::clamp(amount, 1, stackOpt->amount);
    auto removedPair = player.inventory.removeFromSlot(slotIndex, actualAmount);
    if (!removedPair.has_value()) return {};
    player.inventory = std::move(removedPair->first);
    sim.players[id] = player;

    const int mapId = player.position.mapId;
    auto& groundList = sim.mapGroundItems[mapId];
    entity::MapGroundItem drop;
    drop.instanceId = sim.nextId("drop");
    drop.mapId = mapId;
    drop.tileX = player.position.tileX;
    drop.tileY = player.position.tileY;
    drop.stack = removedPair->second;
    drop.despawnAtTick = sim.currentTick + sim.game.definition().combat.groundItemDespawnTicks;
    groundList.push_back(std::move(drop));
    return {ev::CharacterUpdated{player}, ev::GroundItemsChanged{mapId, groundList}};
}

std::vector<WorldSimulationEvent> allocateStatPointImpl(WorldSimulation& sim, std::string_view characterId, std::string_view statName) {
    const std::string id(characterId);
    auto pit = sim.players.find(id);
    if (pit == sim.players.end() || pit->second.unspentStatPoints <= 0) return {};
    auto player = pit->second;
    const std::string attrId = toLowerCopy(statName);
    const game::FullAttributeDefinition* attrDef = nullptr;
    for (const auto& a : sim.game.definition().attributes) {
        if (a.id == attrId && a.allocatable) { attrDef = &a; break; }
    }
    if (!attrDef) return {};
    const int curVal = player.attributes.contains(attrId) ? player.attributes.at(attrId) : attrDef->base;
    player.attributes[attrId] = curVal + 1;
    player.unspentStatPoints -= 1;
    player = player.recalculateVitals(sim.game.toCore(), sim.items, false);
    sim.players[id] = player;
    return {ev::CharacterUpdated{player}};
}

} // namespace morgana::domain::sim
