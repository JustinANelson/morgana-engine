package com.morgana.domain.validation

import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.event.EventCommand
import com.morgana.domain.event.EventTriggerType
import com.morgana.domain.event.QuestObjectiveType
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.TileAttribute
import kotlinx.serialization.Serializable

/** How serious a [PlayabilityIssue] is. Only [ERROR] fails the lint. */
@Serializable
enum class PlayabilitySeverity { ERROR, WARNING, INFO }

/**
 * One finding of the [PlayabilityLint]. [mapId], [x] and [y] place it on a map when it has a place (0/-1 otherwise), and
 * [collection] with [id] name the document it is about, so a tool or a model can jump straight to it.
 */
@Serializable
data class PlayabilityIssue(
    val severity: PlayabilitySeverity,
    val code: String,
    val message: String,
    val collection: ContentCollection = ContentCollection.MAPS,
    val id: Int = 0,
    val mapId: Int = 0,
    val x: Int = -1,
    val y: Int = -1
)

/** Counts that summarise what the lint walked. */
@Serializable
data class PlayabilityStats(
    val maps: Int = 0,
    val reachableMaps: Int = 0,
    val walkableTiles: Int = 0,
    val reachableTiles: Int = 0,
    val obtainableItems: Int = 0,
    val chokePoints: Int = 0
)

/** The lint's result: [ok] is true when there are no errors. */
@Serializable
data class PlayabilityReport(
    val ok: Boolean,
    val stats: PlayabilityStats,
    val issues: List<PlayabilityIssue>
) {
    val errors: List<PlayabilityIssue> get() = issues.filter { it.severity == PlayabilitySeverity.ERROR }
    val warnings: List<PlayabilityIssue> get() = issues.filter { it.severity == PlayabilitySeverity.WARNING }
}

/**
 * Thresholds of the lint. These tune a report, not the game, so they are options of the tool rather than `game.json` fields.
 * [maxHostilesPer100Tiles]: hostile spawn slots per 100 walkable tiles above which a map is called crowded.
 * [maxLevelJump]: how many levels the weakest hostile of a map may exceed the strongest hostile of the map that leads to it.
 * [reportChokePoints]: whether to list single tiles that, blocked, would cut one exit or start of a map off from another.
 */
data class PlayabilityOptions(
    val maxHostilesPer100Tiles: Int = 4,
    val maxLevelJump: Int = 5,
    val reportChokePoints: Boolean = true,
    val maxChokePointsPerMap: Int = 5
)

/**
 * Static playability check over a whole game (roadmap M5): can a new character reach every map, every warp lands on open
 * ground, no warp traps a player in a pocket with no way out, quest targets exist somewhere a player can get to, seams between
 * neighbour maps line up, and monster levels and density do not jump. Pure and deterministic: the same content gives the same
 * report, in the same order, so it can run in `check`, in the content tool (`playabilityLint`) and over MCP.
 *
 * What it cannot see: Lua scripts (a script can warp, spawn or give anything), so findings that a script could explain are
 * warnings, never errors. Errors are only for things no script can fix after the fact: a start or a landing on a blocked tile.
 * Generated floors (maps with a `generator`) are laid out at run time, so their tiles are taken as open and only their stairs,
 * exit and boss count.
 */
object PlayabilityLint {

    private data class Tile(val mapId: Int, val x: Int, val y: Int)

    /** A way from one map to another, and where it starts on the source map (x = -1 for a whole-map link such as stairs). */
    private data class Exit(val fromX: Int, val fromY: Int, val toMap: Int, val toX: Int, val toY: Int, val kind: String)

    fun lint(catalog: ContentCatalog, options: PlayabilityOptions = PlayabilityOptions()): PlayabilityReport {
        val issues = mutableListOf<PlayabilityIssue>()
        val maps = catalog.maps
        val obtainable = obtainableItems(catalog)
        val keysOpen = { keyItemId: Int -> keyItemId in obtainable }

        fun walkable(map: MapDefinition, x: Int, y: Int): Boolean {
            if (map.generator != null) return map.isInBounds(x, y)
            val cell = map.getCell(x, y) ?: return false
            return cell.attributes.all { a ->
                when (a) {
                    TileAttribute.Blocked -> false
                    is TileAttribute.KeyDoor -> keysOpen(a.keyItemId)
                    else -> true
                }
            }
        }

        // Exits of every map: warp tiles, events that warp, neighbour seams, and a generated floor's stairs and exit.
        val exits = maps.values.associate { m -> m.id to exitsOf(m, catalog) }
        val eventsByMap = catalog.events.values.groupBy { it.mapId }

        // Flood fill from every class start (or the lowest map when no class names one).
        val starts = catalog.classes.values.sortedBy { it.id }.mapNotNull { c ->
            val m = maps[c.startMapId] ?: return@mapNotNull null
            if (!walkable(m, c.startX, c.startY)) {
                issues += PlayabilityIssue(PlayabilitySeverity.ERROR, "start_blocked",
                    "Class ${c.id} (${c.name}) starts on map ${m.id} at (${c.startX},${c.startY}), which is blocked or outside the map",
                    ContentCollection.CLASSES, c.id, m.id, c.startX, c.startY)
                null
            } else Tile(m.id, c.startX, c.startY)
        }.ifEmpty {
            maps.keys.minOrNull()?.let { id -> firstOpen(maps.getValue(id), ::walkable)?.let { listOf(it) } } ?: emptyList()
        }

        val reached = HashSet<Tile>()
        val reachedMaps = sortedSetOf<Int>()
        val queue = ArrayDeque<Tile>()
        fun enter(t: Tile) {
            val m = maps[t.mapId] ?: return
            reachedMaps += m.id
            if (m.generator != null) { if (reached.add(Tile(m.id, -1, -1))) queue += Tile(m.id, -1, -1); return }
            if (!walkable(m, t.x, t.y)) return
            if (reached.add(t)) queue += t
        }
        starts.forEach(::enter)
        val parentMap = HashMap<Int, Int>() // map -> the first map found leading to it (for the level-jump check)
        while (queue.isNotEmpty()) {
            val t = queue.removeFirst()
            val m = maps.getValue(t.mapId)
            if (t.x < 0) { // a whole generated floor: every exit is usable
                exits.getValue(m.id).forEach { e -> parentMap.putIfAbsent(e.toMap, m.id); enterExit(e, maps, ::enter) }
                continue
            }
            for ((dx, dy) in STEPS) {
                val nx = t.x + dx; val ny = t.y + dy
                if (m.isInBounds(nx, ny)) enter(Tile(m.id, nx, ny))
            }
            for (e in exits.getValue(m.id)) {
                if (!exitUsableFrom(e, t, m)) continue
                parentMap.putIfAbsent(e.toMap, m.id)
                enterExit(e, maps, ::enter)
            }
        }
        // Events on a reached map whose tile (or a neighbour, for an action event) was reached also lead on.
        // They were included in exits above with their tile as the start, so nothing more to do here.

        // 1. Landings: every warp must land on open ground.
        for (m in maps.values.sortedBy { it.id }) for (e in exits.getValue(m.id)) {
            val dest = maps[e.toMap] ?: continue // a missing map is the content validator's error
            if (e.toX < 0 || dest.generator != null) continue
            if (!dest.isInBounds(e.toX, e.toY)) continue // also the content validator's
            if (!walkable(dest, e.toX, e.toY)) issues += PlayabilityIssue(PlayabilitySeverity.ERROR, "warp_into_blocked",
                "${e.kind} on map ${m.id} at (${e.fromX},${e.fromY}) lands on blocked tile (${e.toX},${e.toY}) of map ${dest.id}",
                ContentCollection.MAPS, m.id, m.id, e.fromX, e.fromY)
        }

        // 2. Unreachable maps, and dead ends: a reached landing whose pocket has no exit at all.
        for (m in maps.values.sortedBy { it.id }) if (m.id !in reachedMaps) issues += PlayabilityIssue(PlayabilitySeverity.WARNING,
            "map_unreachable", "Map ${m.id} (${m.name}) cannot be reached from any class start by walking, warps, seams or events",
            ContentCollection.MAPS, m.id, m.id)
        val reportedPockets = HashSet<Tile>()
        for (m in maps.values.sortedBy { it.id }) for (e in exits.getValue(m.id)) {
            val dest = maps[e.toMap] ?: continue
            if (e.toX < 0 || dest.generator != null || !dest.isInBounds(e.toX, e.toY) || !walkable(dest, e.toX, e.toY)) continue
            val landing = Tile(dest.id, e.toX, e.toY)
            if (landing !in reached || landing in reportedPockets) continue
            val pocket = flood(dest, e.toX, e.toY, ::walkable)
            val leaves = exits.getValue(dest.id).any { x -> pocket.any { p -> exitUsableFrom(x, Tile(dest.id, p.first, p.second), dest) } }
            val holdsStart = starts.any { it.mapId == dest.id && (it.x to it.y) in pocket }
            if (!leaves && !holdsStart) {
                reportedPockets += landing
                issues += PlayabilityIssue(PlayabilitySeverity.WARNING, "dead_end",
                    "${e.kind} on map ${m.id} at (${e.fromX},${e.fromY}) leads to a pocket of map ${dest.id} with no way out (${pocket.size} tiles); " +
                        "a player there can only leave by dying, a recall item or a script", ContentCollection.MAPS, dest.id, dest.id, e.toX, e.toY)
            }
        }

        // 3. Things placed where nobody can get to them.
        for (m in maps.values.sortedBy { it.id }) {
            if (m.id !in reachedMaps || m.generator != null) continue
            for (slot in m.npcSpawns) if (!near(reached, m.id, slot.spawnX, slot.spawnY)) issues += PlayabilityIssue(PlayabilitySeverity.WARNING,
                "spawn_unreachable", "NPC ${slot.npcId} (slot ${slot.slotIndex}) on map ${m.id} spawns at (${slot.spawnX},${slot.spawnY}), which no player can reach",
                ContentCollection.MAPS, m.id, m.id, slot.spawnX, slot.spawnY)
            for (ev in eventsByMap[m.id].orEmpty().sortedBy { it.id }) {
                val touchOnly = ev.pages.all { it.trigger == EventTriggerType.PLAYER_TOUCH }
                val ok = if (touchOnly) Tile(m.id, ev.tileX, ev.tileY) in reached else near(reached, m.id, ev.tileX, ev.tileY)
                val tileBound = ev.pages.any { it.trigger == EventTriggerType.ACTION_INTERACT || it.trigger == EventTriggerType.PLAYER_TOUCH }
                if (tileBound && !ok) issues += PlayabilityIssue(PlayabilitySeverity.WARNING, "event_unreachable",
                    "Event ${ev.id} (${ev.name}) on map ${m.id} at (${ev.tileX},${ev.tileY}) cannot be reached to be touched or used",
                    ContentCollection.EVENTS, ev.id, m.id, ev.tileX, ev.tileY)
            }
        }

        // 4. Quests whose targets do not exist anywhere a player can get to.
        val npcsSomewhere = HashSet<Int>()
        for (m in maps.values) if (m.id in reachedMaps) {
            m.npcSpawns.forEach { s -> if (m.generator != null || near(reached, m.id, s.spawnX, s.spawnY)) npcsSomewhere += s.npcId }
            m.generator?.let { g ->
                g.monsters.forEach { npcsSomewhere += it.npcId }; g.features.forEach { npcsSomewhere += it.npcId }
                if (g.bossNpcId > 0) npcsSomewhere += g.bossNpcId
                g.shrine?.let { npcsSomewhere += it.featureNpcId }
                g.themes.forEach { th ->
                    th.monsters?.forEach { npcsSomewhere += it.npcId }; th.features?.forEach { npcsSomewhere += it.npcId }
                    th.bossNpcId?.let { if (it > 0) npcsSomewhere += it }
                }
            }
        }
        val resourcesSomewhere = HashSet<Int>()
        for (m in maps.values) if (m.id in reachedMaps) for (y in 0 until m.height) for (x in 0 until m.width) {
            m.getCell(x, y)?.find<TileAttribute.ResourceNode>()?.let { if (near(reached, m.id, x, y)) resourcesSomewhere += it.resourceId }
        }
        for (q in catalog.quests.values.sortedBy { it.id }) q.objectives.forEachIndexed { i, o ->
            val problem = when (o.type) {
                QuestObjectiveType.KILL_NPC, QuestObjectiveType.TALK_TO_NPC ->
                    if (o.targetId !in npcsSomewhere) "NPC ${o.targetId} is not placed anywhere a player can reach" else null
                QuestObjectiveType.COLLECT_ITEM -> if (o.targetId !in obtainable) "item ${o.targetId} has no shop, drop, recipe, resource, quest or event source" else null
                QuestObjectiveType.VISIT_MAP -> if (o.targetId !in reachedMaps) "map ${o.targetId} cannot be reached" else null
                QuestObjectiveType.HARVEST_RESOURCE -> if (o.targetId !in resourcesSomewhere) "resource ${o.targetId} is not on any reachable tile" else null
                QuestObjectiveType.CRAFT_RECIPE -> catalog.recipes[o.targetId]?.ingredients?.firstOrNull { it.itemId !in obtainable }
                    ?.let { "recipe ${o.targetId} needs item ${it.itemId}, which has no source" }
            }
            if (problem != null) issues += PlayabilityIssue(PlayabilitySeverity.WARNING, "quest_target_unreachable",
                "Quest ${q.id} (${q.name}) objective ${i + 1}: $problem", ContentCollection.QUESTS, q.id)
        }
        for (r in catalog.recipes.values.sortedBy { it.id }) r.ingredients.firstOrNull { it.itemId !in obtainable && it.itemId in catalog.items }?.let {
            issues += PlayabilityIssue(PlayabilitySeverity.WARNING, "recipe_unobtainable",
                "Recipe ${r.id} (${r.name}) needs item ${it.itemId}, which has no source", ContentCollection.RECIPES, r.id)
        }

        // 5. Seams between neighbour maps.
        for (m in maps.values.sortedBy { it.id }) seamIssues(m, maps, ::walkable, issues)

        // 6. Monster density and level jumps.
        for (m in maps.values.sortedBy { it.id }) {
            if (m.generator != null) continue
            val hostiles = m.npcSpawns.mapNotNull { catalog.npcs[it.npcId] }.filter { it.behavior == NpcBehavior.ATTACK_ON_SIGHT }
            if (hostiles.isEmpty()) continue
            val open = (0 until m.height).sumOf { y -> (0 until m.width).count { x -> walkable(m, x, y) } }
            if (open > 0 && hostiles.size * 100 > options.maxHostilesPer100Tiles * open) issues += PlayabilityIssue(PlayabilitySeverity.WARNING,
                "spawn_density", "Map ${m.id} (${m.name}) has ${hostiles.size} hostile spawns on $open open tiles " +
                    "(more than ${options.maxHostilesPer100Tiles} per 100)", ContentCollection.MAPS, m.id, m.id)
            val parent = parentMap[m.id]?.let { maps[it] } ?: continue
            val before = parent.npcSpawns.mapNotNull { catalog.npcs[it.npcId] }.filter { it.behavior == NpcBehavior.ATTACK_ON_SIGHT }.maxOfOrNull { it.level } ?: continue
            val weakest = hostiles.minOf { it.level }
            if (weakest - before > options.maxLevelJump) issues += PlayabilityIssue(PlayabilitySeverity.WARNING, "spawn_level_jump",
                "Map ${m.id} (${m.name}): its weakest hostile is level $weakest, but the strongest on map ${parent.id} that leads to it is level $before",
                ContentCollection.MAPS, m.id, m.id)
        }

        // 7. Choke points (information only).
        var chokeCount = 0
        if (options.reportChokePoints) for (m in maps.values.sortedBy { it.id }) {
            if (m.generator != null || m.id !in reachedMaps) continue
            val important = HashSet<Pair<Int, Int>>()
            exits.getValue(m.id).filter { it.fromX >= 0 }.forEach { important += it.fromX to it.fromY }
            starts.filter { it.mapId == m.id }.forEach { important += it.x to it.y }
            for (other in maps.values) for (e in exits.getValue(other.id)) if (e.toMap == m.id && e.toX >= 0) important += e.toX to e.toY
            val points = chokePoints(m, important.filter { walkable(m, it.first, it.second) }.toSet(), ::walkable)
            chokeCount += points.size
            points.take(options.maxChokePointsPerMap).forEach { (x, y) ->
                issues += PlayabilityIssue(PlayabilitySeverity.INFO, "choke_point",
                    "Map ${m.id} (${m.name}): blocking tile ($x,$y) would cut one entrance or exit off from another", ContentCollection.MAPS, m.id, m.id, x, y)
            }
        }

        val walkableTiles = maps.values.filter { it.generator == null }.sumOf { m -> (0 until m.height).sumOf { y -> (0 until m.width).count { x -> walkable(m, x, y) } } }
        val ordered = issues.sortedWith(compareBy<PlayabilityIssue> { it.severity.ordinal }.thenBy { it.code }.thenBy { it.collection.ordinal }
            .thenBy { it.id }.thenBy { it.mapId }.thenBy { it.y }.thenBy { it.x })
        return PlayabilityReport(
            ok = ordered.none { it.severity == PlayabilitySeverity.ERROR },
            stats = PlayabilityStats(maps.size, reachedMaps.size, walkableTiles, reached.count { it.x >= 0 }, obtainable.size, chokeCount),
            issues = ordered
        )
    }

    /** Every item id a player can come by without a script: shops, drops, recipes, resources, quest rewards, events, starting kits, floor loot and item spawns. */
    fun obtainableItems(catalog: ContentCatalog): Set<Int> {
        val out = sortedSetOf<Int>()
        catalog.shops.values.forEach { s -> s.entries.forEach { out += it.itemId } }
        catalog.npcs.values.forEach { n -> n.drops.forEach { out += it.itemId } }
        catalog.recipes.values.forEach { out += it.outputItemId }
        catalog.resources.values.forEach { out += it.rewardItemId }
        catalog.quests.values.forEach { q -> q.reward.items.forEach { out += it.itemId } }
        catalog.classes.values.forEach { c -> c.startingItems.forEach { out += it.itemId } }
        catalog.events.values.forEach { e -> e.pages.forEach { p -> walk(p.commands) { if (it is EventCommand.GiveItem) out += it.itemId } } }
        catalog.commonEvents.values.forEach { e -> walk(e.commands) { if (it is EventCommand.GiveItem) out += it.itemId } }
        for (m in catalog.maps.values) {
            m.generator?.let { g -> g.loot.forEach { out += it.itemId }; g.themes.forEach { th -> th.loot?.forEach { out += it.itemId } } }
            m.cells.forEach { c -> c.find<TileAttribute.ItemSpawn>()?.let { out += it.itemId } }
        }
        return out
    }

    /** Calls [visit] on every command of [commands], including those inside branches, choices and loops. */
    fun walk(commands: List<EventCommand>, visit: (EventCommand) -> Unit) {
        for (c in commands) {
            visit(c)
            when (c) {
                is EventCommand.Conditional -> { walk(c.then, visit); walk(c.otherwise, visit) }
                is EventCommand.Loop -> walk(c.commands, visit)
                is EventCommand.ShowDialogue -> c.choices.forEach { walk(it.commands, visit) }
                else -> {}
            }
        }
    }

    private val STEPS = listOf(1 to 0, -1 to 0, 0 to 1, 0 to -1)

    private fun exitsOf(m: MapDefinition, catalog: ContentCatalog): List<Exit> {
        val out = mutableListOf<Exit>()
        if (m.generator == null) for (y in 0 until m.height) for (x in 0 until m.width) {
            m.getCell(x, y)?.find<TileAttribute.Warp>()?.let { out += Exit(x, y, it.targetMapId, it.targetX, it.targetY, "Warp") }
        }
        m.generator?.let { g ->
            if (g.nextMapId != 0) out += Exit(-1, -1, g.nextMapId, -1, -1, "Stairs")
            if (g.exitMapId != 0 && !g.noExitWarp) out += Exit(-1, -1, g.exitMapId, g.exitX, g.exitY, "Floor exit")
        }
        with(m.neighbors) {
            if (eastMapId > 0) out += Exit(-2, 0, eastMapId, -1, -1, "East seam")
            if (westMapId > 0) out += Exit(-2, 1, westMapId, -1, -1, "West seam")
            if (southMapId > 0) out += Exit(-2, 2, southMapId, -1, -1, "South seam")
            if (northMapId > 0) out += Exit(-2, 3, northMapId, -1, -1, "North seam")
        }
        for (ev in catalog.events.values.sortedBy { it.id }) if (ev.mapId == m.id) ev.pages.forEach { p ->
            walk(p.commands) { c ->
                if (c is EventCommand.WarpPlayer) out += Exit(ev.tileX, ev.tileY, c.mapId, c.tileX, c.tileY, "Event ${ev.id} warp")
            }
        }
        return out
    }

    /** Whether a player standing on [t] of [m] can take [e]: on the warp tile, beside an event, or on the right edge for a seam. */
    private fun exitUsableFrom(e: Exit, t: Tile, m: MapDefinition): Boolean = when {
        e.fromX == -1 -> m.generator != null
        e.fromX == -2 -> when (e.fromY) { 0 -> t.x == m.width - 1; 1 -> t.x == 0; 2 -> t.y == m.height - 1; else -> t.y == 0 }
        e.kind.startsWith("Event") -> kotlin.math.abs(t.x - e.fromX) + kotlin.math.abs(t.y - e.fromY) <= 1
        else -> t.x == e.fromX && t.y == e.fromY
    }

    private fun enterExit(e: Exit, maps: Map<Int, MapDefinition>, enter: (Tile) -> Unit) {
        val dest = maps[e.toMap] ?: return
        when {
            dest.generator != null -> enter(Tile(dest.id, 0, 0))
            e.fromX == -2 -> { // a seam: the whole opposite edge is a way in (the exact row is checked by seamIssues)
                when (e.fromY) {
                    0 -> (0 until dest.height).forEach { enter(Tile(dest.id, 0, it)) }
                    1 -> (0 until dest.height).forEach { enter(Tile(dest.id, dest.width - 1, it)) }
                    2 -> (0 until dest.width).forEach { enter(Tile(dest.id, it, 0)) }
                    else -> (0 until dest.width).forEach { enter(Tile(dest.id, it, dest.height - 1)) }
                }
            }
            e.toX >= 0 -> enter(Tile(dest.id, e.toX, e.toY))
            else -> {}
        }
    }

    private fun near(reached: Set<Tile>, mapId: Int, x: Int, y: Int): Boolean =
        Tile(mapId, x, y) in reached || STEPS.any { (dx, dy) -> Tile(mapId, x + dx, y + dy) in reached }

    private fun firstOpen(m: MapDefinition, walkable: (MapDefinition, Int, Int) -> Boolean): Tile? {
        if (m.generator != null) return Tile(m.id, 0, 0)
        for (y in 0 until m.height) for (x in 0 until m.width) if (walkable(m, x, y)) return Tile(m.id, x, y)
        return null
    }

    private fun flood(m: MapDefinition, sx: Int, sy: Int, walkable: (MapDefinition, Int, Int) -> Boolean): Set<Pair<Int, Int>> {
        val seen = HashSet<Pair<Int, Int>>()
        val q = ArrayDeque<Pair<Int, Int>>()
        if (walkable(m, sx, sy)) { seen += sx to sy; q += sx to sy }
        while (q.isNotEmpty()) {
            val (x, y) = q.removeFirst()
            for ((dx, dy) in STEPS) {
                val n = (x + dx) to (y + dy)
                if (m.isInBounds(n.first, n.second) && n !in seen && walkable(m, n.first, n.second)) { seen += n; q += n }
            }
        }
        return seen
    }

    private fun seamIssues(m: MapDefinition, maps: Map<Int, MapDefinition>, walkable: (MapDefinition, Int, Int) -> Boolean, issues: MutableList<PlayabilityIssue>) {
        data class Side(val name: String, val targetId: Int, val back: (MapDefinition) -> Int, val horizontal: Boolean, val edge: Int, val otherEdge: (MapDefinition) -> Int)
        val sides = listOf(
            Side("east", m.neighbors.eastMapId, { it.neighbors.westMapId }, true, m.width - 1) { 0 },
            Side("west", m.neighbors.westMapId, { it.neighbors.eastMapId }, true, 0) { it.width - 1 },
            Side("south", m.neighbors.southMapId, { it.neighbors.northMapId }, false, m.height - 1) { 0 },
            Side("north", m.neighbors.northMapId, { it.neighbors.southMapId }, false, 0) { it.height - 1 }
        )
        for (s in sides) {
            if (s.targetId <= 0) continue
            val other = maps[s.targetId] ?: continue // the content validator reports a missing map
            if (s.back(other) != m.id) issues += PlayabilityIssue(PlayabilitySeverity.WARNING, "seam_not_reciprocal",
                "Map ${m.id}'s ${s.name} neighbour is map ${other.id}, but map ${other.id} does not link back to it", ContentCollection.MAPS, m.id, m.id)
            val length = if (s.horizontal) m.height else m.width
            val open = (0 until length).filter { i -> if (s.horizontal) walkable(m, s.edge, i) else walkable(m, i, s.edge) }
            if (open.isEmpty()) {
                issues += PlayabilityIssue(PlayabilitySeverity.WARNING, "seam_closed",
                    "Map ${m.id}'s ${s.name} edge is blocked along its whole length, so the seam to map ${other.id} cannot be crossed", ContentCollection.MAPS, m.id, m.id)
                continue
            }
            if (other.generator != null) continue
            val oe = s.otherEdge(other)
            val matched = open.any { i -> if (s.horizontal) i < other.height && walkable(other, oe, i) else i < other.width && walkable(other, i, oe) }
            if (!matched) issues += PlayabilityIssue(PlayabilitySeverity.WARNING, "seam_mismatch",
                "Map ${m.id}'s ${s.name} edge is open only where map ${other.id}'s matching edge is blocked, so no tile crosses the seam", ContentCollection.MAPS, m.id, m.id)
        }
    }

    /**
     * Articulation tiles of [m]'s open grid that separate two of the [important] tiles (an entrance, an exit, a start).
     * Iterative Tarjan so a 256 x 256 map does not overflow the stack.
     */
    private fun chokePoints(m: MapDefinition, important: Set<Pair<Int, Int>>, walkable: (MapDefinition, Int, Int) -> Boolean): List<Pair<Int, Int>> {
        if (important.size < 2) return emptyList()
        val w = m.width; val h = m.height
        val open = BooleanArray(w * h) { walkable(m, it % w, it / w) }
        val disc = IntArray(w * h) { -1 }
        val low = IntArray(w * h)
        val imp = IntArray(w * h) // important tiles in each DFS subtree
        val isImp = BooleanArray(w * h).also { a -> important.forEach { (x, y) -> a[y * w + x] = true } }
        val result = sortedSetOf(compareBy<Pair<Int, Int>> { it.second }.thenBy { it.first })
        var time = 0
        for (root in important.map { it.second * w + it.first }.sorted()) {
            if (disc[root] != -1 || !open[root]) continue
            // Count important tiles in this component first.
            val comp = flood(m, root % w, root / w, walkable)
            val total = comp.count { it in important }
            if (total < 2) continue
            val stack = ArrayDeque<IntArray>() // node, parent, next neighbour index
            disc[root] = time; low[root] = time; time++; imp[root] = if (isImp[root]) 1 else 0
            stack.addLast(intArrayOf(root, -1, 0))
            while (stack.isNotEmpty()) {
                val top = stack.last()
                val v = top[0]
                if (top[2] < 4) {
                    val (dx, dy) = STEPS[top[2]++]
                    val nx = v % w + dx; val ny = v / w + dy
                    if (nx !in 0 until w || ny !in 0 until h) continue
                    val u = ny * w + nx
                    if (!open[u]) continue
                    if (disc[u] == -1) {
                        disc[u] = time; low[u] = time; time++; imp[u] = if (isImp[u]) 1 else 0
                        stack.addLast(intArrayOf(u, v, 0))
                    } else if (u != top[1]) low[v] = minOf(low[v], disc[u])
                } else {
                    stack.removeLast()
                    val p = top[1]
                    if (p >= 0) {
                        low[p] = minOf(low[p], low[v])
                        imp[p] += imp[v]
                        val pIsRoot = p == root
                        if (!pIsRoot && low[v] >= disc[p] && imp[v] > 0 && total - imp[v] - (if (isImp[p]) 1 else 0) > 0 && !isImp[p]) {
                            result += (p % w) to (p / w)
                        }
                    }
                }
            }
            // The root is a cut tile when two of its DFS children each hold important tiles; with four-way grids this is rare
            // and the root is itself important, so it is skipped (an important tile is never reported as a choke point).
        }
        return result.toList()
    }
}
