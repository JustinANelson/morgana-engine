#pragma once

#include "morgana/domain/combat/ActionCombatRules.hpp"
#include "morgana/domain/combat/CombatModule.hpp"
#include "morgana/domain/content/ActionCombatModels.hpp"
#include "morgana/domain/content/WorldContentModels.hpp"
#include "morgana/domain/entity/RuntimeEntities.hpp"
#include "morgana/domain/entity/WorldDocuments.hpp"
#include "morgana/domain/event/EventCommand.hpp"
#include "morgana/domain/event/EventDefinition.hpp"
#include "morgana/domain/event/QuestModels.hpp"
#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/game/GameSchedule.hpp"
#include "morgana/domain/game/GameTimeAndFarming.hpp"
#include "morgana/domain/game/GameWorldSystems.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"
#include "morgana/domain/map/MapDefinition.hpp"
#include "morgana/domain/map/TilesetAndAutotile.hpp"
#include "morgana/domain/map/WorldLayoutAndTownGates.hpp"
#include "morgana/domain/script/ScriptEffect.hpp"
#include "morgana/domain/script/ScriptRuntime.hpp"
#include "morgana/domain/sim/KinematicBody.hpp"
#include "morgana/domain/sim/OptionalModules.hpp"
#include "morgana/domain/sim/RandomSource.hpp"
#include "morgana/domain/sim/SimAuxModels.hpp"
#include "morgana/domain/sim/SimRules.hpp"
#include "morgana/domain/sim/SystemSeams.hpp"
#include "morgana/domain/sim/WorldEvents.hpp"
#include "morgana/domain/spatial/GridPathfinder.hpp"

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace morgana::domain::sim {

struct ReachNpc {
    entity::MapNpcInstance npc;
    int shiftTilesX = 0;
    int shiftTilesY = 0;
};

struct ReachItem {
    int sourceMapId = 0;
    entity::MapGroundItem item;
    int shiftTilesX = 0;
    int shiftTilesY = 0;
};

struct KernelSystemDelegates {
    std::function<bool(WorldSimulation&, const entity::CharacterState&, std::string_view)> canEnterHome;
    std::function<void(WorldSimulation&, std::string_view, std::vector<WorldSimulationEvent>&)> fireMapEntryEvents;
    std::function<void(WorldSimulation&, const entity::CharacterState&, int, std::vector<WorldSimulationEvent>&)> checkQuestVisitMap;
    std::function<void(WorldSimulation&, std::string_view, int, int, int, int, int, std::vector<WorldSimulationEvent>&)> fireRegionEvents;
    std::function<void(WorldSimulation&, std::string_view, event::CommonEventTrigger, std::vector<WorldSimulationEvent>&, const std::function<bool(std::string_view)>&)> fireCommonEvents;
    std::function<void(WorldSimulation&, std::string_view, int, const std::vector<event::EventCommand>&, std::vector<WorldSimulationEvent>&)> executeEventCommands;
    std::function<bool(WorldSimulation&, const entity::CharacterState&, const event::EventDefinition&, std::vector<WorldSimulationEvent>&)> runTouchEvent;
    std::function<void(WorldSimulation&, std::vector<WorldSimulationEvent>&)> tickEventWaits;
    std::function<void(WorldSimulation&, std::vector<WorldSimulationEvent>&)> tickTimedCommonEvents;
    std::function<void(WorldSimulation&, std::vector<WorldSimulationEvent>&)> tickExtendedMapEvents;
    std::function<void(WorldSimulation&, std::vector<WorldSimulationEvent>&)> tickNpcs;
    std::function<void(WorldSimulation&, std::vector<WorldSimulationEvent>&)> tickHealthOrbs;
    std::function<void(WorldSimulation&, std::string_view, std::vector<WorldSimulationEvent>&)> finishPendingEventsOnDisconnect;
    std::function<entity::CharacterState(WorldSimulation&, const entity::CharacterState&)> withRestedPoolFromAbsence;
    std::function<entity::CharacterState(WorldSimulation&, const entity::CharacterState&, std::vector<WorldSimulationEvent>&)> resolveOfflineTrainingOnLogin;
    std::function<entity::CharacterState(WorldSimulation&, const entity::CharacterState&)> stampTrainingLogout;
    std::function<std::vector<WorldSimulationEvent>(WorldSimulation&, std::string_view)> releaseGhost;
    std::function<std::vector<WorldSimulationEvent>(WorldSimulation& sim, const script::ScriptEffect&)> applyScriptEffect;
    std::function<void(WorldSimulation&, std::string_view, float, float)> setKinematicInput;
    std::function<void(WorldSimulation&, std::string_view, bool)> requestKinematicJump;
    std::function<bool(WorldSimulation&)> hasActivePhysics;
    std::function<bool(WorldSimulation&)> isSideViewPhysics;
    std::function<std::unique_ptr<script::ScriptWorldView>(WorldSimulation&)> makeScriptWorldView;
    std::function<void(WorldSimulation&, std::string_view, event::QuestObjectiveType, int, int, std::vector<WorldSimulationEvent>&)> advanceQuestProgress;
    std::function<void(WorldSimulation&, const entity::CharacterState&, spatial::TileCoord, int, std::vector<WorldSimulationEvent>&, int)> harvestResourceAt;
    std::function<void(WorldSimulation&, std::string_view, int, std::vector<WorldSimulationEvent>&, const entity::MapNpcInstance*)> onActionCombatHitLanded;
    std::function<bool(WorldSimulation&, const entity::CharacterState&, const entity::WorldObject&, int, std::vector<WorldSimulationEvent>&)> worldObjectStrike;
    std::function<int(WorldSimulation&, const entity::CharacterState&)> worldObjectPlainHitDamage;
    std::function<void(WorldSimulation&, std::string_view, const entity::CharacterState&, std::vector<WorldSimulationEvent>&)> onBountyPlayerKilled;
};

class WorldSimulation {
public:
    static constexpr int64_t kDefaultSeed = 0xFADE2026LL;

    WorldSimulation(
        std::unique_ptr<RandomSource> rng,
        game::CompiledGame game,
        std::unique_ptr<script::ScriptRuntime> scripts = nullptr,
        std::unique_ptr<combat::CombatModule> combat = nullptr,
        int64_t worldEpochTicks = 0
    );

    explicit WorldSimulation(game::CompiledGame game);

    std::unique_ptr<RandomSource> rng;
    game::CompiledGame game;
    std::unique_ptr<script::ScriptRuntime> scripts;
    std::unique_ptr<combat::CombatModule> combat;
    int64_t worldEpochTicks = 0;
    int64_t currentTick = 0;
    int64_t entitySeq = 1;
    int nextSwarmId = 1;
    int nextInstanceId = MapInstances::kFirstId;
    int nextArenaMatchId = 1;
    int64_t wallClockMillis = 0;
    int64_t scheduleCursorMillis = 0;
    const game::ScheduleCalendar* scheduleCalendar = &game::UtcScheduleCalendar::instance();
    int autorunDepth = 0;
    int commonEventDepth = 0;

    InstanceSettings instanceSettings;
    ModuleFlags modules;
    KernelSystemDelegates delegates;
    map::WorldLayout layout{std::vector<map::MapDefinition>{}};

    std::map<int, map::MapDefinition> maps;
    std::map<int, content::ClassDefinition> classes;
    std::map<int, item::ItemDefinition> items;
    std::map<int, content::NpcDefinition> npcs;
    std::map<int, content::SpellDefinition> spells;
    std::map<int, content::ShopDefinition> shops;
    std::map<int, content::ResourceDefinition> resources;
    std::map<int, content::RecipeDefinition> recipes;
    std::map<int, event::QuestDefinition> quests;
    std::map<int, event::EventDefinition> events;
    std::map<int, event::CommonEventDefinition> commonEvents;
    std::map<int, content::AnimationDefinition> animations;
    std::map<int, content::ActionSkillDefinition> actionSkills;
    std::map<int, content::WeaponSetDefinition> weaponSets;
    std::map<int, map::TilesetDefinition> tilesets;

    std::map<int, std::vector<entity::HealthOrb>> healthOrbs;
    std::map<std::string, combat::ActionState> actionStates;
    std::map<std::string, std::map<std::string, std::string>> scriptState;
    std::map<std::string, bool> worldSwitches;
    std::map<std::string, int> worldVariables;
    std::map<std::string, std::string> worldStringVariables;
    std::map<int, map::WeatherType> mapWeatherOverrides;

    std::map<std::string, entity::CharacterState> players;
    std::map<std::string, int64_t> lastPvpCombatTick;
    std::map<std::string, int64_t> lastJumpTickByPlayer;
    std::map<std::string, int64_t> lastHarvestTick;
    std::map<int, std::vector<entity::MapNpcInstance>> mapNpcs;
    std::map<int, std::vector<entity::MapGroundItem>> mapGroundItems;
    std::map<int, std::vector<entity::MapProjectile>> mapProjectiles;
    std::map<int, std::vector<SwarmEntity>> mapSwarms;
    std::map<int, std::map<spatial::TileCoord, entity::MapResourceState>> mapResources;
    std::map<int, std::map<spatial::TileCoord, int64_t>> unlockedDoors;

    std::map<std::string, entity::PartyState> parties;
    std::map<int, MapInstance> instances;
    std::map<std::string, std::string> pendingPartyInvites;
    std::map<std::string, entity::GuildDocument> guilds;
    std::map<std::string, Stall> stalls;
    std::map<std::string, int64_t> bounties;
    std::map<int, game::TurnState> turnStates;
    std::map<std::string, KinematicBody> physicsBodies;
    std::map<std::string, game::DungeonRunState> activeRuns;
    std::map<std::string, int64_t> customRunSeeds;
    std::map<std::string, ReturnPortal> returnPortals;
    std::map<std::string, std::vector<std::string>> pendingBoonOffers;
    GuildWarState guildWar;
    std::map<std::string, ArenaTicket> arenaQueue;
    std::map<int, ArenaMatch> arenaMatches;
    std::map<std::string, entity::TradeSessionState> tradeSessions;
    std::map<std::string, CraftingAnchor> craftingAnchors;
    std::map<std::string, ShopSession> shopSessions;
    std::map<std::string, ShopBuybackList> shopBuybacks;
    std::map<std::string, PendingDialogue> pendingDialogues;
    std::map<std::string, PendingEventWait> pendingEventWaits;
    std::map<std::string, PendingTextInput> pendingTextInputs;

    std::map<int, std::map<int, map::MapCell>> tileOriginals;
    std::map<int, std::map<std::string, entity::WorldObject>> worldObjects;
    std::map<int, std::map<int64_t, std::string>> worldObjectTiles;
    std::map<int, std::map<std::string, std::set<std::string>>> worldObjectsByKind;
    std::set<int> dirtyWorldObjectMaps;
    std::map<std::string, entity::OwnedHome> homes;
    std::set<std::string> dirtyHomeOwners;
    std::map<std::string, int64_t> scheduleLastFired;
    std::map<std::string, game::ScheduledOneShot> scheduleOneShots;
    std::map<int, int64_t> mapNavVersion;
    std::map<FlowFieldCacheKey, spatial::FlowField> flowFieldCache;
    std::vector<FlowFieldCacheKey> flowFieldOrder;
    std::map<std::string, CachedNpcPath> npcPathCache;
    std::map<std::string, std::vector<std::pair<spatial::WorldPosition, spatial::WorldPosition>>> borderGhosts;
    std::deque<EventTraceEntry> eventTraceBuffer;
    std::optional<std::string> lastExtendedClockPhase;

    std::function<void(std::string_view, const std::function<void()>&)> tickProfiler;

    // ADR 0018 seam registries
    std::vector<std::shared_ptr<SystemObject>> systems;
    std::vector<EventCommandHandler*> eventCommandHandlers;
    std::vector<RequirementGate*> requirementGates;
    std::vector<TickParticipant*> tickParticipants;
    std::vector<CombatArbiter*> combatArbiters;
    std::vector<KillObserver*> killObservers;
    std::vector<BossObserver*> bossObservers;
    std::vector<ActionGate*> actionGates;
    std::vector<ActivityInterrupter*> activityInterrupters;
    std::vector<CombatObserver*> combatObservers;
    std::vector<MonsterBehavior*> monsterBehaviors;
    std::vector<WarpRouter*> warpRouters;
    std::vector<ChatCommandHandler*> chatCommandHandlers;
    std::vector<ItemUseHandler*> itemUseHandlers;
    std::vector<WallClockListener*> wallClockListeners;
    std::vector<ScheduleHandler*> scheduleHandlers;
    std::vector<WorldObjectGate*> worldObjectGates;
    std::vector<StanceForcer*> stanceForcers;
    std::vector<WorldObjectDamageGate*> worldObjectDamageGates;
    std::vector<WorldObjectInteraction*> worldObjectInteractions;
    std::vector<WorldObjectObserver*> worldObjectObservers;
    std::vector<WorldObjectTickHandler*> worldObjectTickHandlers;
    std::vector<TileWorkGate*> tileWorkGates;
    std::vector<GroundInteraction*> groundInteractions;
    std::vector<TileEntryObserver*> tileEntryObservers;
    std::vector<NpcInteraction*> npcInteractions;

    // Core identity / clock / rules
    int64_t effectiveWorldTick() const noexcept { return worldEpochTicks + currentTick; }
    int64_t entitySeqSnapshot() const noexcept { return entitySeq; }
    std::string nextId(std::string_view prefix);
    void hotSwapGameRules(game::CompiledGame updated) { game = std::move(updated); }
    std::optional<game::ClockTime> clockNow() const;

    // Seams & system status
    void install(const std::shared_ptr<SystemObject>& system);
    bool systemOn(std::string_view key) const;
    const script::ScriptPluginManifest* pluginReplacing(std::string_view key) const;
    bool pluginRunning(const script::ScriptPluginManifest& plugin) const;
    bool isOn(const SystemObject* system) const;
    std::vector<SystemStatus> systemStatus() const;

    std::optional<std::string> tileWorkRefusal(std::string_view characterId, int mapId, int tileX, int tileY);
    bool runGroundInteraction(const entity::CharacterState& player, int mapId, int tileX, int tileY, std::vector<WorldSimulationEvent>& out);
    bool runNpcTalk(const entity::CharacterState& player, const entity::MapNpcInstance& npc, const content::NpcDefinition& def, std::vector<WorldSimulationEvent>& out);
    void notifyWorldObject(const entity::WorldObject& obj, WorldObjectChange change, std::string_view reason, std::vector<WorldSimulationEvent>& out);
    void notifyWallClock(int64_t nowMillis, std::vector<WorldSimulationEvent>& out);
    void notifySchedule(const ScheduleTrigger& trigger, std::vector<WorldSimulationEvent>& out);
    void tickSystems(TickStage stage, std::vector<WorldSimulationEvent>& out);
    std::optional<bool> arbitratedMayFight(const entity::CharacterState& attacker, const entity::CharacterState& defender);
    std::optional<entity::CharacterState> arbitratedDeath(const entity::CharacterState& player, std::vector<WorldSimulationEvent>& out);
    bool hitOnNpcTakenOver(const entity::CharacterState& attacker, const entity::MapNpcInstance& npc, const content::NpcDefinition& npcDef, int damage, std::vector<WorldSimulationEvent>& out);
    void notifyKillReward(const entity::CharacterState& killer, int64_t xpReward, std::vector<WorldSimulationEvent>& out);
    bool actionBlocked(std::string_view characterId, PlayerActivity activity);
    void interruptActivities(std::string_view characterId, std::vector<WorldSimulationEvent>& out);
    void afterAttack(std::string_view attackerId, std::vector<WorldSimulationEvent>& out);
    void afterSkillHit(std::string_view attackerId, const script::ScriptSkillHit& hit, std::vector<WorldSimulationEvent>& out);
    entity::CharacterState afterStruck(const entity::CharacterState& victim, std::vector<WorldSimulationEvent>& out);
    bool runChatCommand(const entity::CharacterState& player, const std::vector<std::string>& parts, std::vector<WorldSimulationEvent>& out);
    bool runItemUse(const entity::CharacterState& player, int slotIndex, const item::ItemDefinition& item, std::vector<WorldSimulationEvent>& out);
    bool runSystemCommand(std::string_view characterId, const event::EventCommand& cmd, std::vector<WorldSimulationEvent>& out);
    std::optional<std::string> spellRefusal(const entity::CharacterState& player, const content::SpellDefinition& spell);
    std::optional<std::string> itemRefusal(const entity::CharacterState& player, const item::ItemDefinition& item);
    const map::MapDefinition* routedMap(const entity::CharacterState& player, const map::MapDefinition& target, int tileX, int tileY, std::vector<WorldSimulationEvent>& out);
    void beforeMonstersOf(int mapId, const std::vector<entity::MapNpcInstance>& monsters, std::vector<WorldSimulationEvent>& out);
    bool monsterHoldsStill(const entity::MapNpcInstance& npc, const content::NpcDefinition& def);
    entity::MapNpcInstance stepMonster(const entity::MapNpcInstance& npc, const content::NpcDefinition& def, const map::MapDefinition& map, std::vector<WorldSimulationEvent>& out);
    std::optional<game::EnemyVariantDefinition> adjustedVariant(const entity::MapNpcInstance& npc, const std::optional<game::EnemyVariantDefinition>& base);
    entity::MapNpcInstance retargetMonster(const entity::MapNpcInstance& npc);
    entity::MapNpcInstance tauntedMonster(const entity::MapNpcInstance& npc, const entity::CharacterState& taunter);
    std::optional<entity::MapNpcInstance> monsterHit(const entity::MapNpcInstance& npc, const entity::CharacterState& attacker, int damage);
    void afterHealed(const entity::CharacterState& healer, const entity::CharacterState& healed, int amount);
    bool monsterMayBeElite(const content::NpcDefinition& def);
    int64_t monsterKillLockout(const content::NpcDefinition& def);

    // Core helpers & tick
    void profile(std::string_view section, const std::function<void()>& block) const;
    WorldSimulationEvent tellPlayer(const entity::CharacterState& player, std::string text, std::optional<std::string> notice = std::nullopt) const;
    std::vector<WorldSimulationEvent> stepTick(int deltaMs = 50);
    std::vector<WorldSimulationEvent> advanceWallClock(int64_t nowMillis);
    std::vector<WorldSimulationEvent> jumpTo(std::string_view characterId, int targetX, int targetY);
    std::vector<WorldSimulationEvent> setPkMode(std::string_view characterId, entity::PkMode mode);
    bool canAttackPlayer(const entity::CharacterState& attacker, const entity::CharacterState& defender);
    bool inPvpCombat(std::string_view characterId, int64_t withinTicks) const;
    void setMapWeatherOverride(int mapId, std::optional<map::WeatherType> weather);
    std::pair<map::WeatherType, float> effectiveWeatherAt(int mapId) const;
    WorldSnapshot captureSnapshot() const;
    void restoreSnapshot(const WorldSnapshot& snapshot);
    std::optional<entity::CharacterState> equipUltimateSkill(std::string_view characterId, int skillId);
    entity::CharacterState withBuildVitals(const entity::CharacterState& before, const entity::CharacterState& after) const;
    const game::GuildLevelDefinition* guildLevelPerks(const entity::CharacterState& player) const;
    std::vector<WorldSimulationEvent> issueUnitOrder(
        std::string_view characterId, const std::vector<std::string>& entityIds,
        std::string_view action, int tileX, int tileY, std::string_view targetEntityId = ""
    );
    bool cancelSchedule(std::string_view id) { return scheduleOneShots.erase(std::string(id)) > 0; }
    void recordEventTrace(EventTraceEntry entry);

    // Lifecycle & maps
    int populationPercent(int mapId) const;
    int despawnNpcs(int mapId, int npcId = 0, std::vector<WorldSimulationEvent>* out = nullptr);
    bool spawnScriptNpc(const script::effect::SpawnNpc& eff, std::vector<WorldSimulationEvent>& out);
    bool resetMapRuntime(int mapId, std::vector<WorldSimulationEvent>* out = nullptr);
    void registerMap(const map::MapDefinition& map);
    bool setTileCell(int mapId, int x, int y, const map::MapCell& cell, std::vector<WorldSimulationEvent>* out = nullptr);
    bool restoreTile(int mapId, int x, int y, std::vector<WorldSimulationEvent>* out = nullptr);
    void restoreAllTiles(int mapId, std::vector<WorldSimulationEvent>* out = nullptr);
    std::optional<map::MapCell> authoredCell(int mapId, int x, int y) const;
    bool isTileEdited(int mapId, int x, int y) const;
    std::optional<map::MapDefinition> authoredMap(int mapId) const;
    std::map<int, std::map<int, map::MapCell>> tileEditsSnapshot() const;
    void relinkWorld();
    std::optional<game::EnemyVariantDefinition> rolledVariant(const entity::MapNpcInstance& npc) const;
    std::optional<game::EnemyVariantDefinition> npcVariant(const entity::MapNpcInstance& npc) const;
    int npcLevelShift(const entity::MapNpcInstance& npc) const;
    std::optional<game::EnemyVariantDefinition> rollVariantForNpc(const content::NpcDefinition* npcDef);
    std::map<std::string, stats::VitalState> spawnVitalsForNpc(
        const content::NpcDefinition* npcDef,
        const std::optional<game::EnemyVariantDefinition>& variant = std::nullopt,
        const std::optional<entity::NpcScale>& scale = std::nullopt
    ) const;
    void syncMapNpcSpawns(const map::MapDefinition& map);
    void syncMapResourceNodes(const map::MapDefinition& map);
    std::vector<WorldSimulationEvent> spawnOrUpdatePlayer(const entity::CharacterState& character);
    std::vector<WorldSimulationEvent> removePlayer(std::string_view characterId);
    entity::CharacterState withTimersFromThisClock(const entity::CharacterState& character) const;

    // World objects, instances & map lifecycle
    const entity::WorldObject* worldObject(std::string_view id) const;
    const entity::WorldObject* worldObjectAt(int mapId, int tileX, int tileY) const;
    std::vector<entity::WorldObject> worldObjectsOfKind(int mapId, std::string_view kind) const;
    std::vector<entity::WorldObject> worldObjectsOn(int mapId) const;
    bool isTileBlockedByObject(int mapId, int tileX, int tileY) const;
    std::vector<spatial::TileCoord> objectFootprint(const entity::WorldObject& obj) const;
    void storeWorldObject(const entity::WorldObject& obj);
    void eraseWorldObject(const entity::WorldObject& obj);
    void loadWorldObjects(const std::vector<entity::WorldObject>& objects);
    void loadHomes(const std::vector<entity::OwnedHome>& loaded);
    static int64_t tileKey(int x, int y) noexcept;
    int contentMapId(int mapId) const;
    std::map<int, map::MapDefinition> contentMaps() const;
    std::optional<entity::CharacterState> warpedPlayer(
        const entity::CharacterState& player, int targetMapId, int tileX, int tileY,
        spatial::Direction direction, std::vector<WorldSimulationEvent>& out
    );
    entity::CharacterState positionAfterLogin(const entity::CharacterState& saved) const;
    spatial::WorldPosition outsidePosition(const entity::CharacterState& character) const;
    std::vector<WorldSimulationEvent> ejectFromGuildHall(std::string_view characterId);
    void tickInstances(std::vector<WorldSimulationEvent>& out);
    void closeInstance(int mapId);
    bool isStandable(int mapId, int x, int y) const;
    std::vector<WorldSimulationEvent> settlePlayersOn(int mapId, int maxRadius = 12);
    bool unloadContentMap(int mapId, std::vector<WorldSimulationEvent>& out);

    // Pathfinding & NPC footprints
    void bumpMapNavVersion(int mapId);
    void clearMapNavCaches(int mapId);
    std::pair<int, int> npcFootprint(const entity::MapNpcInstance& npc) const;
    bool npcOccupiesTile(const entity::MapNpcInstance& npc, int x, int y) const;
    std::pair<float, float> npcBodyCenterPixels(const entity::MapNpcInstance& npc, int tileSize) const;
    float npcHitRadiusBonus(const entity::MapNpcInstance& npc, int tileSize) const;
    bool canNpcOccupyFootprint(
        const map::MapDefinition& map, spatial::TileCoord from, int anchorX, int anchorY,
        int w, int h, spatial::Direction dir, std::optional<std::string_view> ignoreNpcInstanceId = std::nullopt
    ) const;
    bool canTraverseForPath(
        const map::MapDefinition& map, spatial::TileCoord from, spatial::TileCoord to, spatial::Direction dir,
        bool isNpc = false, bool ignoreEntities = false, bool ignoreObjects = false,
        std::optional<std::string_view> ignoreNpcInstanceId = std::nullopt,
        std::optional<spatial::TileCoord> targetTile = std::nullopt,
        int maxClimb = 8, int maxDrop = 8
    ) const;
    spatial::PathResult findTilePath(
        int mapId, spatial::TileCoord from, spatial::TileCoord to,
        int maxNodes = spatial::GridPathfinder::kDefaultMaxNodes,
        bool allowDiagonal = false, int stopDistance = 0,
        bool ignoreEntities = false, bool ignoreObjects = false,
        int maxClimb = 8, int maxDrop = 8,
        bool useTerrainCost = false, const std::map<std::string, int>& terrainCosts = {}
    ) const;
    std::vector<std::pair<spatial::TileCoord, int>> reachableTilesFor(
        int mapId, spatial::TileCoord from, int maxSteps,
        bool allowDiagonal = false, bool ignoreEntities = false, bool ignoreObjects = false,
        int maxClimb = 8, int maxDrop = 8,
        bool useTerrainCost = false, const std::map<std::string, int>& terrainCosts = {}
    ) const;
    std::optional<spatial::FlowField> flowFieldFor(
        int mapId, const std::vector<spatial::TileCoord>& goals,
        int maxRange = spatial::GridPathfinder::kDefaultFlowMaxRange
    );
    std::optional<spatial::TileCoord> nextNpcPathStep(
        const entity::MapNpcInstance& npc, const map::MapDefinition& map,
        spatial::TileCoord targetTile, int maxNodes, int repathTicks
    );

    // Cross-border seamless helpers
    bool isHostileNpc(const entity::MapNpcInstance& npc) const;
    bool mayFlyOver(const map::MapDefinition& map) const;
    std::vector<ReachNpc> hostileNpcsInReach(int mapId, int originX, int originY, int reachTiles) const;
    std::optional<entity::CharacterState> ghostOf(const entity::CharacterState& p, int toMapId);
    std::optional<entity::CharacterState> playerOnOrNear(int mapId, std::string_view id);
    std::vector<entity::CharacterState> playersOnOrNear(int mapId);
    void restoreBorderGhosts();
    void fixBorderGhostEvents(std::vector<WorldSimulationEvent>& out, size_t from);
    const map::MapCell* cellThrough(const map::MapDefinition& map, int tx, int ty) const;
    bool walkableThrough(const map::MapDefinition& map, spatial::TileCoord from, spatial::TileCoord to, spatial::Direction dir, bool isNpc) const;
    bool bodyAtTileThrough(const map::MapDefinition& map, int tx, int ty, bool includePlayers = true) const;
    void settleBorderCrossings(std::vector<WorldSimulationEvent>& out);
    std::optional<std::pair<float, float>> pixelShiftToMap(const entity::CharacterState& p, int mapId) const;
    bool isOnOrNearMap(const entity::CharacterState& p, int mapId) const;
    std::vector<ReachItem> groundItemsInReach(int mapId, int tx, int ty, int range) const;
    std::optional<int> tileDistanceAcross(const entity::CharacterState& a, const entity::CharacterState& b) const;

    // Movement
    bool moveAllowedNow(std::string_view characterId, spatial::MovementMode mode) const;
    std::vector<WorldSimulationEvent> movePlayer(
        std::string_view characterId, spatial::Direction direction,
        spatial::MovementMode mode = spatial::MovementMode::GRID_LOCKED,
        float deltaPixelsX = 0.0f, float deltaPixelsY = 0.0f
    );
    std::vector<WorldSimulationEvent> movePlayerImpl(
        std::string_view characterId, spatial::Direction direction,
        spatial::MovementMode mode, float deltaPixelsX, float deltaPixelsY
    );
};

std::optional<spatial::Direction> stepDirection(float dx, float dy) noexcept;

} // namespace morgana::domain::sim
