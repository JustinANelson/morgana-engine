#pragma once

#include "morgana/domain/script/ScriptVillagers.hpp"
#include "morgana/domain/sim/SystemSeams.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"

#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace morgana::domain::systems {

// Slice 9A: Combat, progression & encounter systems (13 files / 14 objects)
std::shared_ptr<sim::SystemObject> makeRebirthSystem();
std::shared_ptr<sim::SystemObject> makePromotionSystem();
std::shared_ptr<sim::SystemObject> makeArenaSystem();
std::shared_ptr<sim::SystemObject> makeThreatSystem();
std::shared_ptr<sim::SystemObject> makeBossEncounterSystem();
std::shared_ptr<sim::SystemObject> makeBountySystem();
std::shared_ptr<sim::SystemObject> makeBoonSystem();
std::shared_ptr<sim::SystemObject> makeSkillTreeSystem();
std::shared_ptr<sim::SystemObject> makeCombatStanceSystem();
std::shared_ptr<sim::SystemObject> makeCompanionSystem();
std::shared_ptr<sim::SystemObject> makeDurabilitySystem();
std::shared_ptr<sim::SystemObject> makeGearUpgradeSystem();
std::shared_ptr<sim::SystemObject> makeGrappleSystem();
std::shared_ptr<sim::SystemObject> makeRespecSystem();

void clearRunOnlyBoons(sim::WorldSimulation& sim, std::string_view characterId, std::vector<sim::WorldSimulationEvent>& out);
void bountyOnPlayerKilled(sim::WorldSimulation& sim, std::string_view killerId, const entity::CharacterState& victim, std::vector<sim::WorldSimulationEvent>& out);
std::vector<sim::WorldSimulationEvent> grappleCharacter(sim::WorldSimulation& sim, std::string_view characterId, int maxRange = 6);

// Slice 9B: World, guild, social & villager systems (12 files)
std::shared_ptr<sim::SystemObject> makeFarmingSystem();
std::shared_ptr<sim::SystemObject> makeGuildDonationSystem();
std::shared_ptr<sim::SystemObject> makeGuildWarSystem();
std::shared_ptr<sim::SystemObject> makeHousingSystem();
std::shared_ptr<sim::SystemObject> makeNpcScheduleSystem();
std::shared_ptr<sim::SystemObject> makePetSystem();
std::shared_ptr<sim::SystemObject> makeRelationshipSystem();
std::shared_ptr<sim::SystemObject> makeStallSystem();
std::shared_ptr<sim::SystemObject> makeTerritorySystem();
std::shared_ptr<sim::SystemObject> makeWorldFlagSystem();

std::vector<sim::WorldSimulationEvent> guildBankDepositImpl(sim::WorldSimulation& sim, std::string_view characterId, int inventorySlotIndex, int amount, int tab = -1);
std::vector<sim::WorldSimulationEvent> guildBankWithdrawImpl(sim::WorldSimulation& sim, std::string_view characterId, int bankSlotIndex, int amount);
std::vector<sim::WorldSimulationEvent> setGuildBankAccessImpl(sim::WorldSimulation& sim, std::string_view characterId, std::string_view rank);
std::vector<sim::WorldSimulationEvent> upgradeGuildBankImpl(sim::WorldSimulation& sim, std::string_view characterId);
std::vector<sim::WorldSimulationEvent> initiateTradeImpl(sim::WorldSimulation& sim, std::string_view initiatorId, std::string_view partnerId);
std::vector<sim::WorldSimulationEvent> addTradeOfferItemImpl(sim::WorldSimulation& sim, std::string_view characterId, int inventorySlotIndex, int amount);
std::vector<sim::WorldSimulationEvent> lockAndConfirmTradeImpl(sim::WorldSimulation& sim, std::string_view characterId, bool confirmStage);
std::string_view guildAreaHolderId(const sim::WorldSimulation& sim);
bool territoryIsAllowedByOwner(const sim::WorldSimulation& sim, std::string_view ownerId, std::string_view characterId);
bool worldFlagIsSet(const sim::WorldSimulation& sim, std::string_view id);
std::optional<bool> worldFlagState(const sim::WorldSimulation& sim, std::string_view id);
bool worldFlagSet(sim::WorldSimulation& sim, std::string_view id, bool on, std::vector<sim::WorldSimulationEvent>& out);
std::optional<script::ScriptFriendship> relationshipView(const sim::WorldSimulation& sim, std::string_view characterId, int npcId);
script::ScriptGiftPreview relationshipPreviewGift(const sim::WorldSimulation& sim, std::string_view characterId, int npcId, int itemId);
bool relationshipGiveGift(sim::WorldSimulation& sim, std::string_view characterId, int npcId, int itemId, std::vector<sim::WorldSimulationEvent>& out);
bool relationshipAddPoints(sim::WorldSimulation& sim, std::string_view characterId, int npcId, int delta, std::vector<sim::WorldSimulationEvent>& out);
std::optional<script::ScriptNpcSchedule> npcScheduleView(const sim::WorldSimulation& sim, int npcId);
std::optional<std::string> homeOwnerOfMap(const sim::WorldSimulation& sim, int mapId);
bool housingCanEnter(const sim::WorldSimulation& sim, const entity::CharacterState& visitor, std::string_view ownerId);
std::optional<entity::OwnedHome> housingEnsureHome(sim::WorldSimulation& sim, std::string_view ownerId, int tier = 1);
std::pair<bool, std::optional<std::string>> housingEnterHome(sim::WorldSimulation& sim, const entity::CharacterState& visitor, std::string_view ownerId, std::vector<sim::WorldSimulationEvent>& out);
bool housingLeaveHome(sim::WorldSimulation& sim, const entity::CharacterState& player, std::vector<sim::WorldSimulationEvent>& out);
bool housingSetAccess(sim::WorldSimulation& sim, std::string_view ownerId, entity::HomeAccessPolicy policy, std::vector<sim::WorldSimulationEvent>& out);
bool housingInvite(sim::WorldSimulation& sim, std::string_view ownerId, std::string_view targetId);
bool housingUninvite(sim::WorldSimulation& sim, std::string_view ownerId, std::string_view targetId, std::vector<sim::WorldSimulationEvent>& out);
std::pair<bool, std::optional<std::string>> housingUpgradeHome(sim::WorldSimulation& sim, std::string_view ownerId, int newTier, std::vector<sim::WorldSimulationEvent>& out);
bool farmingWaterTile(sim::WorldSimulation& sim, int mapId, int tileX, int tileY, int64_t ticksOverride, std::vector<sim::WorldSimulationEvent>& out);
bool isStalled(const sim::WorldSimulation& sim, std::string_view characterId);

// Slice 9C: Runtime, instancing, scheduler, world state, turn & Lua bridge systems (11 files)
std::shared_ptr<sim::SystemObject> makeInstancingSystem();
std::shared_ptr<sim::SystemObject> makeLifeskillSystem();
std::shared_ptr<sim::SystemObject> makePhysicsSystem();
std::shared_ptr<sim::SystemObject> makeRunLifecycleSystem();
std::shared_ptr<sim::SystemObject> makeSchedulerSystem();
std::shared_ptr<sim::SystemObject> makeScriptedWarps();
std::shared_ptr<sim::SystemObject> makeScriptedSystem();
std::shared_ptr<sim::SystemObject> makeScriptedTicks(sim::TickStage stage);
std::shared_ptr<sim::SystemObject> makeSwarmSystem();
std::shared_ptr<sim::SystemObject> makeTrainingSystem();
std::shared_ptr<sim::SystemObject> makeTurnSystem();
std::shared_ptr<sim::SystemObject> makeWorldStateSystem();

sim::WorldObjectResult worldStatePlace(
    sim::WorldSimulation& sim, std::string_view kindId, int mapId, int tileX, int tileY,
    std::optional<std::string_view> ownerCharacterId, std::optional<std::string_view> ownerGuildId,
    const std::map<std::string, std::string>& data, std::vector<sim::WorldSimulationEvent>& out
);
bool worldStateRemove(sim::WorldSimulation& sim, std::string_view id, std::string_view reason, std::vector<sim::WorldSimulationEvent>& out);
bool worldStateDamage(sim::WorldSimulation& sim, std::string_view id, int amount, std::vector<sim::WorldSimulationEvent>& out);
bool worldStateHeal(sim::WorldSimulation& sim, std::string_view id, int amount, std::vector<sim::WorldSimulationEvent>& out);
bool worldStateSetData(sim::WorldSimulation& sim, std::string_view id, const std::map<std::string, std::string>& data, std::vector<sim::WorldSimulationEvent>& out);
bool worldStateInteract(sim::WorldSimulation& sim, const entity::CharacterState& player, const entity::WorldObject& obj, std::vector<sim::WorldSimulationEvent>& out);
bool worldStateStrike(sim::WorldSimulation& sim, const entity::CharacterState& attacker, const entity::WorldObject& obj, int rawDamage, std::vector<sim::WorldSimulationEvent>& out);
int worldStatePlainHitDamage(const sim::WorldSimulation& sim, const entity::CharacterState& player);
void runObjectBehavior(
    sim::WorldSimulation& sim, const entity::WorldObject& obj, const game::WorldObjectKind& kind,
    const game::WorldObjectBehavior& behavior, std::vector<sim::WorldSimulationEvent>& out
);
bool schedulerScheduleOnce(
    sim::WorldSimulation& sim, std::string_view id, int64_t atMillis, std::string_view name,
    const std::vector<int>& warningsSeconds, const std::map<std::string, std::string>& data,
    std::string_view warningMessage = "Event {name} starts in {remaining}.",
    std::string_view fireMessage = "Event {name} has started!"
);
std::optional<game::TurnState> turnStart(
    sim::WorldSimulation& sim, int mapId, const std::vector<std::string>& participants = {},
    std::string_view startPhase = "", std::vector<sim::WorldSimulationEvent>* out = nullptr
);
std::optional<game::TurnState> turnAdvance(sim::WorldSimulation& sim, int mapId, std::vector<sim::WorldSimulationEvent>* out = nullptr);
bool turnEnd(sim::WorldSimulation& sim, int mapId, std::vector<sim::WorldSimulationEvent>* out = nullptr);

// Installs all built-in systems in exact WorldSimulation.kt order and wires remaining SimExtensionHooks.
void installBuiltInSystems(sim::WorldSimulation& sim);

} // namespace morgana::domain::systems
