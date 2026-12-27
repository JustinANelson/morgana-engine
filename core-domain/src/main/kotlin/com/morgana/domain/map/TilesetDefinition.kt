package com.morgana.domain.map

import com.morgana.domain.content.ContentSchema
import kotlinx.serialization.Serializable

/**
 * What the tiles of one tileset sheet *are* (`data/tilesets/tileset_<id>.json`; [id] is the `tilesetId` that
 * [TilePlacement]s use). The sheet's pixels stay in `assets/tilesets/<id>.png` (or the built-in art); this document is
 * optional and only adds meaning to them, so a game with no tileset documents behaves exactly as before.
 *
 * [tiles] is a sparse list of rectangles: each entry sets some properties for the tiles from ([TileProperties.x],
 * [TileProperties.y]) spanning [TileProperties.width] x [TileProperties.height]. Later entries override earlier ones
 * field by field, so a sheet is usually described as "the whole sheet is grass" followed by the exceptions.
 */
@Serializable
data class TilesetDefinition(
    val id: Int,
    val name: String,
    /** Material of every tile no entry gives one (footstep sound `footstep_<material>`); empty for the engine's default. */
    val defaultMaterial: String = "",
    val tiles: List<TileProperties> = emptyList(),
    /** Autotiles drawn on this sheet (see [AutotileDefinition] and [Autotiler]); empty for none. */
    val autotiles: List<AutotileDefinition> = emptyList(),
    /** On-disk document schema version; see [ContentSchema]. */
    val schemaVersion: Int = ContentSchema.CURRENT_VERSION
) {
    private val resolved: Map<Long, ResolvedTileProperties> by lazy { resolveAll() }

    /** Leaves [autotiles] out while it is empty, so content fingerprints from before it existed do not change. */
    override fun toString(): String =
        "TilesetDefinition(id=$id, name=$name, defaultMaterial=$defaultMaterial, tiles=$tiles, " +
            (if (autotiles.isEmpty()) "" else "autotiles=$autotiles, ") + "schemaVersion=$schemaVersion)"

    /** Everything known about tile ([x], [y]) of the sheet; [ResolvedTileProperties.NONE] plus [defaultMaterial] when nothing is. */
    fun propertiesAt(x: Int, y: Int): ResolvedTileProperties =
        resolved[key(x, y)] ?: if (defaultMaterial.isEmpty()) ResolvedTileProperties.NONE else ResolvedTileProperties(material = defaultMaterial)

    private fun key(x: Int, y: Int): Long = (x.toLong() shl 32) or (y.toLong() and 0xFFFFFFFFL)

    private fun resolveAll(): Map<Long, ResolvedTileProperties> {
        val out = HashMap<Long, ResolvedTileProperties>()
        for (t in tiles) {
            val w = t.width.coerceIn(1, MAX_SPAN)
            val h = t.height.coerceIn(1, MAX_SPAN)
            for (dy in 0 until h) for (dx in 0 until w) {
                val k = key(t.x + dx, t.y + dy)
                val was = out[k] ?: ResolvedTileProperties(material = defaultMaterial)
                out[k] = was.merge(t)
            }
        }
        return out
    }

    companion object {
        /** Largest rectangle side one [TileProperties] entry may span. */
        const val MAX_SPAN = 256
        /** Material and tag names: lowercase letters, digits and `_`, 1 to 32 characters. */
        val NAME_PATTERN = Regex("^[a-z0-9_]{1,32}$")
    }
}

/**
 * Properties of a rectangle of tiles in a [TilesetDefinition]. Every property is optional (`null` = not set here).
 */
@Serializable
data class TileProperties(
    val x: Int,
    val y: Int,
    val width: Int = 1,
    val height: Int = 1,
    /** Painting this tile in the editor (or importing a map drawn purely in Tiled) also makes the cell blocked. */
    val blocks: Boolean? = null,
    /** Surface material: picks the footstep sound `footstep_<material>` (`dirt`, `stone`, `wood`, `grass`, `water`, ...). */
    val material: String? = null,
    /** The tile lies flat on the ground (floor, water, path): it never casts a shadow or roots a standing prop. */
    val flat: Boolean? = null,
    /**
     * Animation given to the tile when it is painted (see [TileAnimation]); the frames are the tiles to its right. World
     * objects and standees, from whichever side they are seen, animate by it without being painted.
     */
    val animationFrames: Int? = null,
    val animationSpeedMs: Int? = null,
    val animationFrameStep: Int? = null,
    /** Free labels for scripts and tools (`door`, `tree`, `farmable`, ...). */
    val tags: List<String> = emptyList(),
    /** Optional pathfinding movement cost (`1..16`; `null` leaves it unset / default `1`). */
    val moveCost: Int? = null,
    /**
     * Makes the whole rectangle one upright picture that faces the camera (a tree, a house, a crop). A map or a world
     * object places only its top-left tile; the picture then stands on the centre of that cell, its ground point this
     * many pixels above the rectangle's bottom edge (`0..1024`). `null` = ordinary tiles.
     */
    val standeeBasePx: Int? = null,
    /**
     * The same thing seen from other sides, for a camera the player can turn. With N pictures here the camera's circle has
     * N + 1 equal steps: this entry is the view at the game's opening angle (`ui.cameraYawDeg`), then these in order as
     * the camera turns clockwise. Each names the top-left tile of another standee entry. Empty: the same from every side.
     */
    val standeeTurns: List<StandeeView> = emptyList(),
    /**
     * For a standee that animates: each copy starts its loop at a moment of its own (worked out from its cell), so a row
     * of mills does not turn as one. Off, all copies show the same frame.
     */
    val animationSpread: Boolean = false
) {
    /** Leaves [moveCost], [standeeBasePx], [standeeTurns] and [animationSpread] out while they are not set so older content fingerprints do not change. */
    override fun toString(): String =
        "TileProperties(x=$x, y=$y, width=$width, height=$height, blocks=$blocks, material=$material, flat=$flat, " +
            "animationFrames=$animationFrames, animationSpeedMs=$animationSpeedMs, animationFrameStep=$animationFrameStep, tags=$tags" +
            (if (moveCost == null) "" else ", moveCost=$moveCost") + (if (standeeBasePx == null) "" else ", standeeBasePx=$standeeBasePx") +
            (if (standeeTurns.isEmpty()) "" else ", standeeTurns=$standeeTurns") + (if (animationSpread) ", animationSpread=true" else "") + ")"

    companion object {
        /** Largest [standeeBasePx]. */
        const val MAX_STANDEE_BASE_PX = 1024
        /** Most [standeeTurns] of one entry (a view every 11.25 degrees). */
        const val MAX_STANDEE_TURNS = 31
    }
}

/** A picture on a tileset sheet: the top-left tile of a standee entry (see [TileProperties.standeeTurns]). */
@Serializable
data class StandeeView(val tilesetId: Int, val x: Int, val y: Int)

/** The merged properties of one tile. */
data class ResolvedTileProperties(
    val blocks: Boolean = false,
    val material: String = "",
    /** Null when the tileset does not say; callers then use their own default. */
    val flat: Boolean? = null,
    val animationFrames: Int = 1,
    val animationSpeedMs: Int = 250,
    val animationFrameStep: Int = 1,
    val tags: Set<String> = emptySet(),
    val moveCost: Int = 1
) {
    fun merge(t: TileProperties) = ResolvedTileProperties(
        blocks = t.blocks ?: blocks,
        material = t.material ?: material,
        flat = t.flat ?: flat,
        animationFrames = t.animationFrames ?: animationFrames,
        animationSpeedMs = t.animationSpeedMs ?: animationSpeedMs,
        animationFrameStep = t.animationFrameStep ?: animationFrameStep,
        tags = tags + t.tags,
        moveCost = t.moveCost ?: moveCost
    )

    /** [placement] with this tile's default animation, unless the placement already animates. */
    fun applyDefaults(placement: TilePlacement): TilePlacement =
        if (animationFrames > 1 && placement.animationFrames <= 1) {
            placement.copy(animationFrames = animationFrames, animationSpeedMs = animationSpeedMs, animationFrameStep = animationFrameStep)
        } else placement

    companion object {
        val NONE = ResolvedTileProperties()
    }
}

/** Looks tile properties up across a game's tilesets. Pure; build one per catalog. */
class TilesetCatalog(definitions: Collection<TilesetDefinition>) {
    private val byId = definitions.associateBy { it.id }

    val isEmpty: Boolean get() = byId.isEmpty()

    /** True when some tileset declares an autotile, so the editor has pieces to re-pick. */
    val hasAutotiles: Boolean by lazy { byId.values.any { it.autotiles.isNotEmpty() } }

    fun definition(tilesetId: Int): TilesetDefinition? = byId[tilesetId]

    /** Properties of the tile [placement] shows, or null when its tileset has no document. */
    fun propertiesOf(placement: TilePlacement): ResolvedTileProperties? =
        byId[placement.tilesetId]?.propertiesAt(placement.srcTileX, placement.srcTileY)

    /** True when any tile of [cell] is marked as blocking. */
    fun blocks(cell: MapCell): Boolean = cell.layers.values.any { propertiesOf(it)?.blocks == true }

    /**
     * Resolves the movement cost (`1..16`) for stepping onto [cell]. Uses the highest layer `moveCost` (default `1`);
     * when [tagOverrides] matches any tag on any resolved layer of [cell], returns the highest matching override.
     */
    fun moveCost(cell: MapCell, tagOverrides: Map<String, Int> = emptyMap()): Int {
        if (byId.isEmpty()) return 1
        var base = 1
        var hasOverride = false
        var overrideMax = 1
        for (placement in cell.layers.values) {
            val props = propertiesOf(placement) ?: continue
            val c = props.moveCost.coerceIn(1, 16)
            if (c > base) base = c
            if (tagOverrides.isNotEmpty()) {
                for (tag in props.tags) {
                    val ov = tagOverrides[tag] ?: continue
                    val clamped = ov.coerceIn(1, 16)
                    if (!hasOverride || clamped > overrideMax) {
                        overrideMax = clamped
                        hasOverride = true
                    }
                }
            }
        }
        return if (hasOverride) overrideMax else base
    }

    /**
     * [map] with every cell whose tiles block and whose attribute is still `none` set to blocked. Used for maps drawn
     * without attributes (purely in Tiled); the count of cells changed is returned with it.
     */
    fun withTileCollision(map: MapDefinition): Pair<MapDefinition, Int> {
        if (byId.isEmpty()) return map to 0
        var changed = 0
        val cells = map.cells.map { cell ->
            if (cell.attribute == TileAttribute.None && blocks(cell)) { changed++; cell.copy(attribute = TileAttribute.Blocked) } else cell
        }
        return (if (changed == 0) map else map.copy(cells = cells)) to changed
    }

    companion object {
        val EMPTY = TilesetCatalog(emptyList())
    }
}
