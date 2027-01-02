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

bool isInteractiveNpc(const content::NpcDefinition& def) noexcept {
    using B = content::NpcBehavior;
    return def.behavior == B::SHOPKEEPER || def.behavior == B::BANKER ||
           def.behavior == B::GUILD_BANKER || def.behavior == B::QUEST_GIVER ||
           def.behavior == B::FRIENDLY_ROAM || def.eventId > 0 ||
           def.shopId > 0 || !def.chatGreeting.empty();
}

} // namespace

int scaledResourceRespawn(const WorldSimulation& sim, int mapId, int baseTicks) {
    if (!sim.game.definition().populationScaling.has_value()) return baseTicks;
    const auto& scaling = *sim.game.definition().populationScaling;
    if (!scaling.scaleResources) return baseTicks;
    const int percent = std::max(1, sim.populationPercent(mapId));
    if (percent >= 100) return baseTicks;
    return static_cast<int>(std::min<int64_t>(INT_MAX, (static_cast<int64_t>(baseTicks) * 100LL) / percent));
}

std::vector<WorldSimulationEvent> playerInteractFacingImpl(WorldSimulation& sim, std::string_view characterId) {
    const std::string id(characterId);
    auto pit = sim.players.find(id);
    if (pit == sim.players.end()) return {};
    auto player = pit->second;
    if (!player.isAlive(sim.game.lifeVitalId())) return {};

    const int mapId = player.position.mapId;
    auto mit = sim.maps.find(mapId);
    if (mit == sim.maps.end()) return {};
    const auto& map = mit->second;
    const spatial::TileCoord facingTile = player.position.tileCoord().step(player.position.direction);
    std::vector<WorldSimulationEvent> out;

    std::optional<map::Crossing> ahead;
    if (!map.isInBounds(facingTile) && sim.layout.isPlaced(mapId)) {
        ahead = sim.layout.crossing(map, facingTile.x, facingTile.y);
    }
    const int fMapId = (ahead && ahead->map) ? ahead->map->id : mapId;
    const map::MapDefinition& fMap = (ahead && ahead->map) ? *ahead->map : map;
    const spatial::TileCoord fTile = ahead ? spatial::TileCoord{ahead->tileX, ahead->tileY} : facingTile;

    // 0. Placed world object interaction.
    if (const auto* obj = sim.worldObjectAt(fMapId, fTile.x, fTile.y)) {
        if (auto& fn = simExtensionHooks().interactWorldObject; fn && fn(sim, player, *obj, out)) {
            return out;
        }
    }

    // 1. Facing tile attributes (KeyDoor, ResourceNode, ShopTile, BankTile).
    if (const auto* cell = fMap.getCell(fTile)) {
        for (const auto& attr : cell->attributes()) {
            if (const auto* door = attr.as<map::tile_attr::KeyDoor>()) {
                if (player.inventory.hasItem(door->keyItemId, 1)) {
                    if (door->consumeKey) {
                        if (auto updatedInv = player.inventory.removeByItemId(door->keyItemId, 1)) {
                            player.inventory = std::move(*updatedInv);
                            sim.players[id] = player;
                            out.push_back(ev::CharacterUpdated{player});
                        }
                    }
                    sim.unlockedDoors[fMapId][fTile] = sim.currentTick + std::max(20, door->unlockDurationTicks);
                    out.push_back(ev::FloatingTextEmitted{fMapId, fTile.x, fTile.y, "Unlocked!", "RESOURCE", "#4ADE80", std::nullopt});
                } else {
                    auto iit = sim.items.find(door->keyItemId);
                    const std::string keyName = iit != sim.items.end() ? iit->second.name : ("Key #" + std::to_string(door->keyItemId));
                    out.push_back(ev::ChatEmitted{
                        "SYSTEM", mapId, "system", "System", id,
                        "Locked! Requires " + keyName + ".", false, "#E2E8F0", "WARNING"
                    });
                }
                return out;
            }
            if (const auto* node = attr.as<map::tile_attr::ResourceNode>()) {
                harvestResourceAt(sim, player, fTile, node->resourceId, out, fMapId);
                return out;
            }
            if (const auto* shop = attr.as<map::tile_attr::ShopTile>()) {
                openShopFor(sim, id, shop->shopId, out);
                return out;
            }
            if (attr.as<map::tile_attr::BankTile>()) {
                out.push_back(ev::OpenUiRequested{id, "BANK", 0, content::CraftingStationType::ANYWHERE, 0, "", "", {}});
                return out;
            }
        }
    }

    // 1b. Bare ground interaction.
    bool someoneInFront = false;
    if (auto nit = sim.mapNpcs.find(fMapId); nit != sim.mapNpcs.end()) {
        for (const auto& n : nit->second) {
            if (n.isAlive() && sim.npcOccupiesTile(n, fTile.x, fTile.y)) { someoneInFront = true; break; }
        }
    }
    if (fMap.isInBounds(fTile) && !someoneInFront && sim.worldObjectAt(fMapId, fTile.x, fTile.y) == nullptr &&
        sim.runGroundInteraction(player, fMapId, fTile.x, fTile.y, out)) {
        return out;
    }

    // 2. Facing NPC first, then nearest interactive NPC within 2 tiles (Chebyshev).
    const int px = player.position.tileX;
    const int py = player.position.tileY;
    const auto dir = player.position.direction;
    const int cMapId = sim.contentMapId(mapId);
    const int cfMapId = sim.contentMapId(fMapId);

    bool exactEvent = false;
    for (const auto& [_, evDef] : sim.events) {
        if ((evDef.mapId == cfMapId && evDef.tileX == fTile.x && evDef.tileY == fTile.y) ||
            (evDef.mapId == cMapId && evDef.tileX == px && evDef.tileY == py)) {
            exactEvent = true;
            break;
        }
    }

    const entity::MapNpcInstance* facingNpc = nullptr;
    if (auto nit = sim.mapNpcs.find(fMapId); nit != sim.mapNpcs.end()) {
        for (const auto& n : nit->second) {
            if (!n.isAlive() || !sim.npcOccupiesTile(n, fTile.x, fTile.y)) continue;
            auto dit = sim.npcs.find(n.npcId);
            if (dit != sim.npcs.end() && isInteractiveNpc(dit->second)) {
                facingNpc = &n;
                break;
            }
        }
    }
    if (!facingNpc && !exactEvent) {
        int bestScore = INT_MAX;
        if (auto nit = sim.mapNpcs.find(mapId); nit != sim.mapNpcs.end()) {
            for (const auto& n : nit->second) {
                if (!n.isAlive()) continue;
                const int dx = n.tileX - px;
                const int dy = n.tileY - py;
                if (std::max(std::abs(dx), std::abs(dy)) > 2) continue;
                auto dit = sim.npcs.find(n.npcId);
                if (dit == sim.npcs.end()) continue;
                if (dit->second.behavior == content::NpcBehavior::ATTACK_ON_SIGHT || !isInteractiveNpc(dit->second)) continue;
                const bool inFront =
                    (dir == spatial::Direction::UP && dy < 0) ||
                    (dir == spatial::Direction::DOWN && dy > 0) ||
                    (dir == spatial::Direction::LEFT && dx < 0) ||
                    (dir == spatial::Direction::RIGHT && dx > 0);
                const int score = (dx * dx + dy * dy) * 2 + (inFront ? 0 : 1);
                if (score < bestScore) { bestScore = score; facingNpc = &n; }
            }
        }
    }

    if (facingNpc) {
        const auto npcCopy = *facingNpc;
        auto dit = sim.npcs.find(npcCopy.npcId);
        if (dit != sim.npcs.end()) {
            const auto& npcDef = dit->second;
            advanceQuestProgress(sim, id, event::QuestObjectiveType::TALK_TO_NPC, npcDef.id, 1, out);
            if (auto p2 = sim.players.find(id); p2 != sim.players.end()) player = p2->second;
            if (sim.runNpcTalk(player, npcCopy, npcDef, out)) return out;
            if (auto p2 = sim.players.find(id); p2 != sim.players.end()) player = p2->second;
            if (!npcDef.chatGreeting.empty()) {
                out.push_back(ev::ChatEmitted{
                    "MAP", mapId, npcCopy.instanceId, npcDef.name,
                    std::nullopt, npcDef.chatGreeting, true, "#E2E8F0", std::nullopt
                });
            }
            if (npcDef.behavior == content::NpcBehavior::SHOPKEEPER && npcDef.shopId > 0) {
                openShopFor(sim, id, npcDef.shopId, out);
                return out;
            }
            if (npcDef.behavior == content::NpcBehavior::BANKER) {
                out.push_back(ev::OpenUiRequested{id, "BANK", 0, content::CraftingStationType::ANYWHERE, 0, "", "", {}});
                return out;
            }
            if (npcDef.behavior == content::NpcBehavior::GUILD_BANKER) {
                const bool inGuild = player.guildId.has_value() && sim.guilds.contains(*player.guildId);
                if (!inGuild) out.push_back(warningNotice(player, "The vault keepers serve guild members only."));
                else out.push_back(ev::OpenUiRequested{id, "GUILD_BANK", 0, content::CraftingStationType::ANYWHERE, 0, "", "", {}});
                return out;
            }
            if (npcDef.eventId > 0) {
                if (auto eit = sim.events.find(npcDef.eventId); eit != sim.events.end()) {
                    if (const auto* page = resolveActiveEventPageImpl(sim, player, eit->second)) {
                        executeEventCommandsImpl(sim, player.id, eit->second.id, page->commands, out);
                        return out;
                    }
                }
            }
        }
    }

    // 3. Facing/current tile EventDefinition or nearest ACTION_INTERACT within 2 tiles.
    const event::EventDefinition* mapEvent = nullptr;
    for (const auto& [_, evDef] : sim.events) {
        if ((evDef.mapId == cfMapId && evDef.tileX == fTile.x && evDef.tileY == fTile.y) ||
            (evDef.mapId == cMapId && evDef.tileX == px && evDef.tileY == py)) {
            mapEvent = &evDef;
            break;
        }
    }
    if (!mapEvent) {
        int bestDistSq = INT_MAX;
        for (const auto& [_, evDef] : sim.events) {
            if (evDef.mapId != cMapId) continue;
            const auto* page = resolveActiveEventPageImpl(sim, player, evDef);
            if (!page || page->trigger != event::EventTriggerType::ACTION_INTERACT) continue;
            const int dx = evDef.tileX - px;
            const int dy = evDef.tileY - py;
            if (std::max(std::abs(dx), std::abs(dy)) > 2) continue;
            const int d2 = dx * dx + dy * dy;
            if (d2 < bestDistSq) { bestDistSq = d2; mapEvent = &evDef; }
        }
    }
    if (mapEvent) {
        if (const auto* page = resolveActiveEventPageImpl(sim, player, *mapEvent)) {
            executeEventCommandsImpl(sim, player.id, mapEvent->id, page->commands, out);
        }
    }
    return out;
}

void harvestResourceAt(
    WorldSimulation& sim,
    const entity::CharacterState& player,
    spatial::TileCoord coord,
    int resourceId,
    std::vector<WorldSimulationEvent>& out,
    int nodeMapId
) {
    const int mapId = (nodeMapId >= 0) ? nodeMapId : player.position.mapId;
    auto rit = sim.resources.find(resourceId);
    if (rit == sim.resources.end()) return;
    const auto& resDef = rit->second;
    auto& mapNodeStates = sim.mapResources[mapId];
    auto sit = mapNodeStates.find(coord);
    entity::MapResourceState state;
    if (sit != mapNodeStates.end()) {
        state = sit->second;
    } else {
        state.mapId = mapId;
        state.tileX = coord.x;
        state.tileY = coord.y;
        state.resourceId = resourceId;
        state.currentHealth = resDef.maxHealth;
    }

    if (state.depleted) {
        out.push_back(ev::ChatEmitted{
            "SYSTEM", mapId, "system", "System", player.id,
            resDef.emptyMessage, false, "#E2E8F0", "WARNING"
        });
        return;
    }

    if (resDef.requiredTool != item::ToolType::NONE) {
        bool hasTool = false;
        for (const char* slotName : {"TOOL", "WEAPON"}) {
            if (auto eq = player.equipment.getEquipped(item::EquipmentSlot{slotName})) {
                if (auto iit = sim.items.find(eq->itemId); iit != sim.items.end() && iit->second.toolType == resDef.requiredTool) {
                    hasTool = true;
                    break;
                }
            }
        }
        if (!hasTool) {
            for (const auto& s : player.inventory.slots) {
                if (!s.has_value()) continue;
                if (auto iit = sim.items.find(s->itemId); iit != sim.items.end() && iit->second.toolType == resDef.requiredTool) {
                    hasTool = true;
                    break;
                }
            }
        }
        if (!hasTool) {
            out.push_back(ev::ChatEmitted{
                "SYSTEM", mapId, "system", "System", player.id,
                "You need a " + lowerSpaceName(enumName(resDef.requiredTool)) + " to harvest " + resDef.name + ".",
                false, "#E2E8F0", std::nullopt
            });
            return;
        }
    }

    const auto tuning = sim.game.definition().gameplayTuning();
    const int64_t cooldown = tuning.harvestCooldownTicks;
    auto lit = sim.lastHarvestTick.find(player.id);
    const bool hasLast = lit != sim.lastHarvestTick.end();
    if (hasLast && sim.currentTick - lit->second < cooldown) return;
    const int64_t sweetWindow = tuning.gatherSweetSpotTicks;
    const bool sweetSpot = sweetWindow > 0 && hasLast &&
        (sim.currentTick - lit->second) >= cooldown && (sim.currentTick - lit->second) <= (cooldown + sweetWindow);
    sim.lastHarvestTick[player.id] = sim.currentTick;

    int hitPower = 1;
    if (auto& fn = simExtensionHooks().lifeskillHarvestPower) hitPower = fn(sim, player, resDef);
    if (sweetSpot) hitPower += tuning.gatherSweetSpotPowerBonus;
    const int nextHealth = state.currentHealth - hitPower;
    if (sweetSpot) {
        out.push_back(ev::FloatingTextEmitted{mapId, coord.x, coord.y - 1, "SWEET SPOT!", "RESOURCE", "#FACC15", std::nullopt});
    }
    if (resDef.animationId > 0) {
        out.push_back(ev::AnimationTriggered{mapId, coord.x, coord.y, resDef.animationId, "", "", 0});
    }

    if (nextHealth <= 0) {
        state.currentHealth = 0;
        state.depleted = true;
        state.respawnAtTick = sim.currentTick + std::max(10, scaledResourceRespawn(sim, mapId, resDef.respawnTicks));
        mapNodeStates[coord] = state;
        out.push_back(ev::ResourceNodeChanged{state});

        int bonusPct = 0;
        if (auto& fn = simExtensionHooks().onLifeskillResourceHarvested) {
            bonusPct = fn(sim, player.id, resDef, out);
        }
        auto currentPlayer = sim.players.contains(player.id) ? sim.players.at(player.id) : player;
        auto rewardIt = sim.items.find(resDef.rewardItemId);
        const int baseQty = sim.rng->nextIntInclusive(resDef.minYield, resDef.maxYield);
        const int bonusQty = (bonusPct > 0 && baseQty > 0 && sim.rng->rollBasisPoints(bonusPct * 100)) ? 1 : 0;
        const int yieldQty = baseQty + bonusQty;
        if (rewardIt != sim.items.end() && yieldQty > 0) {
            auto bag = currentPlayer.inventory.addItem(rewardIt->second, yieldQty).updatedInventory;
            for (const auto& bonus : resDef.bonusDrops) {
                auto bit = sim.items.find(bonus.itemId);
                if (bit == sim.items.end()) continue;
                if (!sim.rng->rollBasisPoints(bonus.chanceBasisPoints)) continue;
                const int qty = sim.rng->nextIntInclusive(bonus.minAmount, bonus.maxAmount);
                auto added = bag.addItem(bit->second, qty);
                if (added.overflowAmount > 0) continue;
                bag = std::move(added.updatedInventory);
                out.push_back(ev::FloatingTextEmitted{
                    mapId, coord.x, coord.y - 1,
                    "+" + std::to_string(qty) + " " + bit->second.name + "!", "RESOURCE", "#FACC15", std::nullopt
                });
                advanceQuestProgress(sim, player.id, event::QuestObjectiveType::COLLECT_ITEM, bit->second.id, qty, out);
            }
            currentPlayer.inventory = std::move(bag);
            sim.players[player.id] = currentPlayer;
            out.push_back(ev::FloatingTextEmitted{
                mapId, coord.x, coord.y,
                "+" + std::to_string(yieldQty) + " " + rewardIt->second.name + (bonusQty > 0 ? " (Bonus!)" : ""),
                "RESOURCE", bonusQty > 0 ? "#FACC15" : "#A3E635", std::nullopt
            });
        }
        const int64_t xpAward = sweetSpot
            ? (resDef.xpReward * static_cast<int64_t>(tuning.gatherSweetSpotXpPercent)) / 100LL
            : resDef.xpReward;
        grantXpToCharacter(sim, player.id, xpAward, out);
        advanceQuestProgress(sim, player.id, event::QuestObjectiveType::HARVEST_RESOURCE, resDef.id, 1, out);
        if (rewardIt != sim.items.end() && yieldQty > 0) {
            advanceQuestProgress(sim, player.id, event::QuestObjectiveType::COLLECT_ITEM, rewardIt->second.id, yieldQty, out);
        }
    } else {
        state.currentHealth = nextHealth;
        mapNodeStates[coord] = state;
        out.push_back(ev::ResourceNodeChanged{state});
        out.push_back(ev::FloatingTextEmitted{
            mapId, coord.x, coord.y,
            resDef.swingText + " (" + std::to_string(nextHealth) + "/" + std::to_string(resDef.maxHealth) + ")",
            "RESOURCE", "#A3E635", std::nullopt
        });
    }
}

std::vector<WorldSimulationEvent> pickupGroundItemImpl(WorldSimulation& sim, std::string_view characterId) {
    const std::string id(characterId);
    auto pit = sim.players.find(id);
    if (pit == sim.players.end()) return {};
    auto currentPlayer = pit->second;
    if (!currentPlayer.isAlive(sim.game.lifeVitalId())) return {};

    auto inReach = sim.groundItemsInReach(
        currentPlayer.position.mapId, currentPlayer.position.tileX, currentPlayer.position.tileY,
        sim.game.definition().gameplayTuning().pickupRangeTiles
    );
    inReach.erase(
        std::remove_if(inReach.begin(), inReach.end(), [&](const ReachItem& r) {
            return r.item.ownerCharacterId.has_value() && *r.item.ownerCharacterId != id &&
                   sim.currentTick < r.item.ownerProtectedUntilTick;
        }),
        inReach.end()
    );
    if (inReach.empty()) return {};

    const int ptx = currentPlayer.position.tileX;
    const int pty = currentPlayer.position.tileY;
    std::sort(inReach.begin(), inReach.end(), [&](const ReachItem& a, const ReachItem& b) {
        const int adx = std::abs(a.item.tileX + a.shiftTilesX - ptx);
        const int ady = std::abs(a.item.tileY + a.shiftTilesY - pty);
        const int bdx = std::abs(b.item.tileX + b.shiftTilesX - ptx);
        const int bdy = std::abs(b.item.tileY + b.shiftTilesY - pty);
        const int as = std::max(adx, ady) * 10 + adx + ady;
        const int bs = std::max(bdx, bdy) * 10 + bdx + bdy;
        if (as != bs) return as < bs;
        return a.item.instanceId < b.item.instanceId;
    });

    std::vector<WorldSimulationEvent> out;
    std::set<int> dirtyMaps;
    std::vector<std::pair<int, int>> pickedOrder;
    std::map<int, int> pickedTotals;
    bool hadFullInventory = false;

    for (const auto& reachItem : inReach) {
        const int mapId = reachItem.sourceMapId;
        auto glit = sim.mapGroundItems.find(mapId);
        if (glit == sim.mapGroundItems.end()) continue;
        auto& groundList = glit->second;
        int itemIdx = -1;
        for (size_t i = 0; i < groundList.size(); ++i) {
            if (groundList[i].instanceId == reachItem.item.instanceId) { itemIdx = static_cast<int>(i); break; }
        }
        if (itemIdx < 0) continue;

        auto& groundItem = groundList[static_cast<size_t>(itemIdx)];
        auto iit = sim.items.find(groundItem.stack.itemId);
        if (iit == sim.items.end()) continue;
        auto mut = currentPlayer.inventory.addStack(iit->second, groundItem.stack);
        if (mut.addedAmount <= 0) {
            hadFullInventory = true;
            continue;
        }
        if (mut.overflowAmount <= 0) {
            groundList.erase(groundList.begin() + itemIdx);
        } else {
            groundItem.stack.amount = mut.overflowAmount;
            hadFullInventory = true;
        }
        currentPlayer.inventory = std::move(mut.updatedInventory);
        dirtyMaps.insert(mapId);
        if (!pickedTotals.contains(iit->second.id)) pickedOrder.push_back({iit->second.id, 0});
        pickedTotals[iit->second.id] += mut.addedAmount;
    }

    if (pickedTotals.empty()) {
        return hadFullInventory ? std::vector<WorldSimulationEvent>{sim.tellPlayer(currentPlayer, "Inventory is full.", "WARNING")}
                                : std::vector<WorldSimulationEvent>{};
    }

    sim.players[id] = currentPlayer;
    for (const auto& [itemId, _] : pickedOrder) {
        advanceQuestProgress(sim, id, event::QuestObjectiveType::COLLECT_ITEM, itemId, pickedTotals[itemId], out);
    }
    currentPlayer = sim.players.at(id);
    for (int mapId : dirtyMaps) {
        out.push_back(ev::GroundItemsChanged{mapId, sim.mapGroundItems[mapId]});
    }
    out.push_back(ev::CharacterUpdated{currentPlayer});

    std::string label;
    for (size_t i = 0; i < pickedOrder.size(); ++i) {
        if (i > 0) label += ", ";
        const int itemId = pickedOrder[i].first;
        const int qty = pickedTotals[itemId];
        auto iit = sim.items.find(itemId);
        const std::string name = iit != sim.items.end() ? iit->second.name : ("Item #" + std::to_string(itemId));
        if (qty > 1) label += std::to_string(qty) + " " + name;
        else label += name;
    }
    out.push_back(sim.tellPlayer(currentPlayer, "+" + label, "GOOD"));
    if (hadFullInventory) {
        out.push_back(sim.tellPlayer(currentPlayer, "Inventory is full.", "WARNING"));
    }
    return out;
}

} // namespace morgana::domain::sim
