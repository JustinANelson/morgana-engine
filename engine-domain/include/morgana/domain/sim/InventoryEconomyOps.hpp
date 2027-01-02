#pragma once

#include "morgana/domain/sim/WorldSimulation.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::domain::sim {

inline constexpr int kMaxTradeQuantity = 999;
inline constexpr size_t kShopBuybackLimit = 10;

// InventoryInteract.cpp
int scaledResourceRespawn(const WorldSimulation& sim, int mapId, int baseTicks);
std::vector<WorldSimulationEvent> playerInteractFacingImpl(WorldSimulation& sim, std::string_view characterId);
void harvestResourceAt(
    WorldSimulation& sim,
    const entity::CharacterState& player,
    spatial::TileCoord coord,
    int resourceId,
    std::vector<WorldSimulationEvent>& out,
    int nodeMapId = -1
);
std::vector<WorldSimulationEvent> pickupGroundItemImpl(WorldSimulation& sim, std::string_view characterId);

// InventoryItems.cpp
std::vector<WorldSimulationEvent> useInventorySlotImpl(WorldSimulation& sim, std::string_view characterId, int slotIndex);
std::vector<WorldSimulationEvent> unequipSlotImpl(WorldSimulation& sim, std::string_view characterId, const item::EquipmentSlot& slot);
std::vector<WorldSimulationEvent> dropInventorySlotImpl(WorldSimulation& sim, std::string_view characterId, int slotIndex, int amount = 1);
std::vector<WorldSimulationEvent> allocateStatPointImpl(WorldSimulation& sim, std::string_view characterId, std::string_view statName);
bool wantsOffHand(const WorldSimulation& sim, const entity::CharacterState& player, const item::ItemDefinition& itemDef);
std::optional<map::TownGateTown> townForGate(const WorldSimulation& sim, const entity::CharacterState& player);

// EconomySystem.cpp
void openShopFor(WorldSimulation& sim, std::string_view characterId, int shopId, std::vector<WorldSimulationEvent>& out);
std::vector<WorldSimulationEvent> shopBuyImpl(WorldSimulation& sim, std::string_view characterId, int shopId, int entryIndex, int quantity = 1);
std::vector<WorldSimulationEvent> shopSellImpl(
    WorldSimulation& sim,
    std::string_view characterId,
    int shopId,
    int inventorySlotIndex = -1,
    int quantity = 1,
    const std::vector<int>& slotIndices = {}
);
std::vector<WorldSimulationEvent> shopBuybackImpl(WorldSimulation& sim, std::string_view characterId, int shopId, int entryIndex);
std::vector<WorldSimulationEvent> sortInventoryImpl(WorldSimulation& sim, std::string_view characterId);
std::vector<WorldSimulationEvent> bankDepositImpl(WorldSimulation& sim, std::string_view characterId, int inventorySlotIndex, int amount = 1);
std::vector<WorldSimulationEvent> bankWithdrawImpl(WorldSimulation& sim, std::string_view characterId, int bankSlotIndex, int amount = 1);
std::vector<WorldSimulationEvent> craftRecipeImpl(WorldSimulation& sim, std::string_view characterId, int recipeId);
std::vector<WorldSimulationEvent> mergeGearImpl(WorldSimulation& sim, std::string_view characterId, int targetSlotIndex, int materialSlotIndex);

} // namespace morgana::domain::sim
