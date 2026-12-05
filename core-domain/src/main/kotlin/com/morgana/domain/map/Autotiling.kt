package com.morgana.domain.map

import kotlinx.serialization.Serializable

/** How an autotile's pieces are chosen: from all eight neighbours (47 pieces) or from the four sides only (16 pieces). */
@Serializable
enum class AutotileLayout { BLOB_47, CARDINAL_16 }

/** One piece of an autotile: the tile at ([x], [y]) on the sheet draws neighbour mask [mask] (see [Autotiler]). */
@Serializable
data class AutotileCell(val mask: Int, val x: Int, val y: Int)

/**
 * An autotile declared in a tileset document ([TilesetDefinition.autotiles]): a family of tiles (water, a cliff, a dirt
 * path) whose pieces are picked from the neighbouring tiles, so painting one picks the right edge or corner for it and
 * its neighbours.
 *
 * The pieces sit on the sheet either in the **standard order** (the masks of the layout in ascending order, row by row
 * from ([x], [y]), [columns] to a row: what `tilegen` writes) or wherever [cells] says; [cells] overrides the standard
 * order for the masks it lists, so a sheet laid out another way lists all of them.
 *
 * Masks use the bits N 1, NE 2, E 4, SE 8, S 16, SW 32, W 64, NW 128 for [AutotileLayout.BLOB_47] (a corner counts only
 * when both its sides do) and N 1, E 2, S 4, W 8 for [AutotileLayout.CARDINAL_16]. A neighbour belongs when it shows a
 * piece of this autotile or of one it [joins]; past the map's edge counts as belonging when [edgesJoin] is set.
 */
@Serializable
data class AutotileDefinition(
    /** Name used by [joins] and tools: lowercase letters, digits and `_`. */
    val name: String,
    val layout: AutotileLayout = AutotileLayout.BLOB_47,
    val x: Int = 0,
    val y: Int = 0,
    /** Pieces to a row in the standard order; 0 for the layout's own (8 for a blob, 4 for cardinal, as `tilegen` writes). */
    val columns: Int = 0,
    val cells: List<AutotileCell> = emptyList(),
    /** Other autotiles (by name, in any tileset of the game) that count as more of this one. */
    val joins: List<String> = emptyList(),
    val edgesJoin: Boolean = true
) {
    /** Every mask of the layout in the standard order. */
    val masks: List<Int> get() = Autotiler.masksOf(layout)

    /** Sheet position of each mask's piece. */
    val pieces: Map<Int, Pair<Int, Int>> by lazy {
        val out = LinkedHashMap<Int, Pair<Int, Int>>()
        val cols = if (columns <= 0) (if (layout == AutotileLayout.BLOB_47) 8 else 4) else columns
        masks.forEachIndexed { i, m -> out[m] = (x + i % cols) to (y + i / cols) }
        for (c in cells) out[c.mask] = c.x to c.y
        out
    }

    /** Which mask the sheet tile ([sx], [sy]) draws, or null when it is not a piece of this autotile. */
    val maskAt: Map<Pair<Int, Int>, Int> by lazy { pieces.entries.associate { (m, xy) -> xy to m } }
}

/**
 * Picks autotile pieces from neighbours. Pure: give it a map, a layer, the tiles that changed and the game's tileset
 * documents ([TilesetCatalog]), and it returns the map with those tiles and their eight neighbours re-picked. Tiles that
 * are not autotile pieces are never touched, and a tile keeps its other placement fields (animation, turn).
 */
object Autotiler {
    const val N = 1; const val NE = 2; const val E = 4; const val SE = 8
    const val S = 16; const val SW = 32; const val W = 64; const val NW = 128

    /** The 47 blob masks: a corner bit only with both of its sides. */
    val BLOB_47_MASKS: List<Int> = (0..255).map { canonicalBlob(it) }.distinct().sorted()
    val CARDINAL_16_MASKS: List<Int> = (0..15).toList()

    fun masksOf(layout: AutotileLayout): List<Int> = if (layout == AutotileLayout.BLOB_47) BLOB_47_MASKS else CARDINAL_16_MASKS

    fun canonicalBlob(raw: Int): Int {
        val m = raw and 0xFF
        var out = m and (N or E or S or W)
        if ((out and (N or E)) == (N or E) && (m and NE) != 0) out = out or NE
        if ((out and (E or S)) == (E or S) && (m and SE) != 0) out = out or SE
        if ((out and (S or W)) == (S or W) && (m and SW) != 0) out = out or SW
        if ((out and (W or N)) == (W or N) && (m and NW) != 0) out = out or NW
        return out
    }

    /** An autotile found in a tileset document, with the tileset it lives in. */
    data class Found(val tilesetId: Int, val autotile: AutotileDefinition)

    /** The autotile [placement] is a piece of, or null. */
    fun autotileOf(placement: TilePlacement, catalog: TilesetCatalog): Found? {
        val def = catalog.definition(placement.tilesetId) ?: return null
        val a = def.autotiles.firstOrNull { (placement.srcTileX to placement.srcTileY) in it.maskAt } ?: return null
        return Found(def.id, a)
    }

    /** The mask of the cell at ([x], [y]) for [found], from what its neighbours on [layer] show. */
    fun maskAt(map: MapDefinition, layer: MapLayer, x: Int, y: Int, found: Found, catalog: TilesetCatalog): Int {
        val names = setOf(found.autotile.name) + found.autotile.joins
        fun belongs(dx: Int, dy: Int): Boolean {
            val cell = map.getCell(x + dx, y + dy) ?: return found.autotile.edgesJoin
            val p = cell.layers[layer] ?: return false
            val other = autotileOf(p, catalog) ?: return false
            return (other.tilesetId == found.tilesetId && other.autotile.name == found.autotile.name) || other.autotile.name in names
        }
        return if (found.autotile.layout == AutotileLayout.CARDINAL_16) {
            (if (belongs(0, -1)) 1 else 0) or (if (belongs(1, 0)) 2 else 0) or (if (belongs(0, 1)) 4 else 0) or (if (belongs(-1, 0)) 8 else 0)
        } else {
            canonicalBlob(
                (if (belongs(0, -1)) N else 0) or (if (belongs(1, -1)) NE else 0) or (if (belongs(1, 0)) E else 0) or
                    (if (belongs(1, 1)) SE else 0) or (if (belongs(0, 1)) S else 0) or (if (belongs(-1, 1)) SW else 0) or
                    (if (belongs(-1, 0)) W else 0) or (if (belongs(-1, -1)) NW else 0)
            )
        }
    }

    /**
     * [map] with the autotile pieces on [layer] at [changed] and around them re-picked. Returns [map] itself when nothing
     * changes (no tileset declares autotiles, or every piece is already right).
     */
    fun retile(map: MapDefinition, layer: MapLayer, changed: Collection<Pair<Int, Int>>, catalog: TilesetCatalog): MapDefinition {
        if (!catalog.hasAutotiles || changed.isEmpty()) return map
        val targets = LinkedHashSet<Pair<Int, Int>>()
        for ((x, y) in changed) for (dy in -1..1) for (dx in -1..1) if (map.isInBounds(x + dx, y + dy)) targets += (x + dx) to (y + dy)
        var cells: MutableList<MapCell>? = null
        for ((x, y) in targets) {
            val cell = map.getCell(x, y) ?: continue
            val p = cell.layers[layer] ?: continue
            val found = autotileOf(p, catalog) ?: continue
            val mask = maskAt(map, layer, x, y, found, catalog)
            val (sx, sy) = pieceFor(found.autotile, mask) ?: continue
            if (sx == p.srcTileX && sy == p.srcTileY) continue
            val out = cells ?: map.cells.toMutableList().also { cells = it }
            out[map.cellIndex(x, y)] = cell.copy(layers = cell.layers + (layer to p.copy(srcTileX = sx, srcTileY = sy)))
        }
        return cells?.let { map.copy(cells = it) } ?: map
    }

    /** [map] with every autotile piece on every layer re-picked (after an import, or to repair a hand-edited file). */
    fun retileAll(map: MapDefinition, catalog: TilesetCatalog): MapDefinition {
        if (!catalog.hasAutotiles) return map
        val all = (0 until map.height).flatMap { y -> (0 until map.width).map { x -> x to y } }
        var out = map
        for (layer in MapLayer.entries) out = retile(out, layer, all, catalog)
        return out
    }

    /** The sheet tile drawing [mask], falling back to the nearest mask with fewer corners (a sheet may leave some out). */
    fun pieceFor(autotile: AutotileDefinition, mask: Int): Pair<Int, Int>? {
        val pieces = autotile.pieces
        pieces[mask]?.let { return it }
        if (autotile.layout == AutotileLayout.BLOB_47) pieces[mask and (N or E or S or W)]?.let { return it }
        return null
    }

    /** Problems with an autotile declaration, as (field, message) pairs, for the content validator. */
    fun problems(a: AutotileDefinition): List<Pair<String, String>> {
        val out = mutableListOf<Pair<String, String>>()
        if (!TilesetDefinition.NAME_PATTERN.matches(a.name)) out += "name" to "name must be lowercase letters, digits and _ (1..32), got '${a.name}'"
        if (a.x < 0 || a.y < 0) out += "x" to "x and y must be >= 0 (got ${a.x}, ${a.y})"
        if (a.columns !in 0..64) out += "columns" to "columns must be 0 (the layout's own) to 64 (got ${a.columns})"
        val valid = masksOf(a.layout).toSet()
        a.cells.forEachIndexed { i, c ->
            if (c.mask !in valid) out += "cells/$i/mask" to "mask ${c.mask} is not one of the ${valid.size} masks of ${a.layout}"
            if (c.x < 0 || c.y < 0) out += "cells/$i/x" to "x and y must be >= 0 (got ${c.x}, ${c.y})"
        }
        val shared = a.pieces.values.groupingBy { it }.eachCount().filterValues { it > 1 }.keys
        if (shared.isNotEmpty()) out += "cells" to "two masks share the tile ${shared.first()}: each piece needs its own tile"
        return out
    }
}
