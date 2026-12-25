package com.morgana.domain.map

import com.morgana.domain.content.ContentSchema

import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.TileCoord
import com.morgana.domain.spatial.WorldPosition
import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable

/**
 * Rendering layers in the 6-layer Morgana map stack.
 * GROUND, MASK_1, MASK_2 render below entities;
 * FRINGE_1, FRINGE_2, ROOF render above entities (ROOF fades when local player stands underneath).
 */
@Serializable
enum class MapLayer(val renderOrder: Int, val aboveEntities: Boolean) {
    GROUND(0, false),
    MASK_1(1, false),
    MASK_2(2, false),
    FRINGE_1(3, true),
    FRINGE_2(4, true),
    ROOF(5, true)
}

/**
 * Autotile and animated tile modes supported by the renderer and live F1 Map Editor.
 */
@Serializable
enum class AutotileMode {
    NONE,
    RMXP_47,
    RMVX_16,
    ANIMATED_3_FRAME,
    WATERFALL
}

/**
 * Visual tile placement on a specific [MapLayer]. With [animationFrames] above 1 the tile animates: see [TileAnimation]
 * (frames are the tiles to the right of [srcTileX], [animationFrameStep] apart, each shown for [animationSpeedMs]).
 * [flipX], [flipY] and [rotation] turn how it is drawn (flips first, then a clockwise turn; see [TileTransform]).
 */
@Serializable
data class TilePlacement(
    val tilesetId: Int = 1,
    val srcTileX: Int = 0,
    val srcTileY: Int = 0,
    val autotileMode: AutotileMode = AutotileMode.NONE,
    val animationFrames: Int = 1,
    val animationSpeedMs: Int = 250,
    val roofGroupId: Int = 0,
    /** Tiles between one frame and the next on the sheet: 1 for a single tile, the object's width for a multi-tile one. */
    val animationFrameStep: Int = 1,
    /** Drawn mirrored left-right. */
    val flipX: Boolean = false,
    /** Drawn mirrored top-bottom. */
    val flipY: Boolean = false,
    /** Clockwise turn in degrees after the flips: 0, 90, 180 or 270. */
    val rotation: Int = 0
) {
    /**
     * The generated text, with the transform fields only when one is set: the replay content fingerprint is built from
     * this text, so maps without flipped or turned tiles keep the fingerprint they had before the fields existed.
     */
    override fun toString(): String {
        val base = "TilePlacement(tilesetId=$tilesetId, srcTileX=$srcTileX, srcTileY=$srcTileY, autotileMode=$autotileMode, " +
            "animationFrames=$animationFrames, animationSpeedMs=$animationSpeedMs, roofGroupId=$roofGroupId, animationFrameStep=$animationFrameStep"
        return if (!flipX && !flipY && rotation == 0) "$base)" else "$base, flipX=$flipX, flipY=$flipY, rotation=$rotation)"
    }
}

/**
 * Vital targeted by a [TileAttribute.HealTrap].
 */
@Serializable
enum class VitalType {
    HP,
    MP,
    SP
}

/**
 * Rich tile attributes for Morgana maps, resource nodes, and dynamic 2D lighting/sound.
 */
@Serializable
sealed interface TileAttribute {
    @Serializable
    @SerialName("none")
    data object None : TileAttribute

    @Serializable
    @SerialName("blocked")
    data object Blocked : TileAttribute

    @Serializable
    @SerialName("dir_block")
    data class DirectionalBlock(
        val blockUp: Boolean = false,
        val blockDown: Boolean = false,
        val blockLeft: Boolean = false,
        val blockRight: Boolean = false
    ) : TileAttribute {
        fun isExitBlocked(direction: Direction): Boolean = when (direction) {
            Direction.UP -> blockUp
            Direction.DOWN -> blockDown
            Direction.LEFT -> blockLeft
            Direction.RIGHT -> blockRight
            Direction.UP_LEFT -> blockUp || blockLeft
            Direction.UP_RIGHT -> blockUp || blockRight
            Direction.DOWN_LEFT -> blockDown || blockLeft
            Direction.DOWN_RIGHT -> blockDown || blockRight
        }

        fun isEntryBlockedFrom(moveDirection: Direction): Boolean =
            isExitBlocked(moveDirection.opposite())
    }

    @Serializable
    @SerialName("warp")
    data class Warp(
        val targetMapId: Int,
        val targetX: Int,
        val targetY: Int,
        val targetDirection: Direction? = null
    ) : TileAttribute

    @Serializable
    @SerialName("item_spawn")
    data class ItemSpawn(
        val itemId: Int,
        val amount: Int = 1,
        val respawnTicks: Int = 200
    ) : TileAttribute

    @Serializable
    @SerialName("npc_avoid")
    data object NpcAvoid : TileAttribute

    @Serializable
    @SerialName("key_door")
    data class KeyDoor(
        val keyItemId: Int,
        val consumeKey: Boolean = false,
        val unlockDurationTicks: Int = 100
    ) : TileAttribute

    @Serializable
    @SerialName("resource_node")
    data class ResourceNode(
        val resourceId: Int
    ) : TileAttribute

    @Serializable
    @SerialName("shop")
    data class ShopTile(
        val shopId: Int
    ) : TileAttribute

    @Serializable
    @SerialName("bank")
    data object BankTile : TileAttribute

    @Serializable
    @SerialName("heal_trap")
    data class HealTrap(
        val vitalType: VitalType = VitalType.HP,
        val amount: Int = 10,
        val isTrapDamage: Boolean = false,
        val intervalTicks: Int = 20,
        val animationId: Int = 0
    ) : TileAttribute

    @Serializable
    @SerialName("slide")
    data class Slide(
        val direction: Direction
    ) : TileAttribute

    @Serializable
    @SerialName("light_source")
    data class LightSource(
        val radiusPixels: Float = 128f,
        val colorHex: String = "#FFAA44",
        val intensity: Float = 0.85f,
        val flicker: Boolean = true
    ) : TileAttribute

    @Serializable
    @SerialName("sound_emitter")
    data class SoundEmitter(
        val soundId: String,
        val radiusTiles: Int = 8,
        val intervalTicks: Int = 60
    ) : TileAttribute

    /** Switches a walking character's height layer (e.g. stepping onto or off a bridge ramp). */
    @Serializable
    @SerialName("z_gateway")
    data class ZGateway(
        val targetZ: Int = 1,
        val direction: Direction? = null
    ) : TileAttribute

    /** Blocks passage only for characters on [zLevel] (allowing underpasses/overpasses on other height layers). */
    @Serializable
    @SerialName("z_block")
    data class ZBlock(
        val zLevel: Int = 0
    ) : TileAttribute

    /** Target anchor for grapple / hookshot traversal across blocked gaps. */
    @Serializable
    @SerialName("grapple_anchor")
    data object GrappleAnchor : TileAttribute

    /**
     * Walkable waist-high foliage (tall grass, reeds, wheat) that sways in the breeze, rustles with leaf
     * particles and sound when entities step through it, and depth-sorts around characters' lower bodies
     * in both flat 2D and tilted 2.5D cameras.
     */
    @Serializable
    @SerialName("tall_grass")
    data class TallGrass(
        val colorHex: String = "#3E8E41",
        val tipColorHex: String = "#74C365",
        val swayStrength: Float = 1.0f,
        val rustleSoundId: String = ""
    ) : TileAttribute

    /**
     * Walkable ankle/knee-deep water (streams, shorelines, puddles, flooded ruins) that draws animated
     * surface shimmer, a foreground wading band over characters' lower legs, and expanding ripples,
     * splash droplets, and splash SFX as entities wade through it.
     */
    @Serializable
    @SerialName("shallow_water")
    data class ShallowWater(
        val colorHex: String = "#3A8EC2",
        val foamColorHex: String = "#BCE8FF",
        val rippleStrength: Float = 1.0f,
        val splashSoundId: String = ""
    ) : TileAttribute

    /** Side-view platform solid from above only; players can jump through from below or drop through. */
    @Serializable
    @SerialName("one_way_platform")
    data object OneWayPlatform : TileAttribute

    /** Climbable tile for `SIDE_VIEW` kinematic physics (disables gravity while overlapping). */
    @Serializable
    @SerialName("ladder")
    data object Ladder : TileAttribute
}

/** Who shares one copy of an instanced map. */
@Serializable
enum class InstanceOwner {
    /** The party (or the lone player): dungeons and floors. */
    PARTY,

    /** The guild: only its members can enter, and every member shares the one copy (a guild hall). */
    GUILD
}

/**
 * Map moral / ruleset governing PvP and death penalties.
 */
@Serializable
enum class MapMoral(
    val displayName: String,
    val pvpEnabled: Boolean,
    val dropItemsOnDeath: Boolean,
    val safeRespawnInPlace: Boolean = false
) {
    SAFE_ZONE("Safe Zone", pvpEnabled = false, dropItemsOnDeath = false),
    OPEN_PVP("Contested (PvP)", pvpEnabled = true, dropItemsOnDeath = true),
    ARENA("Arena (No Drop PvP)", pvpEnabled = true, dropItemsOnDeath = false, safeRespawnInPlace = true),
    INSTANCED_DUNGEON("Dungeon", pvpEnabled = false, dropItemsOnDeath = false)
}

/**
 * Weather particle system presets.
 */
@Serializable
enum class WeatherType {
    NONE,
    RAIN,
    SNOW,
    FOG,
    ASH
}

/**
 * N/S/E/W map border connections for seamless map stitching and cross-border movement.
 * A value of 0 means no adjacent map in that direction.
 */
@Serializable
data class MapNeighborLinks(
    val northMapId: Int = 0,
    val southMapId: Int = 0,
    val eastMapId: Int = 0,
    val westMapId: Int = 0
) {
    fun neighborFor(direction: Direction): Int = when (direction) {
        Direction.UP -> northMapId
        Direction.DOWN -> southMapId
        Direction.LEFT -> westMapId
        Direction.RIGHT -> eastMapId
        else -> 0
    }
}

/**
 * NPC spawn configuration placed on a map.
 */
@Serializable
data class MapNpcSpawnSlot(
    val slotIndex: Int,
    val npcId: Int,
    val spawnX: Int = 0,
    val spawnY: Int = 0,
    val respawnTicks: Int = 100
)

/**
 * Single grid cell on a map: layer placements, its main tile [attribute] and any [extraAttributes] (a light over a shop
 * counter, a sound on a warp, `npc_avoid` on a trap). Rules read every attribute: a step needs all of them to allow it
 * ([MapDefinition.canTraverse], [isBlocked]), and an effect uses the first attribute of its kind ([find]).
 */
@Serializable
data class MapCell(
    val layers: Map<MapLayer, TilePlacement> = emptyMap(),
    val attribute: TileAttribute = TileAttribute.None,
    /** More attributes on the same tile, after [attribute]; never `none`, and at most one of each type (validated). */
    val extraAttributes: List<TileAttribute> = emptyList(),
    /** Terrain elevation step (`0..8`) for isometric/hex cliff extrusion and tactics height checks. */
    val elevation: Int = 0
) {
    /** Every attribute of the tile, the main one first, without `none`. */
    val attributes: List<TileAttribute>
        get() = when {
            extraAttributes.isEmpty() -> if (attribute == TileAttribute.None) emptyList() else listOf(attribute)
            attribute == TileAttribute.None -> extraAttributes.filter { it != TileAttribute.None }
            else -> listOf(attribute) + extraAttributes.filter { it != TileAttribute.None }
        }

    /** True when any attribute of the tile is `blocked`. */
    val isBlocked: Boolean
        get() = attribute == TileAttribute.Blocked || (extraAttributes.isNotEmpty() && extraAttributes.any { it == TileAttribute.Blocked })

    /** True when any attribute of the tile is `one_way_platform`. */
    val isOneWayPlatform: Boolean
        get() = attribute == TileAttribute.OneWayPlatform || (extraAttributes.isNotEmpty() && extraAttributes.any { it == TileAttribute.OneWayPlatform })

    /** True when any attribute of the tile is `ladder`. */
    val isLadder: Boolean
        get() = attribute == TileAttribute.Ladder || (extraAttributes.isNotEmpty() && extraAttributes.any { it == TileAttribute.Ladder })

    /** The first attribute of type [T] (the main attribute first), or null. */
    inline fun <reified T : TileAttribute> find(): T? =
        (attribute as? T) ?: if (extraAttributes.isEmpty()) null else extraAttributes.firstNotNullOfOrNull { it as? T }

    /** True when the tile has an attribute of type [T]. */
    inline fun <reified T : TileAttribute> has(): Boolean = find<T>() != null

    /** The generated text without default [extraAttributes] / [elevation], so replay content fingerprints of older maps do not change. */
    override fun toString(): String {
        val base = if (extraAttributes.isEmpty()) "MapCell(layers=$layers, attribute=$attribute"
        else "MapCell(layers=$layers, attribute=$attribute, extraAttributes=$extraAttributes"
        return if (elevation == 0) "$base)" else "$base, elevation=$elevation)"
    }
}

/**
 * Complete authoritative map definition (serializable to JSON/MongoDB and editable live via F1).
 */
/**
 * Named rectangular region on a map (M1) that events, spawns, audio, weather, quests, and scripts can reference
 * by id or tag instead of raw coordinates.
 */
/** How a map's tile grid is projected on screen and queried for neighbors/distances. */
@Serializable
enum class MapProjection {
    @SerialName("orthogonal") ORTHOGONAL,
    @SerialName("isometric") ISOMETRIC,
    @SerialName("hex") HEX
}

@Serializable
data class MapRegion(
    val id: String,
    val name: String = "",
    val x: Int,
    val y: Int,
    val width: Int,
    val height: Int,
    val tags: List<String> = emptyList(),
    val bgmTrackId: String = "",
    val ambientTrackId: String = "",
    val weather: String = ""
) {
    fun contains(tileX: Int, tileY: Int): Boolean =
        tileX in x until (x + width) && tileY in y until (y + height)
}

@Serializable
data class MapDefinition(
    val id: Int,
    val name: String,
    val revision: Int = 1,
    val width: Int = 24,
    val height: Int = 18,
    val tileSize: Int = WorldPosition.DEFAULT_TILE_SIZE,
    val moral: MapMoral = MapMoral.SAFE_ZONE,
    val bgmTrackId: String = "town_theme",
    /** Optional looping ambient sound/music track id played concurrently with [bgmTrackId] (empty = weather fallback or silence). */
    val ambientTrackId: String = "",
    /**
     * Legacy fixed weather. Weather is now a world/zone feature (see `WeatherDefinition` in the game definition); these two
     * values are used only by games that define no weather zones, so older worlds look the same. The editor no longer sets them.
     */
    val weather: WeatherType = WeatherType.NONE,
    val weatherIntensity: Float = 0.5f,
    val ambientLightHex: String = "#FFFFFF",
    /** Interior (true) or exterior (false). Interiors are not touched by weather or the day and night cycle. */
    val isIndoors: Boolean = false,
    /** The weather zone this map belongs to (0 = the default world zone). Only matters for exterior maps. */
    val zoneId: Int = 0,
    /** Marks a map that is meant to be copied per party or player. Stored and validated now; the copying itself comes later. */
    val instanced: Boolean = false,
    /** Whose copy an [instanced] map is: the entering player's party (or themselves), or their guild (guild halls). */
    val instanceOwner: InstanceOwner = InstanceOwner.PARTY,
    val neighbors: MapNeighborLinks = MapNeighborLinks(),
    val cells: List<MapCell> = List(width * height) { MapCell() },
    val npcSpawns: List<MapNpcSpawnSlot> = emptyList(),
    val eventIds: List<Int> = emptyList(),
    /** On-disk document schema version; see [ContentSchema]. */
    val schemaVersion: Int = ContentSchema.CURRENT_VERSION,
    /**
     * Makes an [instanced] map a procedurally generated floor template: each copy is generated from this recipe instead
     * of copying the map's tiles (see [FloorGenerator]). Null for an ordinary map.
     */
    val generator: FloorGenerator? = null,
    /** Makes the monsters of each copy of an [instanced] map tougher for bigger or higher-level parties; null for no scaling. */
    val scaling: InstanceScaling? = null,
    /**
     * Where this map's top left tile sits in the shared world grid, when the game turns on a seamless world (`worldLayout`): both set
     * or both null. Maps that touch along an edge are walked between without a warp (see [WorldLayout]).
     */
    val worldX: Int? = null,
    val worldY: Int? = null,
    /**
     * How the map's walls are drawn, so a client with a tilted camera can raise them (see [MapWalls]). Generated floors
     * with a wall face set it themselves; null (default): walls lie flat like any tile.
     */
    val walls: MapWalls? = null,
    /** Ambient particles drifting over the map (data bits, embers, dust, fireflies); null keeps the client's default motes. */
    val motes: MapMotes? = null,
    /** Draw the map as an island floating in open sky (see [MapIsland]); null: the map simply ends at its edges. */
    val island: MapIsland? = null,
    /** A colour grade over the world (see [MapGrade]); null: no grade, the map looks as it always did. */
    val grade: MapGrade? = null,
    /** Named rectangular regions (see [MapRegion]) for events, spawns, audio, weather, and scripts. */
    val regions: List<MapRegion> = emptyList(),
    /** Optional scrolling background/overlay image layers (see [MapParallaxLayer]). */
    val parallax: List<MapParallaxLayer> = emptyList(),
    /** Grid projection: `orthogonal` (default), `isometric` (2:1 diamond), or `hex` (pointy-top odd-r). */
    val projection: MapProjection = MapProjection.ORTHOGONAL
) {
    /** Keeps the content fingerprint of orthogonal maps without parallax layers identical to earlier builds (like [MapCell.toString]). */
    override fun toString(): String {
        val base = "MapDefinition(id=$id, name=$name, revision=$revision, width=$width, height=$height, tileSize=$tileSize, moral=$moral, bgmTrackId=$bgmTrackId, ambientTrackId=$ambientTrackId, weather=$weather, weatherIntensity=$weatherIntensity, ambientLightHex=$ambientLightHex, isIndoors=$isIndoors, zoneId=$zoneId, instanced=$instanced, instanceOwner=$instanceOwner, neighbors=$neighbors, cells=$cells, npcSpawns=$npcSpawns, eventIds=$eventIds, schemaVersion=$schemaVersion, generator=$generator, scaling=$scaling, worldX=$worldX, worldY=$worldY, walls=$walls, motes=$motes, island=$island, grade=$grade, regions=$regions"
        val withParallax = if (parallax.isEmpty()) base else "$base, parallax=$parallax"
        return if (projection == MapProjection.ORTHOGONAL) "$withParallax)" else "$withParallax, projection=$projection)"
    }

    init {
        require(width in 5..256) { "Map width must be between 5 and 256 (got $width)" }
        require(height in 5..256) { "Map height must be between 5 and 256 (got $height)" }
        require(tileSize == 32) { "Map tileSize must be 32 (got $tileSize)" }
        require(cells.size == width * height) {
            "Map cells size (${cells.size}) must equal width * height (${width * height})"
        }
    }

    fun isInBounds(x: Int, y: Int): Boolean = x in 0 until width && y in 0 until height

    fun isInBounds(coord: TileCoord): Boolean = isInBounds(coord.x, coord.y)

    fun regionsAt(tileX: Int, tileY: Int): List<MapRegion> = regions.filter { it.contains(tileX, tileY) }

    fun regionById(id: String): MapRegion? = regions.firstOrNull { it.id == id }

    fun cellIndex(x: Int, y: Int): Int = y * width + x

    fun getCell(x: Int, y: Int): MapCell? =
        if (isInBounds(x, y)) cells[cellIndex(x, y)] else null

    fun getCell(coord: TileCoord): MapCell? = getCell(coord.x, coord.y)

    fun withCell(x: Int, y: Int, newCell: MapCell, bumpRevision: Boolean = true): MapDefinition {
        require(isInBounds(x, y)) { "Coordinates ($x, $y) out of bounds for map $id ($width x $height)" }
        val updated = cells.toMutableList()
        updated[cellIndex(x, y)] = newCell
        return copy(
            revision = if (bumpRevision) revision + 1 else revision,
            cells = updated
        )
    }

    /**
     * True when a character may stand on [coord] at height [zLevel]: ground level always, a raised level only on a tile
     * that has something solid below it (a `z_block` for a lower level, such as a bridge deck or a dais top) or a ramp
     * up to that level (a `z_gateway` to [zLevel] or higher). Anywhere else a raised character has walked off the edge.
     */
    fun supportsZLevel(coord: TileCoord, zLevel: Int): Boolean {
        if (zLevel <= 0) return true
        val cell = getCell(coord) ?: return false
        return cell.attributes.any { attr ->
            (attr is TileAttribute.ZBlock && attr.zLevel < zLevel) ||
                (attr is TileAttribute.ZGateway && attr.targetZ >= zLevel)
        }
    }

    /**
     * Checks whether an entity can step from [from] to [to] in [direction].
     */
    fun canTraverse(
        from: TileCoord,
        to: TileCoord,
        direction: Direction,
        isNpc: Boolean = false,
        unlockedDoors: Set<TileCoord> = emptySet(),
        depletedResources: Set<TileCoord> = emptySet(),
        zLevel: Int = 0,
        zLevelsEnabled: Boolean = false
    ): Boolean {
        if (!isInBounds(to)) return false
        val sourceCell = getCell(from)
        if (sourceCell != null) {
            for (srcAttr in sourceCell.attributes) {
                if (srcAttr is TileAttribute.DirectionalBlock && srcAttr.isExitBlocked(direction)) return false
            }
        }
        val targetCell = getCell(to) ?: return false
        // Every attribute of the tile must allow the step.
        return targetCell.attributes.all { attr ->
            when (attr) {
                is TileAttribute.Blocked -> false
                is TileAttribute.DirectionalBlock -> !attr.isEntryBlockedFrom(direction)
                is TileAttribute.NpcAvoid -> !isNpc
                is TileAttribute.KeyDoor -> to in unlockedDoors
                is TileAttribute.ResourceNode -> to in depletedResources
                is TileAttribute.ZBlock -> !zLevelsEnabled || attr.zLevel != zLevel
                else -> true
            }
        }
    }
}

/**
 * How an [MapDefinition.instanced] dungeon toughens its monsters for the party inside (`scaling` on the map). It looks at
 * the players in the copy when they walk in: each one beyond the first adds [hpPercentPerMember] to monster life,
 * [attackPercentPerMember] to their damage and [xpPercentPerMember] to their XP reward, counting at most [maxMembers]
 * players. With [levelFollowsMembers] the monsters also follow the party's average level, [percentPerLevel] percent of
 * life and damage for each level they differ from the monster's own, at most [maxLevelShift] levels either way.
 * [percentPerDepth] adds to life and damage for each floor of the party's run below the first (depth 2 is one floor down),
 * so a descent keeps getting harder even where its floors share one map; 0 (the default) leaves depth out.
 *
 * A monster is rescaled when more players arrive only while it is untouched (full life, no target); the dungeon grows
 * with the party and never shrinks mid-run. Pure arithmetic in [scaleFor].
 */
/**
 * The walls of a map drawn the RPG Maker way: every blocked cell whose only tile is on GROUND is wall, a wall cell with
 * open floor right below it is the base of its face, and the [faceRows] wall cells from the base up are the face (the
 * rest are wall tops). A client with a tilted camera stands the face up and lifts the tops to the face's height.
 */
@Serializable
data class MapWalls(val faceRows: Int = 2) {
    companion object {
        val FACE_ROWS = 1..3
    }
}

/**
 * Makes a client with a tilted camera draw the map as an island floating in open sky: sky all round instead of darkness
 * beyond the edges (even on a generated floor, which counts as indoors), an earthy underside of [soilHex] over [rockHex]
 * hanging [depthTiles] tiles below the near edge and narrowing to a point, and small islets drifting in the distance.
 * Purely visual.
 */
@Serializable
data class MapIsland(
    val soilHex: String = "#6B4A2E",
    val rockHex: String = "#4A4458",
    val depthTiles: Int = 4
) {
    companion object {
        val DEPTH_TILES = 1..12

        /** What is wrong with [i], as (field, message) pairs; empty when it is valid. */
        fun problems(i: MapIsland): List<Pair<String, String>> = buildList {
            val hex = Regex("^#[0-9a-fA-F]{6}$")
            if (!hex.matches(i.soilHex)) add("soilHex" to "Expected #RRGGBB, got '${i.soilHex}'")
            if (!hex.matches(i.rockHex)) add("rockHex" to "Expected #RRGGBB, got '${i.rockHex}'")
            if (i.depthTiles !in DEPTH_TILES) add("depthTiles" to "depthTiles must be 1 to 12")
        }
    }
}

/**
 * A colour grade a client lays over the world (not the interface), purely for mood: a warm key light glowing in from
 * the [lightFrom] side of the screen in [keyHex], the opposite side shaded towards [shadowHex], both scaled by
 * [strength] (0 none to 1 strong), and a [vignette] (0 none to 1 heavy) darkening the screen's edges. So a town can sit
 * in a low dusk sun and a dungeon in cold shade without repainting a tile. With a tilted camera, props and walls that stand
 * up also cast [shadows] (0 none to 1 dark) away from the light, [shadowLength] times their height long (a low sun: long).
 */
@Serializable
data class MapGrade(
    val keyHex: String = "#FFD9A0",
    val shadowHex: String = "#5A6B9A",
    val strength: Float = 0.5f,
    val lightFrom: String = "north_west",
    val vignette: Float = 0.3f,
    val shadows: Float = 0f,
    val shadowLength: Float = 0.6f
) {
    companion object {
        val SIDES = listOf("north", "north_east", "east", "south_east", "south", "south_west", "west", "north_west")
        val SHADOW_LENGTH = 0.1f..3f

        /** What is wrong with [g], as (field, message) pairs; empty when it is valid. */
        fun problems(g: MapGrade): List<Pair<String, String>> = buildList {
            val hex = Regex("^#[0-9a-fA-F]{6}$")
            if (!hex.matches(g.keyHex)) add("keyHex" to "Expected #RRGGBB, got '${g.keyHex}'")
            if (!hex.matches(g.shadowHex)) add("shadowHex" to "Expected #RRGGBB, got '${g.shadowHex}'")
            if (g.strength !in 0f..1f) add("strength" to "strength must be 0 to 1")
            if (g.lightFrom !in SIDES) add("lightFrom" to "lightFrom must be one of ${SIDES.joinToString()}")
            if (g.vignette !in 0f..1f) add("vignette" to "vignette must be 0 to 1")
            if (g.shadows !in 0f..1f) add("shadows" to "shadows must be 0 to 1")
            if (g.shadowLength !in SHADOW_LENGTH) add("shadowLength" to "shadowLength must be 0.1 to 3")
        }
    }
}

/**
 * Ambient particles a client draws over a map, purely for mood. [style]: [DATA] (small glyph bits and binary columns rising and
 * flickering, for digital places), [EMBERS] (sparks rising and fading), [DUST] (slow pale specks) or [FIREFLIES] (pulsing lights);
 * [colorHex] `#RRGGBB`; [density] 0 (none) to 1 (thick).
 */
@Serializable
data class MapMotes(
    val style: String = DATA,
    val colorHex: String = "#7FD4FF",
    val density: Float = 0.5f
) {
    companion object {
        const val DATA = "data"
        const val EMBERS = "embers"
        const val DUST = "dust"
        const val FIREFLIES = "fireflies"
        val STYLES = listOf(DATA, EMBERS, DUST, FIREFLIES)

        /** What is wrong with [m], as (field, message) pairs; empty when it is valid. */
        fun problems(m: MapMotes): List<Pair<String, String>> = buildList {
            if (m.style !in STYLES) add("style" to "style must be one of ${STYLES.joinToString()}")
            if (!Regex("^#[0-9a-fA-F]{6}$").matches(m.colorHex)) add("colorHex" to "Expected #RRGGBB, got '${m.colorHex}'")
            if (m.density !in 0f..1f) add("density" to "density must be 0 to 1")
        }
    }
}

/**
 * Scrolling parallax background or foreground overlay layer drawn from `assets/pictures/<asset>.png`.
 * [scrollX]/[scrollY] scale camera movement (0 = locked to screen, 0.5 = half speed, 1 = world speed);
 * [driftX]/[driftY] scroll automatically in pixels per second; [above] draws over fringe/lighting.
 */
@Serializable
data class MapParallaxLayer(
    val asset: String,
    val scrollX: Float = 0.5f,
    val scrollY: Float = 0.5f,
    val driftX: Float = 0f,
    val driftY: Float = 0f,
    val alpha: Float = 1.0f,
    val above: Boolean = false,
    val repeatX: Boolean = true,
    val repeatY: Boolean = true
) {
    companion object {
        const val MAX_LAYERS = 8

        fun problems(layer: MapParallaxLayer): List<Pair<String, String>> = buildList {
            val a = layer.asset.trim()
            if (a.isEmpty()) add("asset" to "asset must not be blank")
            else if (a.startsWith('/') || a.startsWith('\\') || a.contains(':') || a.contains("..")) {
                add("asset" to "asset must be a safe relative path under pictures/ (got '${layer.asset}')")
            }
            if (!layer.scrollX.isFinite() || layer.scrollX !in -4f..4f) add("scrollX" to "scrollX must be between -4 and 4")
            if (!layer.scrollY.isFinite() || layer.scrollY !in -4f..4f) add("scrollY" to "scrollY must be between -4 and 4")
            if (!layer.driftX.isFinite() || layer.driftX !in -512f..512f) add("driftX" to "driftX must be between -512 and 512")
            if (!layer.driftY.isFinite() || layer.driftY !in -512f..512f) add("driftY" to "driftY must be between -512 and 512")
            if (!layer.alpha.isFinite() || layer.alpha !in 0f..1f) add("alpha" to "alpha must be between 0 and 1")
        }
    }
}

@Serializable
data class InstanceScaling(
    val hpPercentPerMember: Int = 60,
    val attackPercentPerMember: Int = 15,
    val xpPercentPerMember: Int = 0,
    val maxMembers: Int = 5,
    val levelFollowsMembers: Boolean = false,
    val percentPerLevel: Int = 4,
    val maxLevelShift: Int = 20,
    /** Difficulty levels the player who opens the dungeon can pick, easiest first; empty means one difficulty. */
    val tiers: List<DifficultyTier> = emptyList(),
    /** The player number that picks the tier (an NPC's dialogue sets it before the warp): 0 is the first tier. */
    val tierVariable: String = "dungeon_tier",
    /** Percent added to monster life and damage for each floor of the run below the first; 0 means depth does not matter. */
    val percentPerDepth: Int = 0
) {
    /** The tier index a player asking for [requested] at [averageLevel] actually gets: the highest one they are allowed. */
    fun tierFor(requested: Int, averageLevel: Int): Int {
        if (tiers.isEmpty()) return 0
        var pick = requested.coerceIn(0, tiers.size - 1)
        while (pick > 0 && tiers[pick].minLevel > averageLevel) pick--
        return pick
    }

    /**
     * The scale for a monster of level [npcLevel] when [members] players of average level [averageLevel] are inside, on
     * difficulty tier [tier] (an index into [tiers]; ignored when there are none).
     */
    fun scaleFor(members: Int, averageLevel: Int, npcLevel: Int, tier: Int = 0, depth: Int = 1): com.morgana.domain.entity.NpcScale {
        val t = tiers.getOrNull(tier)
        val extra = members.coerceIn(1, maxMembers.coerceAtLeast(1)) - 1
        val shift = if (levelFollowsMembers) (averageLevel - npcLevel).coerceIn(-maxLevelShift, maxLevelShift) else 0
        val levelPercent = shift * percentPerLevel + (depth.coerceIn(1, MAX_DEPTH) - 1) * percentPerDepth
        fun tiered(percent: Int, tierPercent: Int) = (percent.toLong() * tierPercent / 100).toInt().coerceAtLeast(MIN_PERCENT)
        return com.morgana.domain.entity.NpcScale(
            hpPercent = tiered((100 + extra * hpPercentPerMember + levelPercent).coerceAtLeast(MIN_PERCENT), t?.hpPercent ?: 100),
            attackPercent = tiered((100 + extra * attackPercentPerMember + levelPercent).coerceAtLeast(MIN_PERCENT), t?.attackPercent ?: 100),
            xpPercent = tiered((100 + extra * xpPercentPerMember).coerceAtLeast(MIN_PERCENT), t?.xpPercent ?: 100),
            levelBonus = shift,
            dropRatePercent = t?.dropRatePercent ?: 100
        )
    }

    companion object {
        const val MIN_PERCENT = 10

        /** Depth counted for [percentPerDepth] at most, so an endless descent's numbers stay bounded. */
        const val MAX_DEPTH = 100
    }
}

/** One difficulty a dungeon offers (see [InstanceScaling.tiers]): its monsters' life, damage, XP and drops in percent of the base scale. */
@Serializable
data class DifficultyTier(
    val name: String,
    val hpPercent: Int = 100,
    val attackPercent: Int = 100,
    val xpPercent: Int = 100,
    val dropRatePercent: Int = 100,
    /** The party's average level must reach this for the tier to be given; a lower-level opener gets the next tier down. */
    val minLevel: Int = 1
)
