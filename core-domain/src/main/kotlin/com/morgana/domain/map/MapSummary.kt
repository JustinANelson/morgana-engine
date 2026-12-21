package com.morgana.domain.map

import com.morgana.domain.validation.ContentCatalog
import kotlinx.serialization.Serializable

/** Something on a map worth naming: a warp, an event, a shop, a spawn, a resource, a light, a door or a region. */
@Serializable
data class MapLandmark(
    val id: String,
    val kind: String,
    val label: String,
    val x: Int,
    val y: Int,
    val width: Int = 1,
    val height: Int = 1,
    val tags: List<String> = emptyList()
)

/** A clear rectangle of open ground with nothing on it, where a building, a prefab or an encounter could go. */
@Serializable
data class MapOpenSite(val x: Int, val y: Int, val width: Int, val height: Int, val nearestLandmark: String = "")

/**
 * The walking route between two landmarks: its length in steps, and the turning points ([waypoints], start and end included)
 * so a model can read the route without the full tile list. [reachable] false means no path exists.
 */
@Serializable
data class MapRoute(val from: String, val to: String, val reachable: Boolean, val steps: Int = 0, val waypoints: List<List<Int>> = emptyList())

/** Areas of open ground cut off from one another (by walls or water), largest first, with the landmarks in each. */
@Serializable
data class MapArea(val index: Int, val tiles: Int, val landmarks: List<String>)

/**
 * A compact, readable account of one map (roadmap M6): its size and open ground, its named landmarks, where there is room to
 * build, how its landmarks connect, and (when asked) an ASCII picture. Made for a model to read back after an edit, through
 * `inspect_map` in MCP.
 */
@Serializable
data class MapSummary(
    val mapId: Int,
    val name: String,
    val width: Int,
    val height: Int,
    val openTiles: Int,
    val blockedTiles: Int,
    val generated: Boolean,
    val neighbors: Map<String, Int>,
    val landmarks: List<MapLandmark>,
    val areas: List<MapArea>,
    val openSites: List<MapOpenSite>,
    val routes: List<MapRoute>,
    /** One string per row: `#` blocked, `.` open, `W` warp, `E` event, `N` NPC spawn, `$` shop, `R` resource, `D` key door, `I` item spawn, `*` light. */
    val ascii: List<String> = emptyList(),
    val legend: String = ""
)

/** Options of [MapSummarizer]. Limits keep the summary small enough to read in one go. */
data class MapSummaryOptions(
    val includeAscii: Boolean = false,
    val maxSites: Int = 6,
    val minSiteSize: Int = 3,
    val maxRoutes: Int = 24,
    val maxLandmarks: Int = 80
)

/** Pure: builds a [MapSummary] from a map and the content around it. Same input, same summary. */
object MapSummarizer {

    const val LEGEND = "# blocked, . open, W warp, E event, N NPC spawn, \$ shop, R resource, D key door, I item spawn, * light"

    fun summarize(map: MapDefinition, catalog: ContentCatalog, options: MapSummaryOptions = MapSummaryOptions()): MapSummary {
        val w = map.width; val h = map.height
        val generated = map.generator != null
        val open = BooleanArray(w * h) { i -> generated || map.cells.getOrNull(i)?.isBlocked == false }
        val occupied = BooleanArray(w * h)
        val glyph = CharArray(w * h) { if (open[it]) '.' else '#' }
        val landmarks = mutableListOf<MapLandmark>()

        fun mark(x: Int, y: Int, c: Char) { if (map.isInBounds(x, y)) { occupied[y * w + x] = true; glyph[y * w + x] = c } }

        if (!generated) for (y in 0 until h) for (x in 0 until w) {
            val cell = map.getCell(x, y) ?: continue
            for (a in cell.attributes) when (a) {
                is TileAttribute.Warp -> {
                    val dest = catalog.maps[a.targetMapId]?.name ?: "missing map"
                    landmarks += MapLandmark("warp@$x,$y", "warp", "to map ${a.targetMapId} ($dest) at ${a.targetX},${a.targetY}", x, y); mark(x, y, 'W')
                }
                is TileAttribute.ShopTile -> { landmarks += MapLandmark("shop@$x,$y", "shop", catalog.shops[a.shopId]?.name ?: "shop ${a.shopId}", x, y); mark(x, y, '$') }
                is TileAttribute.ResourceNode -> { landmarks += MapLandmark("resource@$x,$y", "resource", catalog.resources[a.resourceId]?.name ?: "resource ${a.resourceId}", x, y); mark(x, y, 'R') }
                is TileAttribute.KeyDoor -> { landmarks += MapLandmark("door@$x,$y", "key_door", "needs ${catalog.items[a.keyItemId]?.name ?: "item ${a.keyItemId}"}", x, y); mark(x, y, 'D') }
                is TileAttribute.ItemSpawn -> { landmarks += MapLandmark("item@$x,$y", "item_spawn", "${a.amount} x ${catalog.items[a.itemId]?.name ?: "item ${a.itemId}"}", x, y); mark(x, y, 'I') }
                is TileAttribute.LightSource -> mark(x, y, '*')
                else -> {}
            }
        }
        for (s in map.npcSpawns.sortedBy { it.slotIndex }) {
            val npc = catalog.npcs[s.npcId]
            landmarks += MapLandmark("npc${s.slotIndex}", "npc_spawn", (npc?.name ?: "NPC ${s.npcId}") + (npc?.let { " (level ${it.level}, ${it.behavior.name.lowercase()})" } ?: ""), s.spawnX, s.spawnY)
            mark(s.spawnX, s.spawnY, 'N')
        }
        for (ev in catalog.events.values.filter { it.mapId == map.id }.sortedBy { it.id }) {
            val trigger = ev.pages.firstOrNull()?.trigger?.name?.lowercase() ?: ""
            landmarks += MapLandmark("event${ev.id}", "event", "${ev.name} ($trigger)", ev.tileX, ev.tileY)
            mark(ev.tileX, ev.tileY, 'E')
        }
        for (c in catalog.classes.values.filter { it.startMapId == map.id }.sortedBy { it.id }) {
            landmarks += MapLandmark("start${c.id}", "class_start", "start of ${c.name}", c.startX, c.startY)
        }
        for (r in map.regions) {
            landmarks += MapLandmark("region:${r.id}", "region", r.name.ifBlank { r.id }, r.x, r.y, r.width, r.height, r.tags)
        }
        val kept = landmarks.sortedWith(compareBy({ KIND_ORDER.indexOf(it.kind).let { i -> if (i < 0) 99 else i } }, { it.y }, { it.x }, { it.id }))
            .take(options.maxLandmarks)

        // Areas: connected open ground.
        val area = IntArray(w * h) { -1 }
        val sizes = mutableListOf<Int>()
        for (start in 0 until w * h) {
            if (!open[start] || area[start] >= 0) continue
            val idx = sizes.size; var n = 0
            val q = ArrayDeque<Int>(); q += start; area[start] = idx
            while (q.isNotEmpty()) {
                val v = q.removeFirst(); n++
                for (u in neighbours(v, w, h)) if (open[u] && area[u] < 0) { area[u] = idx; q += u }
            }
            sizes += n
        }
        val order = sizes.indices.sortedByDescending { sizes[it] }
        val areas = order.mapIndexed { rank, a ->
            MapArea(rank, sizes[a], kept.filter { l -> map.isInBounds(l.x, l.y) && area[l.y * w + l.x] == a }.map { it.id })
        }.filter { it.tiles > 1 || it.landmarks.isNotEmpty() }.take(12)

        // Open sites: repeatedly take the largest clear rectangle (open, nothing on it), then grow a 1-tile margin around it.
        val sites = mutableListOf<MapOpenSite>()
        if (!generated) {
            val free = BooleanArray(w * h) { open[it] && !occupied[it] }
            repeat(options.maxSites) {
                val r = largestRectangle(free, w, h) ?: return@repeat
                if (r[2] < options.minSiteSize || r[3] < options.minSiteSize) return@repeat
                val cx = r[0] + r[2] / 2; val cy = r[1] + r[3] / 2
                val nearest = kept.filter { it.kind != "region" }.minByOrNull { kotlin.math.abs(it.x - cx) + kotlin.math.abs(it.y - cy) }?.id ?: ""
                sites += MapOpenSite(r[0], r[1], r[2], r[3], nearest)
                for (yy in (r[1] - 1)..(r[1] + r[3])) for (xx in (r[0] - 1)..(r[0] + r[2])) if (xx in 0 until w && yy in 0 until h) free[yy * w + xx] = false
            }
        }

        // Routes: from each landmark that has a place to its nearest few, plus every warp to every start; deduplicated.
        val routes = mutableListOf<MapRoute>()
        if (!generated) {
            val points = kept.filter { it.kind != "region" && map.isInBounds(it.x, it.y) } +
                kept.filter { it.kind == "region" }.map { it.copy(x = it.x + it.width / 2, y = it.y + it.height / 2) }
            val seen = HashSet<Pair<String, String>>()
            val pairs = mutableListOf<Pair<MapLandmark, MapLandmark>>()
            val anchors = points.filter { it.kind == "class_start" || it.kind == "warp" || it.kind == "region" }
            for (a in anchors) for (b in points) if (a.id != b.id) {
                val key = if (a.id < b.id) a.id to b.id else b.id to a.id
                if (seen.add(key)) pairs += a to b
            }
            for ((a, b) in pairs.sortedWith(compareBy({ kotlin.math.abs(it.first.x - it.second.x) + kotlin.math.abs(it.first.y - it.second.y) }, { it.first.id }, { it.second.id }))) {
                if (routes.size >= options.maxRoutes) break
                routes += route(a, b, open, w, h)
            }
        }

        val ascii = if (options.includeAscii) (0 until h).map { y -> String(glyph, y * w, w) } else emptyList()
        return MapSummary(
            mapId = map.id, name = map.name, width = w, height = h,
            openTiles = open.count { it }, blockedTiles = open.count { !it }, generated = generated,
            neighbors = buildMap {
                with(map.neighbors) {
                    if (northMapId > 0) put("north", northMapId); if (southMapId > 0) put("south", southMapId)
                    if (eastMapId > 0) put("east", eastMapId); if (westMapId > 0) put("west", westMapId)
                }
            },
            landmarks = kept, areas = areas, openSites = sites, routes = routes,
            ascii = ascii, legend = if (options.includeAscii) LEGEND else ""
        )
    }

    private val KIND_ORDER = listOf("class_start", "region", "warp", "event", "shop", "npc_spawn", "resource", "key_door", "item_spawn")

    private fun neighbours(v: Int, w: Int, h: Int): List<Int> {
        val x = v % w; val y = v / w
        return buildList(4) {
            if (x + 1 < w) add(v + 1); if (x > 0) add(v - 1); if (y + 1 < h) add(v + w); if (y > 0) add(v - w)
        }
    }

    /** BFS from [a] to a tile on or beside [b] (landmarks such as shops and NPCs are often on blocked or occupied tiles). */
    private fun route(a: MapLandmark, b: MapLandmark, open: BooleanArray, w: Int, h: Int): MapRoute {
        val start = a.y * w + a.x
        val target = b.y * w + b.x
        val goals = (if (open[target]) listOf(target) else neighbours(target, w, h).filter { open[it] }).toSet()
        val starts = if (open[start]) listOf(start) else neighbours(start, w, h).filter { open[it] }
        if (goals.isEmpty() || starts.isEmpty()) return MapRoute(a.id, b.id, false)
        val prev = IntArray(w * h) { -2 }
        val q = ArrayDeque<Int>()
        starts.forEach { prev[it] = -1; q += it }
        var end = -1
        while (q.isNotEmpty()) {
            val v = q.removeFirst()
            if (v in goals) { end = v; break }
            for (u in neighbours(v, w, h)) if (open[u] && prev[u] == -2) { prev[u] = v; q += u }
        }
        if (end < 0) return MapRoute(a.id, b.id, false)
        val path = generateSequence(end) { p -> prev[p].takeIf { it >= 0 } }.toList().reversed()
        val turns = mutableListOf(path.first())
        for (i in 1 until path.size - 1) {
            val d1 = path[i] - path[i - 1]; val d2 = path[i + 1] - path[i]
            if (d1 != d2) turns += path[i]
        }
        if (path.size > 1) turns += path.last()
        return MapRoute(a.id, b.id, true, path.size - 1, turns.map { listOf(it % w, it / w) })
    }

    /** The largest-area all-true rectangle of [free] as `[x, y, width, height]`, or null; ties go to the topmost, then leftmost. */
    private fun largestRectangle(free: BooleanArray, w: Int, h: Int): IntArray? {
        val heights = IntArray(w)
        var best: IntArray? = null
        var bestArea = 0
        for (y in 0 until h) {
            for (x in 0 until w) heights[x] = if (free[y * w + x]) heights[x] + 1 else 0
            val stack = ArrayDeque<Int>()
            for (x in 0..w) {
                val cur = if (x == w) 0 else heights[x]
                while (stack.isNotEmpty() && heights[stack.last()] >= cur) {
                    val top = stack.removeLast()
                    val height = heights[top]
                    val left = if (stack.isEmpty()) 0 else stack.last() + 1
                    val width = x - left
                    // Prefer squarer sites: area of the shape clipped to at most 3:1.
                    val area = minOf(width, height * 3) * minOf(height, width * 3)
                    if (height > 0 && area > bestArea) { bestArea = area; best = intArrayOf(left, y - height + 1, width, height) }
                }
                stack.addLast(x)
            }
        }
        return best
    }
}
