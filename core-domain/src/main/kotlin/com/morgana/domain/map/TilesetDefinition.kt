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
    /** Animation given to the tile when it is painted (see [TileAnimation]); the frames are the tiles to its right. */
    val animationFrames: Int? = null,
    val animationSpeedMs: Int? = null,
    val animationFrameStep: Int? = null,
    /** Free labels for scripts and tools (`door`, `tree`, `farmable`, ...). */
    val tags: List<String> = emptyList()
)

/** The merged properties of one tile. */
data class ResolvedTileProperties(
    val blocks: Boolean = false,
    val material: String = "",
    /** Null when the tileset does not say; callers then use their own default. */
    val flat: Boolean? = null,
    val animationFrames: Int = 1,
    val animationSpeedMs: Int = 250,
    val animationFrameStep: Int = 1,
    val tags: Set<String> = emptySet()
) {
    fun merge(t: TileProperties) = ResolvedTileProperties(
        blocks = t.blocks ?: blocks,
        material = t.material ?: material,
        flat = t.flat ?: flat,
        animationFrames = t.animationFrames ?: animationFrames,
        animationSpeedMs = t.animationSpeedMs ?: animationSpeedMs,
        animationFrameStep = t.animationFrameStep ?: animationFrameStep,
        tags = tags + t.tags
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
