package com.morgana.domain.sim

import com.morgana.domain.entity.*
import com.morgana.domain.map.*
import com.morgana.domain.content.*
import com.morgana.domain.game.*

import com.morgana.domain.systems.*
import com.morgana.domain.combat.CombatModule
import com.morgana.domain.event.*
import com.morgana.domain.item.EquipmentSlot
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.MovementMode
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.spatial.TileCoord
import com.morgana.domain.stats.VitalState
import com.morgana.domain.script.NoOpScriptRuntime
import com.morgana.domain.script.ScriptRuntime
import com.morgana.domain.script.ScriptWorldView
import com.morgana.domain.script.ScriptEffect

/**
 * Pure, deterministic 20 TPS (50ms) authoritative ORPG simulation engine.
 * Free of any network, database, filesystem, or LibGDX UI dependencies.
 */
class WorldSimulation(
    val rng: RandomSource = SeededRandomSource(0xFADE2026L),
    var game: CompiledGame,
    val scripts: ScriptRuntime = NoOpScriptRuntime(),
    var combat: CombatModule = CombatModule.forId(game.definition.combat.module),
    /** Total simulation ticks elapsed across previous server runs. */
    var worldEpochTicks: Long = 0L
) {
    /** Volatile so network threads (packet limiting) can read it while the tick thread advances it. */
    @Volatile
    var currentTick: Long = 0L
        internal set

    /** Total elapsed simulation ticks across the lifetime of the world (epoch + current run). */
    fun effectiveWorldTick(): Long = worldEpochTicks + currentTick

    /** Swaps runtime-safe [CompiledGame] rules (tuning, farming, worldObjects, hud, ui, metadata) without a restart. */
    fun hotSwapGameRules(updated: CompiledGame) {
        game = updated
    }

    internal var entitySeq: Long = 1L

    val maps: MutableMap<Int, MapDefinition> = linkedMapOf()
    val classes: MutableMap<Int, ClassDefinition> = linkedMapOf()
    val items: MutableMap<Int, ItemDefinition> = linkedMapOf()
    val npcs: MutableMap<Int, NpcDefinition> = linkedMapOf()
    val spells: MutableMap<Int, SpellDefinition> = linkedMapOf()
    val shops: MutableMap<Int, ShopDefinition> = linkedMapOf()
    val resources: MutableMap<Int, ResourceDefinition> = linkedMapOf()
    val recipes: MutableMap<Int, RecipeDefinition> = linkedMapOf()
    val quests: MutableMap<Int, QuestDefinition> = linkedMapOf()
    val events: MutableMap<Int, EventDefinition> = linkedMapOf()
    val commonEvents: MutableMap<Int, CommonEventDefinition> = linkedMapOf()
    val animations: MutableMap<Int, AnimationDefinition> = linkedMapOf()
    /** Action-combat skills and the weapon sets (combo graphs) over them; read by an action combat module (ADR 0017). */
    /** Health orbs lying on each map (not saved: they fade in seconds). */
    val healthOrbs: MutableMap<Int, MutableList<com.morgana.domain.entity.HealthOrb>> = linkedMapOf()

    val actionSkills: MutableMap<Int, ActionSkillDefinition> = linkedMapOf()
    val weaponSets: MutableMap<Int, WeaponSetDefinition> = linkedMapOf()
    /** Tileset documents (what each sheet's tiles are). Read by scripts (tile tags, `register.on_enter_tile`), so part of a replay's content fingerprint. */
    val tilesets: MutableMap<Int, TilesetDefinition> = linkedMapOf()

    /**
     * Each character's action-combat state (skill in progress, buffered input, cooldowns), kept by `ActionCombatModule`. Sorted by id
     * so it hashes the same however it was filled. Not saved: it is rebuilt from play.
     */
    val actionStates: java.util.TreeMap<String, com.morgana.domain.combat.ActionState> = java.util.TreeMap()

    /**
     * State kept for scripts between hook calls (see [ScriptEffect.SetState]): an action-combat skill in progress, a
     * buffered input. Sorted by key so it hashes the same however it was filled. Not saved: it is rebuilt from play.
     */
    val scriptState: java.util.TreeMap<String, Map<String, String>> = java.util.TreeMap()

    /** Whole-world event switches and numbers shared across all players and persisted across restarts. */
    val worldSwitches: MutableMap<String, Boolean> = linkedMapOf()
    val worldVariables: MutableMap<String, Int> = linkedMapOf()
    val worldStringVariables: MutableMap<String, String> = linkedMapOf()

    /** Optional per-map weather overrides (empty by default so existing replays remain identical). */
    val mapWeatherOverrides: MutableMap<Int, WeatherType> = linkedMapOf()

    /** Sets or clears a live weather override for [mapId] without altering map content files. */
    fun setMapWeatherOverride(mapId: Int, weather: WeatherType?) = setMapWeatherOverrideImpl(mapId, weather)

    /** Returns the active weather type and intensity for [mapId], honoring live overrides first. */
    fun effectiveWeatherAt(mapId: Int): Pair<WeatherType, Float> = effectiveWeatherAtImpl(mapId)

    val players: MutableMap<String, CharacterState> = linkedMapOf()

    /**
     * The tick at which each character last dealt or took player-versus-player damage. Not saved and not part of the state hash
     * (it is recomputed from the inputs); the server reads it to decide whether a disconnect counts as leaving a fight.
     */
    val lastPvpCombatTick: MutableMap<String, Long> = HashMap()

    /** Whether [characterId] dealt or took PvP damage within the last [withinTicks] ticks. */
    fun inPvpCombat(characterId: String, withinTicks: Long): Boolean = inPvpCombatImpl(characterId, withinTicks)
    val mapNpcs: MutableMap<Int, MutableList<MapNpcInstance>> = linkedMapOf()
    val mapGroundItems: MutableMap<Int, MutableList<MapGroundItem>> = linkedMapOf()
    val mapProjectiles: MutableMap<Int, MutableList<MapProjectile>> = linkedMapOf()
    val mapResources: MutableMap<Int, MutableMap<TileCoord, MapResourceState>> = linkedMapOf()
    val unlockedDoors: MutableMap<Int, MutableMap<TileCoord, Long>> = linkedMapOf()

    val parties: MutableMap<String, PartyState> = linkedMapOf()

    /** Open instances of instanced maps, by the copy's map id (see [MapInstances]). Not saved: they close on restart. */
    val instances: MutableMap<Int, MapInstance> = linkedMapOf()

    /** Next id for a new instance; ids are never reused within a run. */
    internal var nextInstanceId: Int = MapInstances.FIRST_ID

    /** Limits for instances; set from `server.json` before ticking. */
    var instanceSettings: InstanceSettings = InstanceSettings()
    val pendingPartyInvites: MutableMap<String, String> = linkedMapOf() // targetCharId -> partyId
    val guilds: MutableMap<String, GuildDocument> = linkedMapOf()

    /** Player stalls by seller character id (see `StallDefinition`); in memory only, a stall closes when its seller leaves. */
    val stalls: MutableMap<String, Stall> = linkedMapOf()

    /** Active player bounties (`characterId -> currency amount`), claimed on PvP kills. */
    val bounties: MutableMap<String, Long> = linkedMapOf()

    /** Active turn/phase state per map (`TurnSystem`). Empty by default so existing replay hashes stay identical. */
    val turnStates: MutableMap<Int, com.morgana.domain.game.TurnState> = linkedMapOf()

    /** Active dungeon runs keyed by instance owner key (`party:<id>` or `solo:<charId>`). Not saved; hashed when non-empty. */
    val activeRuns: MutableMap<String, com.morgana.domain.game.DungeonRunState> = linkedMapOf()

    /** Optional per-character custom seeds set via `/seed` for the next generated floor. Not saved; hashed when non-empty. */
    val customRunSeeds: MutableMap<String, Long> = linkedMapOf()

    /** Active two-way return portals keyed by instance owner key (`party:<id>` or `solo:<charId>`). Not saved; hashed when non-empty. */
    val returnPortals: MutableMap<String, ReturnPortal> = linkedMapOf()

    /** Active `/boon offer` choices per character id. Not saved; hashed when non-empty. */
    val pendingBoonOffers: MutableMap<String, List<String>> = linkedMapOf()

    /** The running Guild War, if any (see `GuildWarDefinition`). */
    val guildWar: GuildWarState = GuildWarState()

    /** Players waiting for an arena match, in the order they joined (see `ArenaDefinition`). */
    val arenaQueue: MutableMap<String, ArenaTicket> = linkedMapOf()

    /** Arena fights in progress by match id. */
    val arenaMatches: MutableMap<Int, ArenaMatch> = linkedMapOf()
    internal var nextArenaMatchId: Int = 1
    val tradeSessions: MutableMap<String, TradeSessionState> = linkedMapOf()

    /** Where each player last opened a crafting station (transient, never persisted). See [CraftingAnchor]. */
    val craftingAnchors: MutableMap<String, CraftingAnchor> = linkedMapOf()

    /** The shop each player has open (see [ShopSession]); transient like [craftingAnchors], cleared at logout. */
    val shopSessions: MutableMap<String, ShopSession> = linkedMapOf()

    /** What each player has sold to the shop they have open and can buy back (see [ShopBuybackList]); transient, cleared at logout. */
    val shopBuybacks: MutableMap<String, ShopBuybackList> = linkedMapOf()

    /** The dialogue each player's event is waiting on (transient, never persisted). See [PendingDialogue]. */
    val pendingDialogues: MutableMap<String, PendingDialogue> = linkedMapOf()

    /** The wait timer each player's event is paused on (transient, never persisted). See [PendingEventWait]. */
    val pendingEventWaits: MutableMap<String, PendingEventWait> = linkedMapOf()

    /** The text-input prompt each player's event is waiting on (transient, never persisted). See [PendingTextInput]. */
    val pendingTextInputs: MutableMap<String, PendingTextInput> = linkedMapOf()

    /** Last tick each player swung at a resource node, used to rate-limit harvesting/mining. */
    internal val lastHarvestTick: MutableMap<String, Long> = linkedMapOf()

    /** Nesting depth of map-entry (autorun) events, guarding against warp loops. */
    internal var autorunDepth: Int = 0

    /** Nesting depth of automatic common events (login / level-up / timer), guarding against recursive triggers. */
    internal var commonEventDepth: Int = 0

    /** Current entity id counter, exposed read-only for replay state hashing. */
    fun entitySeqSnapshot(): Long = entitySeq

    internal fun nextId(prefix: String): String = "$prefix-${entitySeq++}"

    /** Which optional modules are switched off (default: none). Set before ticking; see [OptionalModule]. */
    var modules: ModuleFlags = ModuleFlags.ALL_ENABLED

    /**
     * The systems installed in this world, in install order (see [install]). The kernel never names a system: it asks the seam
     * lists below, which [install] fills from whatever seams each system implements.
     */
    val systems: MutableList<Any> = mutableListOf()

    /** Systems that carry out event commands that are theirs, asked in order until one takes the command ([EventCommandHandler]). */
    val eventCommandHandlers: MutableList<EventCommandHandler> = mutableListOf()

    /** Systems that may refuse a character the use of a spell or item, asked after the kernel's own checks ([RequirementGate]). */
    val requirementGates: MutableList<RequirementGate> = mutableListOf()

    /** Systems that run every tick, in install order within a [TickStage] ([TickParticipant]). */
    val tickParticipants: MutableList<TickParticipant> = mutableListOf()

    /** Systems with a say in who may fight, what a death means and how hits on monsters land ([CombatArbiter]). */
    val combatArbiters: MutableList<CombatArbiter> = mutableListOf()

    /** Systems that share in what a player earns by a kill ([KillObserver]). */
    val killObservers: MutableList<KillObserver> = mutableListOf()

    /** Systems told when a boss changes phase or enrages ([BossObserver]). */
    val bossObservers: MutableList<BossObserver> = mutableListOf()

    /** Systems that can stop a character doing something for now ([ActionGate]). */
    val actionGates: MutableList<ActionGate> = mutableListOf()

    /** Systems that wind down when a character is pulled away from what they were doing ([ActivityInterrupter]). */
    val activityInterrupters: MutableList<ActivityInterrupter> = mutableListOf()

    /** Systems that react to the blows of a fight ([CombatObserver]). */
    val combatObservers: MutableList<CombatObserver> = mutableListOf()

    /** Systems that add to the way monsters think, fight and die ([MonsterBehavior]). */
    val monsterBehaviors: MutableList<MonsterBehavior> = mutableListOf()

    /** Systems that decide where a warp really goes ([WarpRouter]). */
    val warpRouters: MutableList<WarpRouter> = mutableListOf()

    /** Systems that own slash commands ([ChatCommandHandler]). */
    val chatCommandHandlers: MutableList<ChatCommandHandler> = mutableListOf()

    /** Systems that give some items a use of their own ([ItemUseHandler]). */
    val itemUseHandlers: MutableList<ItemUseHandler> = mutableListOf()

    /** Systems that follow real-world time ([WallClockListener]). */
    val wallClockListeners: MutableList<WallClockListener> = mutableListOf()

    /**
     * How scheduled times become real time. The default is pure and knows only UTC; a server installs the full time-zone calendar
     * (`JavaTimeScheduleCalendar`) before ticking, because the shared domain carries no time-zone database. See [ScheduleCalendar].
     */
    var scheduleCalendar: ScheduleCalendar = com.morgana.domain.game.UtcScheduleCalendar

    /** Systems that may refuse a placement in the world ([WorldObjectGate]). */
    val worldObjectGates: MutableList<WorldObjectGate> = mutableListOf()
    val stanceForcers: MutableList<StanceForcer> = mutableListOf()
    val worldObjectDamageGates: MutableList<WorldObjectDamageGate> = mutableListOf()
    val worldObjectInteractions: MutableList<WorldObjectInteraction> = mutableListOf()

    /** Systems with a say in who may work a tile ([TileWorkGate]). */
    val tileWorkGates: MutableList<TileWorkGate> = mutableListOf()

    /** Systems that do something with bare ground in front of a character ([GroundInteraction]). */
    val groundInteractions: MutableList<GroundInteraction> = mutableListOf()

    /** Systems that hear every world object placed, changed or removed ([WorldObjectObserver]). */
    val worldObjectObservers: MutableList<WorldObjectObserver> = mutableListOf()

    /** Systems that tick world objects each simulation tick ([WorldObjectTickHandler]). */
    val worldObjectTickHandlers: MutableList<WorldObjectTickHandler> = mutableListOf()

    internal val mapNavVersion: MutableMap<Int, Long> = HashMap()
    internal val flowFieldCache: LinkedHashMap<FlowFieldCacheKey, com.morgana.domain.spatial.FlowField> = LinkedHashMap()
    internal val npcPathCache: MutableMap<String, CachedNpcPath> = HashMap()

    /** Systems that react to a character stepping onto another tile ([TileEntryObserver]). */
    val tileEntryObservers: MutableList<TileEntryObserver> = mutableListOf()
    val npcInteractions: MutableList<NpcInteraction> = mutableListOf()

    /**
     * Tiles changed at runtime by scripts: map id to cell index to the cell as the map was loaded. The changed cells themselves are
     * in [maps], so every rule (movement, monsters, warps) sees them; this keeps what to put back. Hashed for replay, never saved:
     * a restart, [resetMapRuntime] or a new version of the map ([registerMap]) undoes them.
     */
    val tileOriginals: MutableMap<Int, java.util.SortedMap<Int, MapCell>> = sortedMapOf()

    /**
     * Everything placed on the maps and left there, by map id and then object id ([WorldObject]). Hashed for
     * replay and saved by the server per map. Change it only through [placeWorldObject], [removeWorldObject], [damageWorldObject]
     * and [setWorldObjectData], so each change is an event and is recorded.
     */
    val worldObjects: MutableMap<Int, MutableMap<String, WorldObject>> = linkedMapOf()

    /** Tile to object id, per map: the index that makes "what is built here" a lookup. Derived from [worldObjects]; never saved. */
    internal val worldObjectTiles: MutableMap<Int, MutableMap<Long, String>> = linkedMapOf()

    /** Map id to kind to the ids of that kind: an index so "every claim on this map" does not scan every object. Derived; never saved. */
    internal val worldObjectsByKind: MutableMap<Int, MutableMap<String, MutableSet<String>>> = linkedMapOf()

    /** Maps whose objects changed since the server last saved them. Persistence bookkeeping, not simulation state. */
    val dirtyWorldObjectMaps: MutableSet<Int> = linkedSetOf()

    /** Persisted per-owner home interiors, keyed by owner character id. */
    val homes: MutableMap<String, OwnedHome> = linkedMapOf()

    /** Owners whose [homes] record changed since the server last saved it. Persistence bookkeeping, not simulation state. */
    val dirtyHomeOwners: MutableSet<String> = linkedSetOf()

    /** Systems that react to scheduled warnings and occurrences ([ScheduleHandler]). */
    val scheduleHandlers: MutableList<ScheduleHandler> = mutableListOf()

    /** The wall-clock time (epoch milliseconds, UTC) the server last reported through `SimInput.WallClock`; 0 before the first. */
    var wallClockMillis: Long = 0L
        internal set

    /** The wall-clock time up to which the scheduler has already raised what was due; 0 until the first `WallClock`. Saved with the server state. */
    var scheduleCursorMillis: Long = 0L

    /** Schedule id to the due time of the last occurrence the scheduler started, so a restart never starts one twice. Saved with the server state. */
    val scheduleLastFired: MutableMap<String, Long> = linkedMapOf()

    /** One-off schedules created while the game runs (a siege window a player booked), by id; each is removed when it has started. Saved with the server state. */
    val scheduleOneShots: MutableMap<String, ScheduledOneShot> = linkedMapOf()

    /**
     * Installs [system] in every seam it implements. A game or add-on installs its own before ticking; installing the same
     * object twice does nothing. Systems that keep state keep it in the kernel's state fields, so a replay agrees.
     */
    fun install(system: Any) = installIntoSeams(system)

    init {
        // The engine's own systems; the order is the order they run in within a seam.
        listOf(
            RebirthSystem, PromotionSystem, ArenaSystem, GuildWarSystem, PetSystem, CompanionSystem,
            StallSystem, DurabilitySystem, GearUpgradeSystem, RespecSystem, GuildDonationSystem,
            ThreatSystem, BossEncounterSystem, RunLifecycleSystem, BoonSystem, SkillTreeSystem, SchedulerSystem, WorldStateSystem, TerritorySystem, FarmingSystem, HousingSystem, NpcScheduleSystem, RelationshipSystem, WorldFlagSystem, CombatStanceSystem, GrappleSystem, BountySystem, TurnSystem,
            ScriptedWarps, // before instancing: a plugin sees a warp as it was made, and its redirect is routed again
            InstancingSystem,
            ScriptedSystem, // last: the engine's own systems give their opinion before a game's Lua plugins
            ScriptedTicks(TickStage.AFTER_NPCS), ScriptedTicks(TickStage.AFTER_EVENTS)
        ).forEach(::install)
    }

    companion object {
        /** Seed used by the live server; recorded in replay logs. */
        const val DEFAULT_SEED: Long = 0xFADE2026L
    }

    fun populationPercent(mapId: Int): Int = populationPercentImpl(mapId)
    fun despawnNpcs(mapId: Int, npcId: Int = 0, out: MutableList<WorldSimulationEvent> = mutableListOf()): Int = despawnNpcsImpl(mapId, npcId, out)
    internal fun spawnScriptNpc(effect: com.morgana.domain.script.ScriptEffect.SpawnNpc, out: MutableList<WorldSimulationEvent>) = spawnScriptNpcImpl(effect, out)
    fun resetMapRuntime(mapId: Int, out: MutableList<WorldSimulationEvent> = mutableListOf()): Boolean = resetMapRuntimeImpl(mapId, out)
    fun registerMap(map: MapDefinition) = registerMapImpl(map)
    fun setTileCell(mapId: Int, x: Int, y: Int, cell: MapCell, out: MutableList<WorldSimulationEvent> = mutableListOf()): Boolean = setTileCellImpl(mapId, x, y, cell, out)
    fun restoreTile(mapId: Int, x: Int, y: Int, out: MutableList<WorldSimulationEvent> = mutableListOf()): Boolean = restoreTileImpl(mapId, x, y, out)
    fun restoreAllTiles(mapId: Int, out: MutableList<WorldSimulationEvent> = mutableListOf()) = restoreAllTilesImpl(mapId, out)
    fun authoredCell(mapId: Int, x: Int, y: Int): MapCell? = authoredCellImpl(mapId, x, y)
    fun isTileEdited(mapId: Int, x: Int, y: Int): Boolean = isTileEditedImpl(mapId, x, y)
    fun authoredMap(mapId: Int): MapDefinition? = authoredMapImpl(mapId)
    fun tileEditsSnapshot(): Map<Int, Map<Int, MapCell>> = tileEditsSnapshotImpl()
    internal fun rolledVariant(npc: MapNpcInstance): EnemyVariantDefinition? = rolledVariantImpl(npc)
    internal fun npcVariant(npc: MapNpcInstance): EnemyVariantDefinition? = npcVariantImpl(npc)
    internal fun npcLevelShift(npc: MapNpcInstance): Int = npcLevelShiftImpl(npc)
    internal fun rollVariantForNpc(npcDef: NpcDefinition?): EnemyVariantDefinition? = rollVariantForNpcImpl(npcDef)
    internal fun spawnVitalsForNpc(npcDef: NpcDefinition?, variant: EnemyVariantDefinition? = null, scale: com.morgana.domain.entity.NpcScale? = null): Map<String, VitalState> = spawnVitalsForNpcImpl(npcDef, variant, scale)
    fun spawnOrUpdatePlayer(character: CharacterState): List<WorldSimulationEvent> = spawnOrUpdatePlayerImpl(character)
    fun removePlayer(characterId: String): List<WorldSimulationEvent> = removePlayerImpl(characterId)

    // -------------------------------------------------------------------------
    // 20 TPS Deterministic World Tick
    // -------------------------------------------------------------------------

    /** Optional wall-clock profiler hook supplied by the server host; core-domain never reads wall-clock time itself. */
    var tickProfiler: ((section: String, block: () -> Unit) -> Unit)? = null

    internal inline fun profile(section: String, crossinline block: () -> Unit) {
        val profiler = tickProfiler
        if (profiler == null) {
            block()
        } else {
            profiler(section) { block() }
        }
    }

    fun stepTick(deltaMs: Int = 50): List<WorldSimulationEvent> = stepTickImpl(deltaMs)

    /**
     * True when [movePlayer] would accept a step from [characterId] in [mode] this tick as far as the rate limit goes
     * (other rules, such as walls or a stun, may still refuse it). False for a player who is not in the world.
     */
    fun moveAllowedNow(characterId: String, mode: MovementMode): Boolean = moveAllowedNowImpl(characterId, mode)

    fun movePlayer(characterId: String, direction: Direction, mode: MovementMode = MovementMode.GRID_LOCKED, deltaPixelsX: Float = 0f, deltaPixelsY: Float = 0f): List<WorldSimulationEvent> = movePlayerDelegated(characterId, direction, mode, deltaPixelsX, deltaPixelsY)

    fun playerAttack(characterId: String): List<WorldSimulationEvent> = combat.onPlayerAttack(this, characterId)

    fun playerCastSpell(
        characterId: String,
        spellId: Int,
        targetEntityId: String? = null,
        targetTileX: Int = 0,
        targetTileY: Int = 0
    ): List<WorldSimulationEvent> = combat.onPlayerCastSpell(this, characterId, spellId, targetEntityId, targetTileX, targetTileY)

    fun handleAction(characterId: String, actionId: String, params: Map<String, String> = emptyMap()): List<WorldSimulationEvent> = handleActionImpl(characterId, actionId, params)

    fun playerInteractFacing(characterId: String): List<WorldSimulationEvent> = playerInteractFacingImpl(characterId)

    fun pickupGroundItem(characterId: String): List<WorldSimulationEvent> = pickupGroundItemImpl(characterId)

    fun useInventorySlot(characterId: String, slotIndex: Int): List<WorldSimulationEvent> = useInventorySlotImpl(characterId, slotIndex)

    fun unequipSlot(characterId: String, slot: EquipmentSlot): List<WorldSimulationEvent> = unequipSlotImpl(characterId, slot)

    fun dropInventorySlot(characterId: String, slotIndex: Int, amount: Int = 1): List<WorldSimulationEvent> = dropInventorySlotImpl(characterId, slotIndex, amount)

    fun allocateStatPoint(characterId: String, statName: String): List<WorldSimulationEvent> = allocateStatPointImpl(characterId, statName)

    internal val lastJumpTickByPlayer = mutableMapOf<String, Long>()
    var layout: WorldLayout = WorldLayout(emptyList())
        internal set
    internal val borderGhosts: MutableMap<String, MutableSet<Pair<WorldPosition, WorldPosition>>> = HashMap()
    val eventTraceBuffer: ArrayDeque<EventTraceEntry> = ArrayDeque()
    internal var lastExtendedClockPhase: String? = null

    /**
     * Tile-leap jump: leaps directly to an open tile within [JumpDefinition.maxRangeTiles],
     * crossing intermediate obstacles/chasms while consuming [JumpDefinition.staminaCost].
     * No-ops when `game.definition.jump` is null or `enabled == false`.
     */
    fun jumpTo(characterId: String, targetX: Int, targetY: Int): List<WorldSimulationEvent> = jumpToImpl(characterId, targetX, targetY)
    fun setPkMode(characterId: String, mode: PkMode): List<WorldSimulationEvent> = setPkModeImpl(characterId, mode)
    fun canAttackPlayer(attacker: CharacterState, defender: CharacterState): Boolean = canAttackPlayerImpl(attacker, defender)

    fun shopBuy(characterId: String, shopId: Int, entryIndex: Int, quantity: Int = 1): List<WorldSimulationEvent> = shopBuyImpl(characterId, shopId, entryIndex, quantity)

    /** Buys back entry [entryIndex] of the player's buy-back list at the price the shop paid for it. */
    fun shopBuyback(characterId: String, shopId: Int, entryIndex: Int): List<WorldSimulationEvent> = shopBuybackImpl(characterId, shopId, entryIndex)

    fun shopSell(
        characterId: String,
        shopId: Int,
        inventorySlotIndex: Int = -1,
        quantity: Int = 1,
        slotIndices: List<Int> = emptyList()
    ): List<WorldSimulationEvent> = shopSellImpl(characterId, shopId, inventorySlotIndex, quantity, slotIndices)

    /** Merges stacks and packs the character's bag by item type and name. */
    fun sortInventory(characterId: String): List<WorldSimulationEvent> = sortInventoryImpl(characterId)

    fun guildBankDeposit(characterId: String, inventorySlotIndex: Int, amount: Int = 1, tab: Int = -1): List<WorldSimulationEvent> = if (systemOn(OptionalModule.GUILD_BANK.configKey)) guildBankDepositImpl(characterId, inventorySlotIndex, amount, tab) else emptyList()

    fun upgradeGuildBank(characterId: String): List<WorldSimulationEvent> = if (systemOn(OptionalModule.GUILD_BANK.configKey)) upgradeGuildBankImpl(characterId) else emptyList()

    fun ejectFromGuildHall(characterId: String): List<WorldSimulationEvent> = ejectFromGuildHallImpl(characterId)

    fun guildBankWithdraw(characterId: String, bankSlotIndex: Int, amount: Int = 1): List<WorldSimulationEvent> = if (systemOn(OptionalModule.GUILD_BANK.configKey)) guildBankWithdrawImpl(characterId, bankSlotIndex, amount) else emptyList()

    fun setGuildBankAccess(characterId: String, rank: String): List<WorldSimulationEvent> = if (systemOn(OptionalModule.GUILD_BANK.configKey)) setGuildBankAccessImpl(characterId, rank) else emptyList()

    fun bankDeposit(characterId: String, inventorySlotIndex: Int, amount: Int = 1): List<WorldSimulationEvent> = bankDepositImpl(characterId, inventorySlotIndex, amount)

    fun bankWithdraw(characterId: String, bankSlotIndex: Int, amount: Int = 1): List<WorldSimulationEvent> = bankWithdrawImpl(characterId, bankSlotIndex, amount)

    fun craftRecipe(characterId: String, recipeId: Int): List<WorldSimulationEvent> =
        if (modules.isEnabled(OptionalModule.CRAFTING)) craftRecipeImpl(characterId, recipeId) else emptyList()

    /** Merges two pieces of gear of the same slot to increase the target item's `+N` enhancement. */
    fun mergeGear(characterId: String, targetSlotIndex: Int, materialSlotIndex: Int): List<WorldSimulationEvent> =
        mergeGearImpl(characterId, targetSlotIndex, materialSlotIndex)

    fun initiateTrade(initiatorId: String, partnerId: String): List<WorldSimulationEvent> =
        if (modules.isEnabled(OptionalModule.TRADING)) initiateTradeImpl(initiatorId, partnerId) else emptyList()

    fun addTradeOfferItem(characterId: String, inventorySlotIndex: Int, amount: Int): List<WorldSimulationEvent> =
        if (modules.isEnabled(OptionalModule.TRADING)) addTradeOfferItemImpl(characterId, inventorySlotIndex, amount) else emptyList()

    fun lockAndConfirmTrade(characterId: String, confirmStage: Boolean): List<WorldSimulationEvent> =
        if (modules.isEnabled(OptionalModule.TRADING)) lockAndConfirmTradeImpl(characterId, confirmStage) else emptyList()

    fun resolveActiveEventPage(player: CharacterState, event: EventDefinition): EventPage? = resolveActiveEventPageImpl(player, event)

    fun executeEventCommands(
        characterId: String,
        eventId: Int,
        commands: List<EventCommand>,
        out: MutableList<WorldSimulationEvent>
    ) = executeEventCommandsImpl(characterId, eventId, commands, out)

    fun testEventCommands(
        editorCharacterId: String,
        eventId: Int,
        commands: List<EventCommand>
    ): List<WorldSimulationEvent> = testEventCommandsImpl(editorCharacterId, eventId, commands)

    fun selectDialogueChoice(characterId: String, eventId: Int, choiceIndex: Int): List<WorldSimulationEvent> = selectDialogueChoiceImpl(characterId, eventId, choiceIndex)

    /**
     * The player pressed [button] (a button id or a row action) in the script window [window], whose `event_command` is
     * [hook]: runs that hook with params `window`, `button` and the window's input text ([values], by input id).
     * Nothing happens when the hook is not registered or the player is not in the world.
     */
    fun scriptWindowAction(characterId: String, hook: String, window: String, button: String, values: Map<String, String>): List<WorldSimulationEvent> = scriptWindowActionImpl(characterId, hook, window, button, values)

    fun submitTextInput(characterId: String, eventId: Int, value: String = "", cancelled: Boolean = false): List<WorldSimulationEvent> =
        submitTextInputImpl(characterId, eventId, value, cancelled)

    fun executeAdminSlashCommand(adminCharacterId: String, rawCommandLine: String): List<WorldSimulationEvent> = executeAdminSlashCommandImpl(adminCharacterId, rawCommandLine)

    fun applyLiveMapEdit(editorCharacterId: String, updatedMap: MapDefinition): List<WorldSimulationEvent> = applyLiveMapEditImpl(editorCharacterId, updatedMap)

    fun applyLiveItemEdit(editorCharacterId: String, item: ItemDefinition): List<WorldSimulationEvent> = applyLiveItemEditImpl(editorCharacterId, item)

    fun applyLiveNpcEdit(editorCharacterId: String, npc: NpcDefinition): List<WorldSimulationEvent> = applyLiveNpcEditImpl(editorCharacterId, npc)

    fun applyLiveSpellEdit(editorCharacterId: String, spell: SpellDefinition): List<WorldSimulationEvent> = applyLiveSpellEditImpl(editorCharacterId, spell)

    fun applyLiveShopEdit(editorCharacterId: String, shop: ShopDefinition): List<WorldSimulationEvent> = applyLiveShopEditImpl(editorCharacterId, shop)

    fun applyLiveResourceEdit(editorCharacterId: String, resource: ResourceDefinition): List<WorldSimulationEvent> = applyLiveResourceEditImpl(editorCharacterId, resource)

    fun applyLiveActionSkillEdit(editorCharacterId: String, skill: ActionSkillDefinition): List<WorldSimulationEvent> = applyLiveActionSkillEditImpl(editorCharacterId, skill)
    fun applyLiveWeaponSetEdit(editorCharacterId: String, weaponSet: WeaponSetDefinition): List<WorldSimulationEvent> = applyLiveWeaponSetEditImpl(editorCharacterId, weaponSet)
    fun applyLiveClassEdit(editorCharacterId: String, classDefinition: com.morgana.domain.content.ClassDefinition): List<WorldSimulationEvent> = applyLiveClassEditImpl(editorCharacterId, classDefinition)
    fun applyLiveRecipeEdit(editorCharacterId: String, recipe: RecipeDefinition): List<WorldSimulationEvent> = applyLiveRecipeEditImpl(editorCharacterId, recipe)

    fun applyLiveQuestEdit(editorCharacterId: String, quest: QuestDefinition): List<WorldSimulationEvent> = applyLiveQuestEditImpl(editorCharacterId, quest)

    fun applyLiveEventEdit(editorCharacterId: String, event: EventDefinition): List<WorldSimulationEvent> = applyLiveEventEditImpl(editorCharacterId, event)

    fun applyLiveCommonEventEdit(editorCharacterId: String, commonEvent: CommonEventDefinition): List<WorldSimulationEvent> = applyLiveCommonEventEditImpl(editorCharacterId, commonEvent)

    fun applyLiveAnimationEdit(editorCharacterId: String, animation: AnimationDefinition): List<WorldSimulationEvent> = applyLiveAnimationEditImpl(editorCharacterId, animation)

    /** Replaces a tileset document (F1 Tilesets panel); needs EDIT_CONTENT. */
    fun applyLiveTilesetEdit(editorCharacterId: String, tileset: TilesetDefinition): List<WorldSimulationEvent> = applyLiveTilesetEditImpl(editorCharacterId, tileset)

    fun applyScriptEffect(effect: ScriptEffect): List<WorldSimulationEvent> = applyScriptEffectImpl(effect)

    /**
     * Tells the simulation the real-world time (epoch milliseconds, UTC). The server does this about once a second through the
     * recorded `SimInput.WallClock`; systems that follow wall-clock time (the scheduler) run from it.
     */
    fun advanceWallClock(nowMillis: Long): List<WorldSimulationEvent> = advanceWallClockImpl(nowMillis)

    /**
     * Schedules a one-off at [atMillis] (epoch milliseconds), with optional advance [warningsSeconds]. It raises the same triggers as
     * a `game.json` schedule and is removed once it has started; [data] comes back on each trigger. False when the scheduler is off,
     * the time is not in the future, or [id] is a configured schedule's. Booking the same [id] again replaces it.
     */
    fun scheduleOnce(
        id: String, atMillis: Long, name: String = "", warningsSeconds: List<Int> = emptyList(), data: Map<String, String> = emptyMap(),
        warningMessage: String = ScheduleDefinition.DEFAULT_WARNING_MESSAGE, fireMessage: String = ScheduleDefinition.DEFAULT_FIRE_MESSAGE
    ): Boolean = SchedulerSystem.scheduleOnce(this, id, atMillis, name, warningsSeconds, data, warningMessage, fireMessage)

    // ---- world objects ----------------------------------------------------------------------------------------------------------

    /**
     * Places a [kindId] object (from `game.json` `worldObjects`) on a tile. Refused, with a reason fit for a player, when the system
     * is off, the kind is unknown, the tile is outside the map, blocked, built on or occupied, the map is full, or a
     * [WorldObjectGate] says no. Events are added to [out].
     */
    fun placeWorldObject(
        kindId: String, mapId: Int, tileX: Int, tileY: Int, ownerCharacterId: String? = null, ownerGuildId: String? = null,
        data: Map<String, String> = emptyMap(), out: MutableList<WorldSimulationEvent> = mutableListOf()
    ): WorldObjectResult = WorldStateSystem.place(this, kindId, mapId, tileX, tileY, ownerCharacterId, ownerGuildId, data, out)

    /** Takes an object away ([reason] goes to observers: `removed`, `decayed`, `destroyed`...). False if it does not exist. */
    fun removeWorldObject(id: String, reason: String = "removed", out: MutableList<WorldSimulationEvent> = mutableListOf()): Boolean =
        WorldStateSystem.remove(this, id, reason, out)

    /** Hurts an object; it is removed (`destroyed`) when its hit points run out. */
    fun damageWorldObject(id: String, amount: Int, out: MutableList<WorldSimulationEvent> = mutableListOf()): Boolean =
        WorldStateSystem.damage(this, id, amount, out)

    /** Restores hit points on an object up to its kind's maximum hit points. */
    fun healWorldObject(id: String, amount: Int, out: MutableList<WorldSimulationEvent> = mutableListOf()): Boolean =
        WorldStateSystem.heal(this, id, amount, out)

    /** Replaces what a system keeps on an object. */
    fun setWorldObjectData(id: String, data: Map<String, String>, out: MutableList<WorldSimulationEvent> = mutableListOf()): Boolean =
        WorldStateSystem.setData(this, id, data, out)

    /** Gives one [itemId] from [characterId]'s bag to villager [npcId] (the `relationships` system); true when it was taken. */
    fun giveGift(characterId: String, npcId: Int, itemId: Int, out: MutableList<WorldSimulationEvent> = mutableListOf()): Boolean =
        RelationshipSystem.rules(this) != null && RelationshipSystem.giveGift(this, characterId, npcId, itemId, out).allowed

    /** Adds [delta] friendship points between [characterId] and villager [npcId]; false when it is not a villager or the system is off. */
    fun addFriendship(characterId: String, npcId: Int, delta: Int, out: MutableList<WorldSimulationEvent> = mutableListOf()): Boolean =
        RelationshipSystem.addPoints(this, characterId, npcId, delta, out)

    /** Sets or clears the declared world flag [id] (game `worldFlags`); its areas open or close at once. False when nothing changed. */
    fun setWorldFlag(id: String, on: Boolean, out: MutableList<WorldSimulationEvent> = mutableListOf()): Boolean =
        systemOn(OptionalModule.WORLD_FLAGS.configKey) && WorldFlagSystem.set(this, id, on, out)

    /** Waters the soil world object at ([tileX], [tileY]) on [mapId] when the farming module is enabled. */
    fun waterSoil(mapId: Int, tileX: Int, tileY: Int, ticksOverride: Long = 0L, out: MutableList<WorldSimulationEvent> = mutableListOf()): Boolean =
        if (modules.isEnabled(OptionalModule.FARMING)) FarmingSystem.waterTile(this, mapId, tileX, tileY, ticksOverride, out) else false

    fun worldObject(id: String): WorldObject? = worldObjectImpl(id)
    fun worldObjectAt(mapId: Int, tileX: Int, tileY: Int): WorldObject? = worldObjectAtImpl(mapId, tileX, tileY)
    fun worldObjectsOfKind(mapId: Int, kind: String): List<WorldObject> = worldObjectsOfKindImpl(mapId, kind)
    fun worldObjectsOn(mapId: Int): Collection<WorldObject> = worldObjectsOnImpl(mapId)
    fun isTileBlockedByObject(mapId: Int, tileX: Int, tileY: Int): Boolean = isTileBlockedByObjectImpl(mapId, tileX, tileY)
    internal fun storeWorldObject(obj: WorldObject) = storeWorldObjectImpl(obj)
    internal fun eraseWorldObject(obj: WorldObject) = eraseWorldObjectImpl(obj)
    fun loadWorldObjects(objects: Collection<WorldObject>) = loadWorldObjectsImpl(objects)
    fun loadHomes(loaded: Collection<OwnedHome>) = loadHomesImpl(loaded)
    internal fun tileKey(x: Int, y: Int): Long = tileKeyImpl(x, y)

    /** Cancels a one-off made with [scheduleOnce]; false if there was none. */
    fun cancelSchedule(id: String): Boolean = scheduleOneShots.remove(id) != null

    /** The game's calendar, or null when its `game.json` has no `clock` section. */
    val clock: WorldClock? get() = game.definition.clock?.let { WorldClock(it) }

    /** The calendar at the current tick, or null when the game has no clock. */
    fun clockNow(): com.morgana.domain.game.ClockTime? = clock?.at(effectiveWorldTick())

    /** Dispatches a multi-unit selection order (`c_unit_order`) to registered Lua `register.unit_order` hooks. */
    fun issueUnitOrder(
        characterId: String, entityIds: List<String>, action: String, tileX: Int, tileY: Int, targetEntityId: String = ""
    ): List<WorldSimulationEvent> {
        val player = players[characterId] ?: return emptyList()
        val hooks = scripts.registry.unitOrderHooks()
        if (hooks.isEmpty() || !modules.isEnabled(OptionalModule.LUA_PLUGINS)) return emptyList()
        val capped = entityIds.filter { it.isNotBlank() }.distinct().take(64)
        if (capped.isEmpty()) return emptyList()
        val view = asScriptWorldView()
        val snap = view.getPlayer(characterId) ?: return emptyList()
        val out = mutableListOf<WorldSimulationEvent>()
        for (hook in hooks) {
            val active = scripts.registry.pluginOf(hook.moduleId)?.requires?.all { modules.isEnabled(it) } ?: true
            if (!active) continue
            for (effect in hook.onOrder(snap, capped, action, tileX, tileY, targetEntityId, view)) {
                out.addAll(applyScriptEffect(effect))
            }
        }
        return out
    }

    fun asScriptWorldView(): ScriptWorldView = buildScriptWorldView()
    fun recordEventTrace(entry: EventTraceEntry) { if (eventTraceBuffer.size >= 128) eventTraceBuffer.removeFirst(); eventTraceBuffer.addLast(entry) }
    fun captureSnapshot(): WorldSnapshot = captureSnapshotImpl()
    fun restoreSnapshot(snapshot: WorldSnapshot) = restoreSnapshotImpl(snapshot)
    fun equipUltimateSkill(characterId: String, skillId: Int): CharacterState? = equipUltimateSkillImpl(characterId, skillId)
}
