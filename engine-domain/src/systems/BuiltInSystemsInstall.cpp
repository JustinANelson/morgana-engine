#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/sim/SimExtensionHooks.hpp"

namespace morgana::domain::systems {

namespace {

void wireAllExtensionHooks() {
    auto& h = sim::simExtensionHooks();

    // 9A: Grapple
    h.grapple = [](sim::WorldSimulation& sim, std::string_view characterId, int maxRange) {
        return grappleCharacter(sim, characterId, maxRange);
    };

    // 9B/9C: World state objects & farming
    h.interactWorldObject = [](sim::WorldSimulation& sim, const entity::CharacterState& player,
                               const entity::WorldObject& obj, std::vector<sim::WorldSimulationEvent>& out) {
        return worldStateInteract(sim, player, obj, out);
    };
    h.placeWorldObject = [](sim::WorldSimulation& sim, std::string_view kindId, int mapId, int tileX, int tileY,
                            std::optional<std::string_view> ownerCharacterId, std::optional<std::string_view> ownerGuildId,
                            const std::map<std::string, std::string>& data, std::vector<sim::WorldSimulationEvent>& out) {
        return worldStatePlace(sim, kindId, mapId, tileX, tileY, ownerCharacterId, ownerGuildId, data, out);
    };
    h.removeWorldObject = [](sim::WorldSimulation& sim, std::string_view id, std::string_view reason,
                             std::vector<sim::WorldSimulationEvent>& out) {
        return worldStateRemove(sim, id, reason, out);
    };
    h.damageWorldObject = [](sim::WorldSimulation& sim, std::string_view id, int amount,
                             std::vector<sim::WorldSimulationEvent>& out) {
        return worldStateDamage(sim, id, amount, out);
    };
    h.healWorldObject = [](sim::WorldSimulation& sim, std::string_view id, int amount,
                           std::vector<sim::WorldSimulationEvent>& out) {
        return worldStateHeal(sim, id, amount, out);
    };
    h.setWorldObjectData = [](sim::WorldSimulation& sim, std::string_view id,
                              const std::map<std::string, std::string>& data, std::vector<sim::WorldSimulationEvent>& out) {
        return worldStateSetData(sim, id, data, out);
    };
    h.waterSoil = [](sim::WorldSimulation& sim, int mapId, int tileX, int tileY, int64_t ticksOverride,
                     std::vector<sim::WorldSimulationEvent>& out) {
        return farmingWaterTile(sim, mapId, tileX, tileY, ticksOverride, out);
    };

    // 9B/9C: Scheduler
    h.scheduleOnce = [](sim::WorldSimulation& sim, std::string_view id, int64_t atMillis, std::string_view name,
                        const std::vector<int>& warningsSeconds, const std::map<std::string, std::string>& data,
                        std::string_view warningMessage, std::string_view fireMessage) {
        return schedulerScheduleOnce(sim, id, atMillis, name, warningsSeconds, data, warningMessage, fireMessage);
    };

    // 9B: Relationships, WorldFlags, Territory, NpcSchedules
    h.giveGift = [](sim::WorldSimulation& sim, std::string_view characterId, int npcId, int itemId,
                    std::vector<sim::WorldSimulationEvent>& out) {
        return relationshipGiveGift(sim, characterId, npcId, itemId, out);
    };
    h.addFriendship = [](sim::WorldSimulation& sim, std::string_view characterId, int npcId, int delta,
                         std::vector<sim::WorldSimulationEvent>& out) {
        return relationshipAddPoints(sim, characterId, npcId, delta, out);
    };
    h.friendshipView = [](const sim::WorldSimulation& sim, std::string_view characterId, int npcId) {
        return relationshipView(sim, characterId, npcId);
    };
    h.giftPreview = [](const sim::WorldSimulation& sim, std::string_view characterId, int npcId, int itemId) {
        return relationshipPreviewGift(sim, characterId, npcId, itemId);
    };
    h.setWorldFlag = [](sim::WorldSimulation& sim, std::string_view id, bool on,
                        std::vector<sim::WorldSimulationEvent>& out) {
        return worldFlagSet(sim, id, on, out);
    };
    h.worldFlagState = [](const sim::WorldSimulation& sim, std::string_view id) {
        return worldFlagState(sim, id);
    };
    h.npcScheduleView = [](const sim::WorldSimulation& sim, int npcId) {
        return npcScheduleView(sim, npcId);
    };
    h.claimAllows = [](const sim::WorldSimulation& sim, std::string_view ownerId, std::string_view characterId) {
        return territoryIsAllowedByOwner(sim, ownerId, characterId);
    };

    // 9B: Housing
    h.ensureHome = [](sim::WorldSimulation& sim, std::string_view ownerId, int tier) {
        return housingEnsureHome(sim, ownerId, tier);
    };
    h.enterHome = [](sim::WorldSimulation& sim, const entity::CharacterState& visitor, std::string_view ownerId,
                     std::vector<sim::WorldSimulationEvent>& out) {
        return housingEnterHome(sim, visitor, ownerId, out);
    };
    h.leaveHome = [](sim::WorldSimulation& sim, const entity::CharacterState& player,
                     std::vector<sim::WorldSimulationEvent>& out) {
        return housingLeaveHome(sim, player, out);
    };
    h.setHomeAccess = [](sim::WorldSimulation& sim, std::string_view ownerId, entity::HomeAccessPolicy policy,
                         std::vector<sim::WorldSimulationEvent>& out) {
        return housingSetAccess(sim, ownerId, policy, out);
    };
    h.inviteToHome = [](sim::WorldSimulation& sim, std::string_view ownerId, std::string_view targetId) {
        return housingInvite(sim, ownerId, targetId);
    };
    h.uninviteFromHome = [](sim::WorldSimulation& sim, std::string_view ownerId, std::string_view targetId,
                            std::vector<sim::WorldSimulationEvent>& out) {
        return housingUninvite(sim, ownerId, targetId, out);
    };
    h.upgradeHome = [](sim::WorldSimulation& sim, std::string_view ownerId, int newTier,
                       std::vector<sim::WorldSimulationEvent>& out) {
        return housingUpgradeHome(sim, ownerId, newTier, out);
    };
    h.homeOwnerOfMap = [](const sim::WorldSimulation& sim, int mapId) {
        return homeOwnerOfMap(sim, mapId);
    };

    // 9B: Guild bank & trading
    h.guildBankDeposit = [](sim::WorldSimulation& sim, std::string_view characterId, int inventorySlotIndex, int amount, int tab) {
        return guildBankDepositImpl(sim, characterId, inventorySlotIndex, amount, tab);
    };
    h.guildBankWithdraw = [](sim::WorldSimulation& sim, std::string_view characterId, int bankSlotIndex, int amount) {
        return guildBankWithdrawImpl(sim, characterId, bankSlotIndex, amount);
    };
    h.setGuildBankAccess = [](sim::WorldSimulation& sim, std::string_view characterId, std::string_view rank) {
        return setGuildBankAccessImpl(sim, characterId, rank);
    };
    h.upgradeGuildBank = [](sim::WorldSimulation& sim, std::string_view characterId) {
        return upgradeGuildBankImpl(sim, characterId);
    };
    h.initiateTrade = [](sim::WorldSimulation& sim, std::string_view initiatorId, std::string_view partnerId) {
        return initiateTradeImpl(sim, initiatorId, partnerId);
    };
    h.addTradeOfferItem = [](sim::WorldSimulation& sim, std::string_view characterId, int inventorySlotIndex, int amount) {
        return addTradeOfferItemImpl(sim, characterId, inventorySlotIndex, amount);
    };
    h.lockAndConfirmTrade = [](sim::WorldSimulation& sim, std::string_view characterId, bool confirmStage) {
        return lockAndConfirmTradeImpl(sim, characterId, confirmStage);
    };

    // 9C: Turn engine
    h.startTurns = [](sim::WorldSimulation& sim, int mapId, const std::vector<std::string>& participants,
                      std::string_view startPhase, std::vector<sim::WorldSimulationEvent>& out) {
        (void)turnStart(sim, mapId, participants, startPhase, &out);
    };
    h.advanceTurn = [](sim::WorldSimulation& sim, int mapId, std::vector<sim::WorldSimulationEvent>& out) {
        (void)turnAdvance(sim, mapId, &out);
    };
    h.endTurns = [](sim::WorldSimulation& sim, int mapId, std::vector<sim::WorldSimulationEvent>& out) {
        (void)turnEnd(sim, mapId, &out);
    };
}

} // namespace

void installBuiltInSystems(sim::WorldSimulation& sim) {
    // Wire kernel delegates used by combat, lifecycle, and death handlers.
    sim.delegates.canEnterHome = [](sim::WorldSimulation& s, const entity::CharacterState& visitor, std::string_view ownerId) {
        return housingCanEnter(s, visitor, ownerId);
    };
    sim.delegates.worldObjectStrike = [](sim::WorldSimulation& s, const entity::CharacterState& attacker,
                                         const entity::WorldObject& obj, int rawDamage,
                                         std::vector<sim::WorldSimulationEvent>& out) {
        return worldStateStrike(s, attacker, obj, rawDamage, out);
    };
    sim.delegates.worldObjectPlainHitDamage = [](sim::WorldSimulation& s, const entity::CharacterState& player) {
        return worldStatePlainHitDamage(s, player);
    };
    sim.delegates.onBountyPlayerKilled = [](sim::WorldSimulation& s, std::string_view killerId,
                                            const entity::CharacterState& victim,
                                            std::vector<sim::WorldSimulationEvent>& out) {
        bountyOnPlayerKilled(s, killerId, victim, out);
    };

    wireAllExtensionHooks();

    // Exact WorldSimulation.kt:329-337 default install order.
    sim.install(makeRebirthSystem());
    sim.install(makePromotionSystem());
    sim.install(makeArenaSystem());
    sim.install(makeGuildWarSystem());
    sim.install(makePetSystem());
    sim.install(makeCompanionSystem());
    sim.install(makeStallSystem());
    sim.install(makeDurabilitySystem());
    sim.install(makeGearUpgradeSystem());
    sim.install(makeRespecSystem());
    sim.install(makeGuildDonationSystem());
    sim.install(makeThreatSystem());
    sim.install(makeBossEncounterSystem());
    sim.install(makeRunLifecycleSystem());
    sim.install(makeBoonSystem());
    sim.install(makeSkillTreeSystem());
    sim.install(makeSchedulerSystem());
    sim.install(makeWorldStateSystem());
    sim.install(makeTerritorySystem());
    sim.install(makeFarmingSystem());
    sim.install(makeHousingSystem());
    sim.install(makeNpcScheduleSystem());
    sim.install(makeRelationshipSystem());
    sim.install(makeWorldFlagSystem());
    sim.install(makeCombatStanceSystem());
    sim.install(makeGrappleSystem());
    sim.install(makeBountySystem());
    sim.install(makeTurnSystem());
    sim.install(makePhysicsSystem());
    sim.install(makeSwarmSystem());
    sim.install(makeTrainingSystem());
    sim.install(makeLifeskillSystem());
    sim.install(makeScriptedWarps()); // before instancing
    sim.install(makeInstancingSystem());
    sim.install(makeScriptedSystem()); // last
    sim.install(makeScriptedTicks(sim::TickStage::AFTER_NPCS));
    sim.install(makeScriptedTicks(sim::TickStage::AFTER_EVENTS));
}

} // namespace morgana::domain::systems
