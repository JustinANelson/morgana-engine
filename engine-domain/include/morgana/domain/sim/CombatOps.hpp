#pragma once

#include "morgana/domain/sim/WorldSimulation.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace morgana::domain::sim {

inline constexpr int kMaxMapProjectiles = 512;
inline constexpr int64_t kLastSeenStampTicks = 200;
inline constexpr int64_t kTicksPerHour = 72'000;
inline constexpr int kMaxGearDodgeBp = 5'000;

// Helpers from ReflectAndFly.kt
bool characterMayFlyOver(const WorldSimulation& sim, const map::MapDefinition& map);
entity::MapNpcInstance reflectOntoNpc(
    WorldSimulation& sim,
    const entity::MapNpcInstance& npc,
    const content::NpcDefinition& npcDef,
    const entity::CharacterState& defender,
    int damage,
    std::vector<WorldSimulationEvent>& out
);
entity::CharacterState reflectOntoPlayer(
    WorldSimulation& sim,
    const entity::CharacterState& attacker,
    const entity::CharacterState& defender,
    int damage,
    std::vector<WorldSimulationEvent>& out
);

// ProjectileMotion.kt helper
std::optional<std::pair<float, float>> resolveProjectileTargetCenter(
    const WorldSimulation& sim, int mapId, std::string_view targetId, int tileSize
);
float segmentDistance2(float ax, float ay, float bx, float by, float qx, float qy) noexcept;

// BulletPatterns.kt
void spawnBulletPattern(
    WorldSimulation& sim,
    const script::effect::SpawnBulletPattern& effect,
    std::vector<WorldSimulationEvent>& out
);

// CombatSystem.kt
void tickProjectiles(WorldSimulation& sim, std::vector<WorldSimulationEvent>& out);
void applyEnemyProjectileHitToPlayer(
    WorldSimulation& sim,
    const entity::MapProjectile& proj,
    int mapId,
    const map::MapDefinition& map,
    const entity::CharacterState& targetPlayer,
    std::vector<WorldSimulationEvent>& out
);
void tickPlayers(WorldSimulation& sim, std::vector<WorldSimulationEvent>& out);
std::vector<WorldSimulationEvent> playerAttackImpl(WorldSimulation& sim, std::string_view characterId);

// CombatPvpAndDeath.kt
int withClassDamage(const WorldSimulation& sim, const entity::CharacterState& attacker, int damage);
int projectileDamageOn(const WorldSimulation& sim, const entity::CharacterState& target, int damage);
int armorOf(const WorldSimulation& sim, const entity::CharacterState& player);
void applyPvpDamage(
    WorldSimulation& sim,
    const entity::CharacterState& attacker,
    const entity::CharacterState& defender,
    int rawDamage,
    bool isCrit,
    std::vector<WorldSimulationEvent>& out
);
entity::CharacterState handlePlayerDeath(
    WorldSimulation& sim,
    const entity::CharacterState& player,
    const map::MapDefinition* map,
    std::vector<WorldSimulationEvent>& out,
    std::optional<std::string_view> killerPlayerId = std::nullopt
);
entity::CharacterState respawnedAt(
    const WorldSimulation& sim,
    const entity::CharacterState& player,
    int mapId,
    int tileX,
    int tileY,
    const map::MapDefinition* destMap
);
std::vector<WorldSimulationEvent> selfReviveImpl(WorldSimulation& sim, std::string_view characterId);
std::vector<WorldSimulationEvent> releaseGhostImpl(WorldSimulation& sim, std::string_view characterId);
void reviveGhost(
    WorldSimulation& sim,
    const entity::CharacterState& target,
    int percent,
    std::vector<WorldSimulationEvent>& out
);
WorldSimulationEvent moduleDisabledNotice(const entity::CharacterState& player, OptionalModule module);
void chargeXpGauge(WorldSimulation& sim, std::string_view characterId);
std::optional<int> rollOffHandStrike(
    WorldSimulation& sim,
    std::string_view characterId,
    const std::map<std::string, int>& attackerAttrs,
    const std::map<std::string, int>& defenderAttrs,
    int64_t armor
);

// CombatRewardsSystem.kt
void applyDamageToNpc(
    WorldSimulation& sim,
    const entity::CharacterState& attacker,
    const entity::MapNpcInstance& npc,
    int rawDamage,
    bool isCrit,
    std::vector<WorldSimulationEvent>& out
);
void dropHealthOrbs(
    WorldSimulation& sim,
    const entity::MapNpcInstance& npc,
    bool special,
    std::vector<WorldSimulationEvent>& out
);
void tickHealthOrbs(WorldSimulation& sim, std::vector<WorldSimulationEvent>& out);
entity::MapNpcInstance handleNpcKilled(
    WorldSimulation& sim,
    const entity::MapNpcInstance& npc,
    const content::NpcDefinition& npcDef,
    const entity::CharacterState* killedBy,
    std::vector<WorldSimulationEvent>& out
);
void awardPartyOrSoloExperience(
    WorldSimulation& sim,
    const entity::CharacterState& earner,
    int64_t baseXp,
    std::vector<WorldSimulationEvent>& out,
    std::optional<int> npcLevel = std::nullopt
);
int64_t withGemXpBonus(const WorldSimulation& sim, const entity::CharacterState& player, int64_t xp);
int64_t withRestedXp(WorldSimulation& sim, std::string_view characterId, int64_t xp, std::vector<WorldSimulationEvent>& out);
entity::CharacterState withRestedPoolFromAbsence(const WorldSimulation& sim, const entity::CharacterState& character);
void grantXpToCharacter(
    WorldSimulation& sim,
    std::string_view characterId,
    int64_t amount,
    std::vector<WorldSimulationEvent>& out
);

// SpellCombatSystem.kt
std::vector<WorldSimulationEvent> playerCastSpellImpl(
    WorldSimulation& sim,
    std::string_view characterId,
    int spellId,
    std::optional<std::string_view> targetEntityId = std::nullopt,
    int targetTileX = 0,
    int targetTileY = 0
);
void resolveSpellEffect(
    WorldSimulation& sim,
    const entity::CharacterState& caster,
    const content::SpellDefinition& spell,
    std::optional<std::string_view> targetEntityId,
    int targetTileX,
    int targetTileY,
    std::vector<WorldSimulationEvent>& out
);
int computeSpellDamageToNpc(
    const WorldSimulation& sim,
    const entity::CharacterState& caster,
    const std::map<std::string, int>& casterAttrs,
    const entity::MapNpcInstance& npcTarget,
    const content::SpellDefinition& spell
);
int weaponProficiencyDamageMultiplierPercent(
    const WorldSimulation& sim,
    const entity::CharacterState& player,
    std::string_view weaponType
);
int64_t skillMasteryDamageMultiplierPercent(
    const WorldSimulation& sim,
    const entity::CharacterState& player,
    int skillId
);
void registerWeaponHit(
    WorldSimulation& sim,
    std::string_view characterId,
    std::string_view weaponType,
    std::vector<WorldSimulationEvent>& out
);
void awardWeaponProficiencyHit(
    WorldSimulation& sim,
    std::string_view characterId,
    std::string_view weaponType,
    std::vector<WorldSimulationEvent>& out
);
std::string classRestrictionMessage(
    const WorldSimulation& sim,
    std::string_view spellName,
    const std::set<int>& classReqIds
);

// NpcAiSystem.kt & NpcAiActions.kt
bool slotIsSupplied(const WorldSimulation& sim, const map::MapDefinition& map, const entity::MapNpcInstance& npc);
void tickNpcs(WorldSimulation& sim, std::vector<WorldSimulationEvent>& out);
entity::MapNpcInstance stepNpcPixels(
    WorldSimulation& sim,
    const entity::MapNpcInstance& npc,
    const map::MapDefinition& map,
    float goalX,
    float goalY,
    float speed
);
entity::MapNpcInstance npcStrike(
    WorldSimulation& sim,
    const entity::MapNpcInstance& npc,
    const content::NpcDefinition& npcDef,
    const entity::CharacterState& target,
    int attackDamage,
    const map::MapDefinition& map,
    std::vector<WorldSimulationEvent>& out
);
entity::MapNpcInstance beginTelegraph(
    WorldSimulation& sim,
    const entity::MapNpcInstance& npc,
    const content::NpcDefinition& def,
    const entity::CharacterState& target,
    int ts,
    std::vector<WorldSimulationEvent>& out
);
entity::MapNpcInstance resolveTelegraph(
    WorldSimulation& sim,
    const entity::MapNpcInstance& npc,
    const content::NpcDefinition& def,
    const map::MapDefinition& map,
    int attackDamage,
    std::vector<WorldSimulationEvent>& out
);
bool canNpcStepTo(
    const WorldSimulation& sim,
    const map::MapDefinition& map,
    spatial::TileCoord from,
    spatial::TileCoord to,
    spatial::Direction dir
);

// ActionCombat integration helpers
void actionCrit(WorldSimulation& sim, const entity::CharacterState& player, std::vector<WorldSimulationEvent>& out);
int actionDefence(
    WorldSimulation& sim,
    const entity::CharacterState& player,
    int sourceTileX,
    int sourceTileY,
    int damage,
    std::vector<WorldSimulationEvent>& out,
    bool fromMonster = true
);
int shielded(const WorldSimulation& sim, const entity::CharacterState& player, int damage);
int landedShotDamage(
    const WorldSimulation& sim,
    const entity::CharacterState& attacker,
    const entity::MapProjectile& proj,
    const std::map<std::string, int>& defender
);
int landedShotDamage(
    const WorldSimulation& sim,
    const entity::CharacterState& attacker,
    const entity::MapProjectile& proj,
    const entity::MapNpcInstance& npc
);

// Installs tickNpcs / tickHealthOrbs / withRestedPoolFromAbsence defaults on sim.
void wireCombatDelegates(WorldSimulation& sim);

} // namespace morgana::domain::sim
