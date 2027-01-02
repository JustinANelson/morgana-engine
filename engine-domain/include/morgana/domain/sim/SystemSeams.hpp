#pragma once

#include "morgana/domain/content/WorldContentModels.hpp"
#include "morgana/domain/entity/RuntimeEntities.hpp"
#include "morgana/domain/entity/WorldDocuments.hpp"
#include "morgana/domain/event/EventCommand.hpp"
#include "morgana/domain/game/GameCoreRules.hpp"
#include "morgana/domain/game/GameVillagersAndStance.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"
#include "morgana/domain/map/MapDefinition.hpp"
#include "morgana/domain/script/ScriptSystemHooks.hpp"
#include "morgana/domain/sim/WorldEvents.hpp"

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace morgana::domain::sim {

class WorldSimulation;

class SystemObject {
public:
    virtual ~SystemObject() = default;
};

enum class TickStage {
    AFTER_NPCS,
    AFTER_EVENTS
};

enum class PlayerActivity {
    MOVE,
    ATTACK,
    CAST,
    USE_ITEM,
    TRADE
};

enum class WorldObjectChange {
    PLACED,
    CHANGED,
    REMOVED
};

class GameSystem : virtual public SystemObject {
public:
    virtual ~GameSystem() = default;
    virtual std::string_view key() const noexcept = 0;
};

class TickParticipant : virtual public SystemObject {
public:
    virtual ~TickParticipant() = default;
    virtual TickStage stage() const noexcept = 0;
    virtual void onTick(WorldSimulation& sim, std::vector<WorldSimulationEvent>& out) = 0;
};

class CombatArbiter : virtual public SystemObject {
public:
    virtual ~CombatArbiter() = default;
    virtual std::optional<bool> mayFight(WorldSimulation& /*sim*/, const entity::CharacterState& /*attacker*/, const entity::CharacterState& /*defender*/) { return std::nullopt; }
    virtual std::optional<entity::CharacterState> deathOutcome(WorldSimulation& /*sim*/, const entity::CharacterState& /*player*/, std::vector<WorldSimulationEvent>& /*out*/) { return std::nullopt; }
    virtual bool takesHitOnNpc(WorldSimulation& /*sim*/, const entity::CharacterState& /*attacker*/, const entity::MapNpcInstance& /*npc*/, const content::NpcDefinition& /*npcDef*/, int /*damage*/, std::vector<WorldSimulationEvent>& /*out*/) { return false; }
};

class ChatCommandHandler : virtual public SystemObject {
public:
    virtual ~ChatCommandHandler() = default;
    virtual bool handle(WorldSimulation& sim, const entity::CharacterState& player, const std::vector<std::string>& parts, std::vector<WorldSimulationEvent>& out) = 0;
};

class KillObserver : virtual public SystemObject {
public:
    virtual ~KillObserver() = default;
    virtual void onKillReward(WorldSimulation& sim, const entity::CharacterState& killer, int64_t xpReward, std::vector<WorldSimulationEvent>& out) = 0;
};

class BossObserver : virtual public SystemObject {
public:
    virtual ~BossObserver() = default;
    virtual void onBossPhase(WorldSimulation& sim, const entity::MapNpcInstance& boss, int phaseIndex, std::vector<WorldSimulationEvent>& out) = 0;
    virtual void onBossEnraged(WorldSimulation& sim, const entity::MapNpcInstance& boss, std::vector<WorldSimulationEvent>& out) = 0;
};

class ActionGate : virtual public SystemObject {
public:
    virtual ~ActionGate() = default;
    virtual bool blocks(WorldSimulation& sim, std::string_view characterId, PlayerActivity activity) = 0;
};

class ActivityInterrupter : virtual public SystemObject {
public:
    virtual ~ActivityInterrupter() = default;
    virtual void interrupt(WorldSimulation& sim, std::string_view characterId, std::vector<WorldSimulationEvent>& out) = 0;
};

class CombatObserver : virtual public SystemObject {
public:
    virtual ~CombatObserver() = default;
    virtual void afterAttack(WorldSimulation& /*sim*/, std::string_view /*attackerId*/, std::vector<WorldSimulationEvent>& /*out*/) {}
    virtual entity::CharacterState afterStruck(WorldSimulation& /*sim*/, const entity::CharacterState& victim, std::vector<WorldSimulationEvent>& /*out*/) { return victim; }
    virtual void afterSkillHit(WorldSimulation& /*sim*/, std::string_view /*attackerId*/, const script::ScriptSkillHit& /*hit*/, std::vector<WorldSimulationEvent>& /*out*/) {}
};

class WallClockListener : virtual public SystemObject {
public:
    virtual ~WallClockListener() = default;
    virtual void onWallClock(WorldSimulation& sim, int64_t nowMillis, std::vector<WorldSimulationEvent>& out) = 0;
};

class ScheduleHandler : virtual public SystemObject {
public:
    virtual ~ScheduleHandler() = default;
    virtual void onSchedule(WorldSimulation& sim, const ScheduleTrigger& trigger, std::vector<WorldSimulationEvent>& out) = 0;
};

class WorldObjectGate : virtual public SystemObject {
public:
    virtual ~WorldObjectGate() = default;
    virtual std::optional<std::string> refusal(
        WorldSimulation& sim,
        const game::WorldObjectKind& kind,
        int mapId,
        int tileX,
        int tileY,
        const std::optional<std::string>& ownerCharacterId
    ) = 0;
};

class StanceForcer : virtual public SystemObject {
public:
    virtual ~StanceForcer() = default;
    virtual bool forcesPvp(WorldSimulation& sim, const entity::CharacterState& player) = 0;
};

class WorldObjectDamageGate : virtual public SystemObject {
public:
    virtual ~WorldObjectDamageGate() = default;
    virtual std::optional<std::string> damageRefusal(
        WorldSimulation& sim,
        const entity::CharacterState& attacker,
        const entity::WorldObject& obj,
        const game::WorldObjectKind& kind
    ) = 0;
};

class TileEntryObserver : virtual public SystemObject {
public:
    virtual ~TileEntryObserver() = default;
    virtual void onEnterTile(WorldSimulation& sim, const entity::CharacterState& player, std::vector<WorldSimulationEvent>& out) = 0;
};

class WorldObjectObserver : virtual public SystemObject {
public:
    virtual ~WorldObjectObserver() = default;
    virtual void onWorldObject(
        WorldSimulation& sim,
        const entity::WorldObject& obj,
        WorldObjectChange change,
        std::string_view reason,
        std::vector<WorldSimulationEvent>& out
    ) = 0;
};

class WorldObjectTickHandler : virtual public SystemObject {
public:
    virtual ~WorldObjectTickHandler() = default;
    virtual void tickObjects(WorldSimulation& sim, std::vector<WorldSimulationEvent>& out) = 0;
};

class WorldObjectInteraction : virtual public SystemObject {
public:
    virtual ~WorldObjectInteraction() = default;
    virtual std::optional<std::string> interactionRefusal(
        WorldSimulation& /*sim*/,
        const entity::CharacterState& /*player*/,
        const entity::WorldObject& /*obj*/,
        const game::WorldObjectKind& /*kind*/
    ) { return std::nullopt; }
    virtual bool interact(
        WorldSimulation& /*sim*/,
        const entity::CharacterState& /*player*/,
        const entity::WorldObject& /*obj*/,
        const game::WorldObjectKind& /*kind*/,
        std::vector<WorldSimulationEvent>& /*out*/
    ) { return false; }
};

class TileWorkGate : virtual public SystemObject {
public:
    virtual ~TileWorkGate() = default;
    virtual std::optional<std::string> workRefusal(
        WorldSimulation& sim, std::string_view characterId, int mapId, int tileX, int tileY
    ) = 0;
};

class GroundInteraction : virtual public SystemObject {
public:
    virtual ~GroundInteraction() = default;
    virtual bool interactGround(
        WorldSimulation& sim, const entity::CharacterState& player, int mapId, int tileX, int tileY, std::vector<WorldSimulationEvent>& out
    ) = 0;
};

class NpcInteraction : virtual public SystemObject {
public:
    virtual ~NpcInteraction() = default;
    virtual bool talk(
        WorldSimulation& sim,
        const entity::CharacterState& player,
        const entity::MapNpcInstance& npc,
        const content::NpcDefinition& def,
        std::vector<WorldSimulationEvent>& out
    ) = 0;
};

class ItemUseHandler : virtual public SystemObject {
public:
    virtual ~ItemUseHandler() = default;
    virtual bool use(
        WorldSimulation& sim,
        const entity::CharacterState& player,
        int slotIndex,
        const item::ItemDefinition& item,
        std::vector<WorldSimulationEvent>& out
    ) = 0;
};

class RequirementGate : virtual public SystemObject {
public:
    virtual ~RequirementGate() = default;
    virtual std::optional<std::string> spellRefusal(WorldSimulation& /*sim*/, const entity::CharacterState& /*player*/, const content::SpellDefinition& /*spell*/) { return std::nullopt; }
    virtual std::optional<std::string> itemRefusal(WorldSimulation& /*sim*/, const entity::CharacterState& /*player*/, const item::ItemDefinition& /*item*/) { return std::nullopt; }
};

class EventCommandHandler : virtual public SystemObject {
public:
    virtual ~EventCommandHandler() = default;
    virtual bool handle(
        WorldSimulation& sim, std::string_view characterId, const event::EventCommand& cmd, std::vector<WorldSimulationEvent>& out
    ) = 0;
};

class MonsterBehavior : virtual public SystemObject {
public:
    virtual ~MonsterBehavior() = default;
    virtual void beforeMap(WorldSimulation& /*sim*/, int /*mapId*/, const std::vector<entity::MapNpcInstance>& /*monsters*/, std::vector<WorldSimulationEvent>& /*out*/) {}
    virtual bool holdsStill(WorldSimulation& /*sim*/, const entity::MapNpcInstance& /*npc*/, const content::NpcDefinition& /*def*/) { return false; }
    virtual entity::MapNpcInstance step(WorldSimulation& /*sim*/, const entity::MapNpcInstance& npc, const content::NpcDefinition& /*def*/, const map::MapDefinition& /*map*/, std::vector<WorldSimulationEvent>& /*out*/) { return npc; }
    virtual std::optional<game::EnemyVariantDefinition> adjustVariant(WorldSimulation& /*sim*/, const entity::MapNpcInstance& /*npc*/, const std::optional<game::EnemyVariantDefinition>& variant) { return variant; }
    virtual entity::MapNpcInstance retarget(WorldSimulation& /*sim*/, const entity::MapNpcInstance& npc) { return npc; }
    virtual entity::MapNpcInstance onTaunted(WorldSimulation& /*sim*/, const entity::MapNpcInstance& npc, const entity::CharacterState& /*taunter*/) { return npc; }
    virtual std::optional<entity::MapNpcInstance> onHit(WorldSimulation& /*sim*/, const entity::MapNpcInstance& /*npc*/, const entity::CharacterState& /*attacker*/, int /*damage*/) { return std::nullopt; }
    virtual void afterHeal(WorldSimulation& /*sim*/, const entity::CharacterState& /*healer*/, const entity::CharacterState& /*healed*/, int /*amount*/) {}
    virtual bool mayBeElite(WorldSimulation& /*sim*/, const content::NpcDefinition& /*def*/) { return true; }
    virtual int64_t killLockoutTicks(WorldSimulation& /*sim*/, const content::NpcDefinition& /*def*/) { return 0; }
};

struct WarpRouteTo { map::MapDefinition map; };
struct WarpRouteRedirect { int mapId = 0; };
struct WarpRouteRefused {};
using WarpRoute = std::variant<WarpRouteTo, WarpRouteRedirect, WarpRouteRefused>;

class WarpRouter : virtual public SystemObject {
public:
    virtual ~WarpRouter() = default;
    virtual std::optional<WarpRoute> route(
        WorldSimulation& sim,
        const entity::CharacterState& player,
        const map::MapDefinition& target,
        int tileX,
        int tileY,
        std::vector<WorldSimulationEvent>& out
    ) = 0;
};

struct SystemStatus {
    std::string key;
    std::string name;
    std::string description;
    std::set<std::string> tags;
    std::set<std::string> requiresKeys;
    bool switchedOn = true;
    std::optional<std::string> replacedBy = std::nullopt;
    bool installed = false;

    bool active() const noexcept { return switchedOn && !replacedBy.has_value(); }
};

inline WorldSimulationEvent warningNotice(const entity::CharacterState& player, std::string text) {
    return ev::ChatEmitted{
        "SYSTEM", player.position.mapId, "system", "System",
        player.id, std::move(text), false, "#E2E8F0", "WARNING"
    };
}

} // namespace morgana::domain::sim
