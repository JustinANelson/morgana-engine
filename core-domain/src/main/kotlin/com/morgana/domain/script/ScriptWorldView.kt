package com.morgana.domain.script

import com.morgana.domain.content.SpellDefinition
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.spatial.Direction
import com.morgana.domain.stats.VitalState

/**
 * Immutable projection of a player character exposed to scripts.
 */
data class ScriptPlayerSnapshot(
    val id: String,
    val name: String,
    val mapId: Int,
    val x: Int,
    val y: Int,
    val direction: Direction = Direction.DOWN,
    val level: Int,
    val attributes: Map<String, Int>,
    val effectiveAttributes: Map<String, Int> = attributes,
    val vitals: Map<String, VitalState>,
    val accessLevel: Int,
    val classId: Int = 1,
    val lastAttackTick: Long = 0L,
    val weaponItemId: Int? = null,
    val ammoItemId: Int? = null,
    /** Centre of the character in world pixels (a tile is 32). Action combat measures hitboxes in pixels. */
    val pixelX: Int = x * PIXELS_PER_TILE + PIXELS_PER_TILE / 2,
    val pixelY: Int = y * PIXELS_PER_TILE + PIXELS_PER_TILE / 2,
    /** The character's saved variables (written by `set_variable` events and `world.set_variable`). */
    val variables: Map<String, Int> = emptyMap(),
    /** Companion NPC ids travelling with the character (`world.set_companions`). */
    val companionNpcIds: List<Int> = emptyList(),
    /** Number of human players in the character's current party (1 when solo). */
    val partySize: Int = 1
)

/** Pixels in a tile, as scripts see the world. */
const val PIXELS_PER_TILE: Int = 32

/**
 * Immutable projection of an NPC instance exposed to scripts.
 */
data class ScriptNpcSnapshot(
    val instanceId: String,
    val npcId: Int,
    val name: String,
    val mapId: Int,
    val x: Int,
    val y: Int,
    val direction: Direction = Direction.DOWN,
    val vitals: Map<String, VitalState>,
    val attributes: Map<String, Int> = emptyMap(),
    val isAlive: Boolean,
    val pixelX: Int = x * PIXELS_PER_TILE + PIXELS_PER_TILE / 2,
    val pixelY: Int = y * PIXELS_PER_TILE + PIXELS_PER_TILE / 2,
    /** The character the monster is fighting right now, or null. */
    val targetId: String? = null,
    /** Threat by character id (empty unless the game keeps a threat table). */
    val threat: Map<String, Int> = emptyMap(),
    /** The `combat.enemyVariants` id the monster spawned as (an elite, a corrupted form), or null for a plain one. */
    val variant: String? = null
)

/**
 * Generic entity snapshot for spatial proximity queries.
 */
data class ScriptEntitySnapshot(
    val isPlayer: Boolean,
    val id: String,
    val mapId: Int,
    val x: Int,
    val y: Int,
    val name: String,
    val pixelX: Int = x * PIXELS_PER_TILE + PIXELS_PER_TILE / 2,
    val pixelY: Int = y * PIXELS_PER_TILE + PIXELS_PER_TILE / 2
)

/**
 * Immutable projection of a map exposed to scripts.
 */
data class ScriptMapSnapshot(
    val id: Int,
    val name: String,
    val width: Int,
    val height: Int,
    val moral: String,
    /** For a copy of an instanced map (a dungeon, a generated floor), the map it was copied from; 0 for any other map. */
    val templateId: Int = 0,
    /** For such a copy, the tick it was made: a new copy (a new run, a fresh layout) on the same map id has a new value. 0 otherwise. */
    val instanceTick: Long = 0L,
    /** For such a copy, the difficulty tier it was opened at (an index into the map's `scaling.tiers`). 0 otherwise. */
    val tier: Int = 0
)

/**
 * Pure read-only view of world state exposed to scripts during execution.
 *
 * All functions return immutable snapshots. Randomness is deterministic and backed
 * by the simulation's seeded [com.morgana.domain.sim.RandomSource].
 */
interface ScriptWorldView {
    val currentTick: Long

    /** The real-world time (epoch milliseconds, UTC) the server last reported, 0 before the first report. Exposed to Lua as `world.now_ms`. */
    val wallClockMillis: Long get() = 0L

    /** The world object with [id], or null. Exposed to Lua as `world.get_object(id)`. */
    fun getWorldObject(id: String): ScriptObjectSnapshot? = null

    /** World objects within [radius] tiles of ([x], [y]) on [mapId], nearest first. Exposed to Lua as `world.objects_near(map_id, x, y, radius)`. */
    fun worldObjectsNear(mapId: Int, x: Int, y: Int, radius: Int): List<ScriptObjectSnapshot> = emptyList()

    /** Every world object on [mapId], by id. Exposed to Lua as `world.objects_on_map(map_id)`. */
    fun worldObjectsOnMap(mapId: Int): List<ScriptObjectSnapshot> = emptyList()

    /** The game's calendar right now, or null when the game declares no clock. Exposed to Lua as `world.clock`. */
    val clock: com.morgana.domain.game.ClockTime? get() = null

    fun random(min: Int, max: Int): Int

    fun getPlayer(playerId: String): ScriptPlayerSnapshot?

    fun getNpc(mapId: Int, instanceId: String): ScriptNpcSnapshot?

    fun getMap(mapId: Int): ScriptMapSnapshot?

    fun getItem(itemId: Int): ItemDefinition?

    /**
     * The `farming.crops` that [itemId] plants (it is their seed) and that give it as a harvest, by crop id, first in file
     * order; both null when it is neither or the game has no farming. Exposed to Lua as `seed_of` / `harvest_of` on
     * `world.get_item`, so a script can tell produce from seed packets.
     */
    fun itemCropRoles(itemId: Int): ItemCropRoles = ItemCropRoles()

    fun getSpell(spellId: Int): SpellDefinition?

    fun getEntitiesInRange(mapId: Int, x: Int, y: Int, radius: Int): List<ScriptEntitySnapshot>

    /**
     * A content definition as a tree of maps, lists, numbers, strings and booleans, or null when it does not exist.
     * [kind] is `action_skill` or `weapon_set`. Exposed to Lua as `world.get_action_skill(id)` / `world.get_weapon_set(id)`.
     */
    fun getContent(kind: String, id: Int): Any? = null

    /** How fully the map is supplied, 25 to 100 (see `populationScaling` in `game.json`); 100 when the game does not scale. Exposed to Lua as `world.population_percent(map_id)`. */
    fun populationPercent(mapId: Int): Int = 100

    /** How many of [itemId] the player carries in the bag (equipped items are not counted); 0 when the player is unknown. Exposed to Lua as `world.item_count(player_id, item_id)`. */
    fun itemCount(playerId: String, itemId: Int): Int = 0

    /** The player's bag, filled slots only, in slot order; empty when the player is unknown. Exposed to Lua as `world.bag(player_id)`. */
    fun bag(playerId: String): List<ScriptBagSlot> = emptyList()

    /** [playerId]'s friendship with villager [npcId] (game `relationships`), or null when [npcId] is not a villager or the system is off. */
    fun friendship(playerId: String, npcId: Int): ScriptFriendship? = null

    /** What giving one [itemId] to villager [npcId] would do now. */
    fun giftPreview(playerId: String, npcId: Int, itemId: Int): ScriptGiftPreview? = null

    /** Where scheduled NPC [npcId] is heading (game `npcSchedules`), or null when it keeps no routine today. */
    fun npcSchedule(npcId: Int): ScriptNpcSchedule? = null

    /** Whether the declared world flag [id] is set (game `worldFlags`), or null when no such flag is declared. Lua: `world.flag`. */
    fun worldFlag(id: String): Boolean? = null

    /** Equipped gear snapshot per slot (`WEAPON`, `ARMOR`, `ACCESSORY`, etc.) with item metadata and evolution costs. Lua: `world.equipped_gear(player_id)`. */
    fun equippedGear(playerId: String): Map<String, Map<String, Any>> = emptyMap()

    /** Every online player in the world, by id. Exposed to Lua as `world.players()`. */
    fun allPlayers(): List<ScriptPlayerSnapshot> = emptyList()

    /** Every player on [mapId], by id. Exposed to Lua as `world.players_on_map(map_id)`. */
    fun playersOnMap(mapId: Int): List<ScriptPlayerSnapshot> = emptyList()

    /** Every monster instance on [mapId] (alive or not), by instance id. Exposed to Lua as `world.npcs_on_map(map_id)`. */
    fun npcsOnMap(mapId: Int): List<ScriptNpcSnapshot> = emptyList()

    /** The script state stored under [key] (see [ScriptEffect.SetState]), or null. */
    fun getState(key: String): Map<String, String>? = null

    /** Keys of script state that start with [prefix], in sorted order. */
    fun stateKeys(prefix: String): List<String> = emptyList()

    /** The world text (world string variable) [key], or null. Lua: `world.get_world_text`. See [ScriptEffect.SetWorldText]. */
    fun getWorldText(key: String): String? = null

    /** World text keys that start with [prefix], in sorted order. Lua: `world.world_text_keys`. */
    fun worldTextKeys(prefix: String): List<String> = emptyList()

    /** The tile ([x], [y]) of [mapId] as it is now (with any runtime change), or null off the map. Lua: `world.get_tile`. */
    fun getTile(mapId: Int, x: Int, y: Int): ScriptTileSnapshot? = null

    /**
     * True when a character could stand on the tile: on the map, not blocked by its attribute (a locked door or a whole resource
     * node blocks), and no blocking world object there. Creatures are not counted: they move. Lua: `world.is_walkable`.
     */
    fun isWalkable(mapId: Int, x: Int, y: Int): Boolean = false

    /**
     * A shortest four-way walking path, the tiles to step on without the start (see [ScriptTileQueries.findPath]); null when there
     * is none within [maxNodes] tiles searched. Lua: `world.find_path`.
     */
    fun findPath(mapId: Int, fromX: Int, fromY: Int, toX: Int, toY: Int, maxNodes: Int): List<com.morgana.domain.spatial.TileCoord>? = null

    /**
     * Deterministic A* path query supporting optional diagonal movement (no corner cutting), stop distance, and entity/object flags.
     * Returns the steps after start, or null when the goal is unreachable. Lua: `world.find_path` (table options) / `world.next_step`.
     */
    fun findPathEx(
        mapId: Int, fromX: Int, fromY: Int, toX: Int, toY: Int,
        maxNodes: Int = com.morgana.domain.spatial.GridPathfinder.DEFAULT_MAX_NODES,
        diagonal: Boolean = false,
        ignoreEntities: Boolean = false,
        ignoreObjects: Boolean = false,
        stopDistance: Int = 0,
        maxClimb: Int = 8,
        maxDrop: Int = 8,
        useTerrainCost: Boolean = false,
        terrainCosts: Map<String, Int> = emptyMap()
    ): List<com.morgana.domain.spatial.TileCoord>? = findPath(mapId, fromX, fromY, toX, toY, maxNodes)

    /** Returns every reachable tile and its movement cost within [maxSteps] (supports hex, elevation, and terrain costs). Lua: `world.reachable_tiles`. */
    fun reachableTiles(
        mapId: Int, fromX: Int, fromY: Int, maxSteps: Int,
        allowDiagonal: Boolean = false,
        ignoreEntities: Boolean = false,
        ignoreObjects: Boolean = false,
        maxClimb: Int = 8,
        maxDrop: Int = 8,
        useTerrainCost: Boolean = false,
        terrainCosts: Map<String, Int> = emptyMap()
    ): Map<com.morgana.domain.spatial.TileCoord, Int> = emptyMap()

    /**
     * Queries a cached multi-source BFS flow field toward [goals], returning `(direction, distance)` from `(fromX, fromY)`,
     * or null when unreachable or out of range. Lua: `world.flow_step`.
     */
    fun flowStep(
        mapId: Int, fromX: Int, fromY: Int, goals: List<com.morgana.domain.spatial.TileCoord>,
        maxRange: Int = com.morgana.domain.spatial.GridPathfinder.DEFAULT_FLOW_MAX_RANGE
    ): Pair<com.morgana.domain.spatial.Direction, Int>? = null

    /** True when no blocked tile or blocking world object stands between the two tiles. Lua: `world.line_of_sight`. */
    fun lineOfSight(mapId: Int, x0: Int, y0: Int, x1: Int, y1: Int): Boolean = false

    /** Integer Bresenham raycast from `(x0, y0)` toward `(x1, y1)`. Lua: `world.raycast`. */
    fun raycast(
        mapId: Int, x0: Int, y0: Int, x1: Int, y1: Int,
        maxSteps: Int = com.morgana.domain.spatial.GridVisibility.DEFAULT_MAX_RAY_STEPS
    ): com.morgana.domain.spatial.RaycastHit? = null

    /** Deterministic 8-octant shadowcasting visible tiles around `(x, y)`, optionally clipped to a vision cone. Lua: `world.visible_tiles`. */
    fun visibleTiles(
        mapId: Int, x: Int, y: Int, radius: Int,
        facing: com.morgana.domain.spatial.Direction? = null,
        coneHalfAngleDeg: Int = 180
    ): List<com.morgana.domain.spatial.TileCoord> = emptyList()

    /** The persisted home summary for [ownerId], or null when none exists. Lua: `world.get_home`. */
    fun homeOf(ownerId: String): ScriptHomeSnapshot? = null

    /** The owner character id if [mapId] is an open home interior instance, or null. Lua: `world.home_owner`. */
    fun homeOwnerOnMap(mapId: Int): String? = null

    /** True when [targetId] is [ownerId] or is listed in `/claim allow` on any claim owned by [ownerId]. Lua: `world.claim_allows`. */
    fun claimAllows(ownerId: String, targetId: String): Boolean = ownerId == targetId

    /** Current turn/phase state for [mapId], or null when none is active. Lua: `world.turn_state`. */
    fun turnState(mapId: Int): com.morgana.domain.game.TurnState? = null

    /** Live count of lightweight swarm entities on [mapId] (optionally filtered by [kind]). Lua: `world.swarm_count`. */
    fun swarmCount(mapId: Int, kind: String? = null): Int = 0

    /** Current kinematic physics state for [entityId], or null when inactive. Lua: `world.physics_state`. */
    fun physicsState(entityId: String): com.morgana.domain.sim.KinematicBody? = null

    /** The effective weather `(type, intensity)` on [mapId] right now. Lua: `world.weather`. */
    fun weatherAt(mapId: Int): Pair<String, Float> = "NONE" to 0f

    /** Ids of named map regions containing tile `(x, y)` on [mapId]. Lua: `world.regions_at`. */
    fun regionsAt(mapId: Int, x: Int, y: Int): List<String> = emptyList()

    /** True when player [playerId] is currently standing inside named region [regionId]. Lua: `world.in_region`. */
    fun playerInRegion(playerId: String, regionId: String): Boolean = false
}

/** One filled bag slot as a script sees it: [slot] counts from 0 (Lua adds 1), [amount] is the stack size. */
data class ScriptBagSlot(
    val slot: Int,
    val itemId: Int,
    val amount: Int,
    /** The stack's `+` level. */
    val plus: Int = 0,
    /** The rarity it rolled or was raised to; empty for a plain item. */
    val rarity: String = ""
)

/** What an item is to the farming crops: the crop it plants ([seedOf]) and the crop it is harvested from ([harvestOf]). */
data class ItemCropRoles(val seedOf: String? = null, val harvestOf: String? = null)

/** Summary of a character's persisted home interior as a script sees it. */
data class ScriptHomeSnapshot(
    val ownerId: String,
    val tier: Int,
    val access: String,
    val invitedIds: List<String>,
    val objectCount: Int,
    val maxObjects: Int
)
