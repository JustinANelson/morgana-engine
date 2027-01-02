#pragma once

#include "morgana/domain/content/WorldContentModels.hpp"
#include "morgana/domain/entity/RuntimeEntities.hpp"
#include "morgana/domain/game/GameProgressionRules.hpp"
#include "morgana/domain/sim/KinematicBody.hpp"
#include "morgana/domain/sim/WorldEvents.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace morgana::domain::sim {

// LifeskillMasterySystem.cpp
const game::LifeskillMasteryConfig* lifeskillConfig(const WorldSimulation& sim);
const game::LifeskillDefinition* resolveLifeskillForResource(const WorldSimulation& sim, const content::ResourceDefinition& resDef);
std::optional<std::pair<const game::LifeskillDefinition*, const game::LifeskillBranchDefinition*>>
resolveLifeskillForRecipe(const WorldSimulation& sim, const content::RecipeDefinition& recipe);
std::optional<std::string> checkLifeskillRecipeRequirement(
    const WorldSimulation& sim, const entity::CharacterState& player, const content::RecipeDefinition& recipe
);
int lifeskillHarvestPower(const WorldSimulation& sim, const entity::CharacterState& player, const content::ResourceDefinition& resDef);
int onLifeskillActionCompleted(
    WorldSimulation& sim,
    std::string_view characterId,
    const game::LifeskillDefinition& lifeskill,
    std::string_view preferredBranchId,
    std::vector<WorldSimulationEvent>& out
);
std::vector<WorldSimulationEvent> unlockLifeskillBranch(WorldSimulation& sim, std::string_view characterId, std::string_view branchId);
std::vector<WorldSimulationEvent> promoteLifeskillGrandmaster(WorldSimulation& sim, std::string_view characterId, std::string_view branchId);
std::vector<WorldSimulationEvent> stepDownLifeskillBranch(WorldSimulation& sim, std::string_view characterId, std::string_view branchId);

// MasteryTrainingSystem.cpp
int64_t skillMasteryDamageMultiplierPercent(const WorldSimulation& sim, const entity::CharacterState& player, int skillId);
void onActionCombatHitLanded(
    WorldSimulation& sim,
    std::string_view characterId,
    int actionSkillId,
    std::vector<WorldSimulationEvent>& out,
    const entity::MapNpcInstance* target = nullptr
);
std::pair<int, int> awardWeaponMasteryHits(
    WorldSimulation& sim, std::string_view characterId, std::string_view weaponType, int hits,
    std::vector<WorldSimulationEvent>& out, bool announce = true
);
std::tuple<entity::CharacterState, int, int> applyWeaponMasteryHits(
    WorldSimulation& sim, const entity::CharacterState& player, std::string_view weaponType, int hits,
    std::vector<WorldSimulationEvent>& out, bool announce = true
);
void awardEquipmentPassivesProgress(
    WorldSimulation& sim, std::string_view characterId, int points,
    std::vector<WorldSimulationEvent>& out, bool announce = true
);
std::pair<int, int> awardSkillMasteryHits(
    WorldSimulation& sim, std::string_view characterId, int actionSkillId, int hits,
    std::vector<WorldSimulationEvent>& out, bool announce = true
);
std::tuple<entity::CharacterState, int, int> applySkillMasteryHits(
    WorldSimulation& sim, const entity::CharacterState& player, int actionSkillId, int hits,
    std::vector<WorldSimulationEvent>& out, bool announce = true
);
std::vector<WorldSimulationEvent> setTrainingFocus(
    WorldSimulation& sim, std::string_view characterId, std::string_view focusKind, std::string_view focusId
);
std::vector<WorldSimulationEvent> fuelOfflineTraining(
    WorldSimulation& sim, std::string_view characterId, int slotIndex, int amount = 1
);
std::vector<WorldSimulationEvent> clearOfflineTrainingFuel(WorldSimulation& sim, std::string_view characterId);
std::vector<WorldSimulationEvent> toggleAfkTraining(WorldSimulation& sim, std::string_view characterId, bool active);
entity::CharacterState resolveOfflineTrainingOnLogin(
    WorldSimulation& sim, const entity::CharacterState& character, std::vector<WorldSimulationEvent>& out
);
entity::CharacterState stampTrainingLogout(const WorldSimulation& sim, const entity::CharacterState& character);
void tickOnlineAfkTraining(WorldSimulation& sim, std::vector<WorldSimulationEvent>& out);

// KinematicPhysics.cpp
const game::PhysicsDefinition* activePhysics(const WorldSimulation& sim);
void setKinematicInput(WorldSimulation& sim, std::string_view characterId, float inputX, float inputY);
void requestKinematicJump(WorldSimulation& sim, std::string_view characterId, bool dropThrough = false);
bool applyKinematicImpulse(WorldSimulation& sim, std::string_view entityKey, float vx, float vy);
std::optional<KinematicBody> kinematicBodyOf(const WorldSimulation& sim, std::string_view entityKey);
void stepKinematicPhysics(WorldSimulation& sim, std::vector<WorldSimulationEvent>& out);

// SwarmEngine.cpp
std::vector<SwarmEntity> spawnSwarm(
    WorldSimulation& sim,
    int mapId,
    std::string_view kind,
    int spriteId,
    float x,
    float y,
    int count = 1,
    float spreadTiles = 0.0f,
    int hp = 10,
    float speed = 0.0f,
    int damage = 5,
    float radiusTiles = 0.35f,
    std::vector<WorldSimulationEvent>* out = nullptr
);
int clearSwarm(
    WorldSimulation& sim,
    int mapId,
    std::optional<std::string_view> kind = std::nullopt,
    std::vector<WorldSimulationEvent>* out = nullptr
);
int swarmCount(const WorldSimulation& sim, int mapId, std::optional<std::string_view> kind = std::nullopt);
void tickSwarms(WorldSimulation& sim, std::vector<WorldSimulationEvent>& out);

// Wires Slice 8C3 delegates and SimExtensionHooks entries.
void wireMasteryPhysicsSwarmDelegates(WorldSimulation& sim);

} // namespace morgana::domain::sim
