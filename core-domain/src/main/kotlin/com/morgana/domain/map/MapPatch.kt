package com.morgana.domain.map

import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable

/**
 * One step of a [MapPatch] (roadmap M7). Steps name tiles by rectangle (`x`, `y`, `w`, `h`) and are clipped to the map; a
 * step on a map that does not exist is a problem, not a silent no-op. The JSON tag is `op`.
 */
@Serializable
sealed interface MapPatchOp {
    val mapId: Int

    /** Draws [tile] on [layer] over the rectangle. */
    @Serializable @SerialName("paint")
    data class Paint(override val mapId: Int, val x: Int, val y: Int, val w: Int = 1, val h: Int = 1,
                     val layer: MapLayer = MapLayer.GROUND, val tile: TilePlacement) : MapPatchOp

    /** Removes the tiles of [layers] (every layer when empty) in the rectangle. */
    @Serializable @SerialName("erase")
    data class Erase(override val mapId: Int, val x: Int, val y: Int, val w: Int = 1, val h: Int = 1,
                     val layers: List<MapLayer> = emptyList()) : MapPatchOp

    /** Sets the main attribute of each tile in the rectangle (extra attributes are kept). */
    @Serializable @SerialName("set_attribute")
    data class SetAttribute(override val mapId: Int, val x: Int, val y: Int, val w: Int = 1, val h: Int = 1,
                            val attribute: TileAttribute) : MapPatchOp

    /** Removes every attribute of each tile in the rectangle. */
    @Serializable @SerialName("clear_attributes")
    data class ClearAttributes(override val mapId: Int, val x: Int, val y: Int, val w: Int = 1, val h: Int = 1) : MapPatchOp

    /**
     * Walks [points] in straight steps (x first, then y) with a brush [width] tiles wide, draws [tile] on [layer] when given,
     * and with [clearBlocked] removes `blocked` from every tile it crosses, so the path can be walked.
     */
    @Serializable @SerialName("carve_path")
    data class CarvePath(override val mapId: Int, val points: List<List<Int>>, val width: Int = 1,
                         val layer: MapLayer = MapLayer.GROUND, val tile: TilePlacement? = null, val clearBlocked: Boolean = true) : MapPatchOp

    /** Adds an NPC spawn slot (the next free slot index). */
    @Serializable @SerialName("place_npc")
    data class PlaceNpc(override val mapId: Int, val npcId: Int, val x: Int, val y: Int, val respawnTicks: Int = 100) : MapPatchOp

    /** Removes the spawn slot [slotIndex]. */
    @Serializable @SerialName("remove_npc")
    data class RemoveNpc(override val mapId: Int, val slotIndex: Int) : MapPatchOp

    /** Adds [region], or replaces the region with its id. */
    @Serializable @SerialName("put_region")
    data class PutRegion(override val mapId: Int, val region: MapRegion) : MapPatchOp

    /** Removes the region [regionId]. */
    @Serializable @SerialName("remove_region")
    data class RemoveRegion(override val mapId: Int, val regionId: String) : MapPatchOp

    /**
     * A warp at ([x],[y]) of [mapId] to ([toX],[toY]) of [toMapId] and, unless [oneWay], the warp back from the destination tile.
     * Each warp lands one step from the other along ([arriveDx],[arriveDy]), so arriving players do not stand on the return warp.
     */
    @Serializable @SerialName("link_warps")
    data class LinkWarps(override val mapId: Int, val x: Int, val y: Int, val toMapId: Int, val toX: Int, val toY: Int,
                         val oneWay: Boolean = false, val arriveDx: Int = 0, val arriveDy: Int = 1) : MapPatchOp

    /** Puts [map] back as a whole; what an undo patch is made of. */
    @Serializable @SerialName("replace_map")
    data class ReplaceMap(val map: MapDefinition) : MapPatchOp { override val mapId: Int get() = map.id }
}

/** A list of [ops] applied in order as one change, with a [description] for the audit log. */
@Serializable
data class MapPatch(val ops: List<MapPatchOp>, val description: String = "")

/** The area a patch touched on one map. */
@Serializable
data class MapPatchBounds(val mapId: Int, val minX: Int, val minY: Int, val maxX: Int, val maxY: Int, val changedTiles: Int)

/**
 * What [MapPatcher.apply] made: the changed maps (only those that differ), per map the area touched, the problems that stopped
 * steps (unknown maps, empty paths), and [undo], a patch that puts every changed map back as it was.
 */
data class MapPatchResult(
    val changed: Map<Int, MapDefinition>,
    val bounds: List<MapPatchBounds>,
    val problems: List<String>,
    val undo: MapPatch
) {
    val ok: Boolean get() = problems.isEmpty()
}

/** Pure, deterministic application of a [MapPatch] to a set of maps. Nothing is saved; the caller validates and saves. */
object MapPatcher {

    fun apply(maps: Map<Int, MapDefinition>, patch: MapPatch): MapPatchResult {
        val work = HashMap<Int, MapDefinition>()
        val touched = HashMap<Int, MutableSet<Int>>()
        val problems = mutableListOf<String>()

        fun map(id: Int): MapDefinition? = work[id] ?: maps[id]
        fun update(m: MapDefinition, x: Int, y: Int, f: (MapCell) -> MapCell) {
            if (!m.isInBounds(x, y)) return
            val cur = work[m.id] ?: m
            val i = cur.cellIndex(x, y)
            val before = cur.cells[i]
            val after = f(before)
            if (after == before) return
            val cells = cur.cells.toMutableList(); cells[i] = after
            work[m.id] = cur.copy(cells = cells)
            touched.getOrPut(m.id) { sortedSetOf() } += i
        }
        fun rect(m: MapDefinition, x: Int, y: Int, w: Int, h: Int, f: (MapCell) -> MapCell) {
            for (yy in maxOf(0, y) until minOf(m.height, y + maxOf(0, h))) for (xx in maxOf(0, x) until minOf(m.width, x + maxOf(0, w))) update(m, xx, yy, f)
        }
        fun setMain(c: MapCell, a: TileAttribute) = c.copy(attribute = a, extraAttributes = c.extraAttributes.filter { it::class != a::class && it != TileAttribute.None })
        fun withoutBlocked(c: MapCell) = MapCell(c.layers, TileAttribute.None, c.attributes.filter { it != TileAttribute.Blocked }).let { n ->
            if (n.extraAttributes.isEmpty()) n else n.copy(attribute = n.extraAttributes.first(), extraAttributes = n.extraAttributes.drop(1))
        }
        fun whole(m: MapDefinition, next: MapDefinition) {
            if (next == (work[m.id] ?: m)) return
            work[m.id] = next
            touched.getOrPut(m.id) { sortedSetOf() }
        }

        patch.ops.forEachIndexed { index, op ->
            val step = "step ${index + 1} (${op::class.simpleName})"
            if (op is MapPatchOp.ReplaceMap) {
                val m = map(op.mapId)
                if (m == null) { work[op.mapId] = op.map; touched.getOrPut(op.mapId) { sortedSetOf() } } else whole(m, op.map)
                return@forEachIndexed
            }
            val m = map(op.mapId) ?: run { problems += "$step: map ${op.mapId} does not exist"; return@forEachIndexed }
            when (op) {
                is MapPatchOp.Paint -> rect(m, op.x, op.y, op.w, op.h) { it.copy(layers = it.layers + (op.layer to op.tile)) }
                is MapPatchOp.Erase -> rect(m, op.x, op.y, op.w, op.h) { c ->
                    c.copy(layers = if (op.layers.isEmpty()) emptyMap() else c.layers - op.layers.toSet())
                }
                is MapPatchOp.SetAttribute -> rect(m, op.x, op.y, op.w, op.h) { setMain(it, op.attribute) }
                is MapPatchOp.ClearAttributes -> rect(m, op.x, op.y, op.w, op.h) { it.copy(attribute = TileAttribute.None, extraAttributes = emptyList()) }
                is MapPatchOp.CarvePath -> {
                    val pts = op.points.filter { it.size >= 2 }
                    if (pts.isEmpty()) { problems += "$step: a path needs at least one [x, y] point"; return@forEachIndexed }
                    val half = maxOf(1, op.width) / 2
                    val extra = if (maxOf(1, op.width) % 2 == 0) half - 1 else half
                    fun stamp(cx: Int, cy: Int) = rect(m, cx - half, cy - half, half + extra + 1, half + extra + 1) { c ->
                        var n = c
                        if (op.tile != null) n = n.copy(layers = n.layers + (op.layer to op.tile))
                        if (op.clearBlocked && n.isBlocked) n = withoutBlocked(n)
                        n
                    }
                    var (x, y) = pts.first().let { it[0] to it[1] }
                    stamp(x, y)
                    for (p in pts.drop(1)) {
                        while (x != p[0]) { x += if (p[0] > x) 1 else -1; stamp(x, y) }
                        while (y != p[1]) { y += if (p[1] > y) 1 else -1; stamp(x, y) }
                    }
                }
                is MapPatchOp.PlaceNpc -> {
                    val cur = work[m.id] ?: m
                    if (!cur.isInBounds(op.x, op.y)) { problems += "$step: (${op.x},${op.y}) is outside map ${m.id}"; return@forEachIndexed }
                    val slot = (cur.npcSpawns.maxOfOrNull { it.slotIndex } ?: -1) + 1
                    whole(cur, cur.copy(npcSpawns = cur.npcSpawns + MapNpcSpawnSlot(slot, op.npcId, op.x, op.y, op.respawnTicks)))
                }
                is MapPatchOp.RemoveNpc -> {
                    val cur = work[m.id] ?: m
                    if (cur.npcSpawns.none { it.slotIndex == op.slotIndex }) { problems += "$step: map ${m.id} has no spawn slot ${op.slotIndex}"; return@forEachIndexed }
                    whole(cur, cur.copy(npcSpawns = cur.npcSpawns.filter { it.slotIndex != op.slotIndex }))
                }
                is MapPatchOp.PutRegion -> {
                    val cur = work[m.id] ?: m
                    val i = cur.regions.indexOfFirst { it.id == op.region.id }
                    whole(cur, cur.copy(regions = if (i < 0) cur.regions + op.region else cur.regions.toMutableList().also { it[i] = op.region }))
                }
                is MapPatchOp.RemoveRegion -> {
                    val cur = work[m.id] ?: m
                    if (cur.regions.none { it.id == op.regionId }) { problems += "$step: map ${m.id} has no region '${op.regionId}'"; return@forEachIndexed }
                    whole(cur, cur.copy(regions = cur.regions.filter { it.id != op.regionId }))
                }
                is MapPatchOp.LinkWarps -> {
                    val dest = map(op.toMapId) ?: run { problems += "$step: map ${op.toMapId} does not exist"; return@forEachIndexed }
                    if (!m.isInBounds(op.x, op.y) || !dest.isInBounds(op.toX, op.toY)) { problems += "$step: a warp tile is outside its map"; return@forEachIndexed }
                    update(m, op.x, op.y) { setMain(it, TileAttribute.Warp(dest.id, op.toX + op.arriveDx, op.toY + op.arriveDy)) }
                    if (!op.oneWay) update(map(dest.id)!!, op.toX, op.toY) { setMain(it, TileAttribute.Warp(m.id, op.x + op.arriveDx, op.y + op.arriveDy)) }
                }
                is MapPatchOp.ReplaceMap -> {}
            }
        }

        val changed = work.filter { (id, m) -> m != maps[id] }.toSortedMap()
        val bounds = changed.keys.map { id ->
            val m = changed.getValue(id)
            val idx = touched[id].orEmpty()
            if (idx.isEmpty()) MapPatchBounds(id, 0, 0, m.width - 1, m.height - 1, 0)
            else MapPatchBounds(id, idx.minOf { it % m.width }, idx.minOf { it / m.width }, idx.maxOf { it % m.width }, idx.maxOf { it / m.width }, idx.size)
        }
        val undo = MapPatch(changed.keys.mapNotNull { id -> maps[id]?.let { MapPatchOp.ReplaceMap(it) } }, "undo: ${patch.description}".trim())
        return MapPatchResult(changed, bounds, problems, undo)
    }
}
