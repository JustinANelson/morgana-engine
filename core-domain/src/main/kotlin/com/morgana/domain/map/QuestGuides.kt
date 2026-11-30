package com.morgana.domain.map

import com.morgana.domain.event.PlayerQuestState
import com.morgana.domain.event.QuestDefinition
import com.morgana.domain.event.QuestGuide
import com.morgana.domain.event.QuestObjectiveType
import com.morgana.domain.event.QuestStatus
import kotlin.math.abs

/**
 * Quest directions for both on-map targets (including those outside the client's AOI window) and cross-map targets.
 *
 * For targets on [mapId], picks the nearest matching spawn or resource node tile on the current map.
 * For targets on another map, runs a deterministic breadth-first search over the world's map graph (four seamless
 * borders + warp tiles) and picks the nearest exit tile on [mapId] toward the first hop.
 */
object QuestGuides {
    /** Most guides sent at once across all active quest objectives. */
    const val MAX_GUIDES = 12

    fun compute(
        maps: Map<Int, MapDefinition>,
        mapId: Int,
        tileX: Int,
        tileY: Int,
        quests: Map<Int, PlayerQuestState>,
        definitions: Map<Int, QuestDefinition>,
        liveTargets: ((mapId: Int, type: QuestObjectiveType, targetId: Int) -> List<Pair<Int, Int>>)? = null
    ): List<QuestGuide> {
        val here = maps[mapId] ?: return emptyList()
        val seamless = seamlessComponent(maps, here)
        val hereWX = here.worldX ?: 0
        val hereWY = here.worldY ?: 0
        val playerWX = hereWX + tileX
        val playerWY = hereWY + tileY
        val out = mutableListOf<QuestGuide>()
        for (state in quests.values) {
            if (out.size >= MAX_GUIDES) break
            if (state.status != QuestStatus.IN_PROGRESS) continue
            val def = definitions[state.questId] ?: continue
            for (index in def.objectives.indices) {
                if (out.size >= MAX_GUIDES) break
                if (state.objectiveCounts.getOrElse(index) { 0 } >= def.objectives[index].requiredCount) continue
                val obj = def.objectives[index]
                val targets = mapsHolding(maps, obj.type, obj.targetId)
                if (targets.isEmpty()) continue

                // 1. If any target map is in the same contiguous seamless world grid, pick the globally nearest
                //    LIVE target in world-space so the waypoint never jumps on borders or points at dead/depleted spawns.
                val seamlessTargets = targets.filter { it in seamless }
                if (seamlessTargets.isNotEmpty() && seamless.size > 1) {
                    fun pickBestSeamless(useLive: Boolean): Triple<MapDefinition, Pair<Int, Int>, Int>? =
                        seamlessTargets.asSequence().flatMap { tid ->
                            val m = maps.getValue(tid)
                            val mWX = m.worldX ?: return@flatMap emptySequence()
                            val mWY = m.worldY ?: return@flatMap emptySequence()
                            val pts = if (obj.type == QuestObjectiveType.VISIT_MAP) {
                                if (tid == mapId) emptyList() else listOf(m.width / 2 to m.height / 2)
                            } else if (useLive && liveTargets != null) {
                                liveTargets(tid, obj.type, obj.targetId)
                            } else {
                                localTiles(m, obj.type, obj.targetId)
                            }
                            pts.asSequence().map { (tx, ty) ->
                                val wx = mWX + tx
                                val wy = mWY + ty
                                Triple(m, wx - hereWX to wy - hereWY, abs(wx - playerWX) + abs(wy - playerWY))
                            }
                        }.minWithOrNull(compareBy<Triple<MapDefinition, Pair<Int, Int>, Int>>({ it.third }, { it.first.id }, { it.second.second }, { it.second.first }))

                    val best = (if (liveTargets != null) pickBestSeamless(useLive = true) else null)
                        ?: pickBestSeamless(useLive = false)
                    if (best != null) {
                        val (targetMap, rel, _) = best
                        out.add(QuestGuide(state.questId, index, mapId, rel.first, rel.second, targetMap.name, targetMap.name))
                        continue
                    }
                }

                if (mapId in targets) {
                    val livePts = liveTargets?.invoke(mapId, obj.type, obj.targetId).orEmpty()
                    val candidates = livePts.ifEmpty { localTiles(here, obj.type, obj.targetId) }
                    val local = candidates
                        .minWithOrNull(compareBy<Pair<Int, Int>>({ abs(it.first - tileX) + abs(it.second - tileY) }, { it.second }, { it.first }))
                        ?: continue
                    out.add(QuestGuide(state.questId, index, mapId, local.first, local.second, here.name, here.name))
                } else {
                    // 2. If in a multi-map seamless overworld and the target is behind a warp (e.g. a dungeon),
                    //    point straight to the nearest warp entrance anywhere in the seamless component.
                    val seamlessWarp = if (seamless.size > 1) nearestSeamlessWarpTo(maps, seamless, hereWX, hereWY, playerWX, playerWY, targets) else null
                    if (seamlessWarp != null) {
                        out.add(
                            QuestGuide(
                                state.questId,
                                index,
                                mapId,
                                seamlessWarp.relX,
                                seamlessWarp.relY,
                                maps.getValue(seamlessWarp.targetMapId).name,
                                maps.getValue(seamlessWarp.viaMapId).name
                            )
                        )
                        continue
                    }

                    val route = firstHop(maps, mapId, targets) ?: continue
                    val tile = exits(here, route.hop)
                        .minWithOrNull(compareBy<Pair<Int, Int>>({ abs(it.first - tileX) + abs(it.second - tileY) }, { it.second }, { it.first }))
                        ?: continue
                    out.add(QuestGuide(state.questId, index, mapId, tile.first, tile.second, maps.getValue(route.target).name, maps.getValue(route.hop).name))
                }
            }
        }
        return out
    }

    private data class SeamlessWarpTarget(val relX: Int, val relY: Int, val targetMapId: Int, val viaMapId: Int, val dist: Int)

    /**
     * All map IDs seamlessly contiguous with [origin] via cardinal [MapNeighborLinks] whose `(worldX, worldY)`
     * coordinates align edge-to-edge. Maps without laid-out world coordinates yield only `setOf(origin.id)`.
     */
    private fun seamlessComponent(maps: Map<Int, MapDefinition>, origin: MapDefinition): Set<Int> {
        if (origin.worldX == null || origin.worldY == null) return setOf(origin.id)
        val visited = linkedSetOf(origin.id)
        val queue = ArrayDeque<MapDefinition>()
        queue.add(origin)
        while (queue.isNotEmpty()) {
            val m = queue.removeFirst()
            val mWX = m.worldX ?: continue
            val mWY = m.worldY ?: continue
            val n = m.neighbors
            fun tryLink(neighborId: Int, expectX: Int, expectY: Int) {
                if (neighborId == 0 || neighborId in visited) return
                val nb = maps[neighborId] ?: return
                if (nb.worldX == expectX && nb.worldY == expectY) {
                    visited.add(neighborId)
                    queue.add(nb)
                }
            }
            tryLink(n.eastMapId, mWX + m.width, mWY)
            tryLink(n.westMapId, mWX - (maps[n.westMapId]?.width ?: 0), mWY)
            tryLink(n.southMapId, mWX, mWY + m.height)
            tryLink(n.northMapId, mWX, mWY - (maps[n.northMapId]?.height ?: 0))
        }
        return visited
    }

    /** Finds the nearest warp tile anywhere inside [seamless] that leads (in 1+ hops) to any map in [targets]. */
    private fun nearestSeamlessWarpTo(
        maps: Map<Int, MapDefinition>,
        seamless: Set<Int>,
        hereWX: Int,
        hereWY: Int,
        playerWX: Int,
        playerWY: Int,
        targets: Set<Int>
    ): SeamlessWarpTarget? {
        var best: SeamlessWarpTarget? = null
        for (mid in seamless) {
            val m = maps[mid] ?: continue
            val mWX = m.worldX ?: continue
            val mWY = m.worldY ?: continue
            for (y in 0 until m.height) for (x in 0 until m.width) {
                val warp = m.cells[y * m.width + x].attribute as? TileAttribute.Warp ?: continue
                if (warp.targetMapId in seamless) continue
                val reachedTarget = if (warp.targetMapId in targets) warp.targetMapId else firstHop(maps, warp.targetMapId, targets)?.target
                if (reachedTarget != null) {
                    val wx = mWX + x
                    val wy = mWY + y
                    val dist = abs(wx - playerWX) + abs(wy - playerWY)
                    if (best == null || dist < best.dist) {
                        best = SeamlessWarpTarget(wx - hereWX, wy - hereWY, reachedTarget, warp.targetMapId, dist)
                    }
                }
            }
        }
        return best
    }

    /** The maps where an objective's target can be found: spawns for NPCs, resource nodes, or the map itself. */
    fun mapsHolding(maps: Map<Int, MapDefinition>, type: QuestObjectiveType, targetId: Int): Set<Int> = when (type) {
        QuestObjectiveType.KILL_NPC, QuestObjectiveType.TALK_TO_NPC -> maps.values.filter { m -> m.npcSpawns.any { it.npcId == targetId } }.map { it.id }.toSet()
        QuestObjectiveType.HARVEST_RESOURCE -> maps.values.filter { m -> m.cells.any { (it.attribute as? TileAttribute.ResourceNode)?.resourceId == targetId } }.map { it.id }.toSet()
        QuestObjectiveType.VISIT_MAP -> if (targetId in maps) setOf(targetId) else emptySet()
        QuestObjectiveType.COLLECT_ITEM, QuestObjectiveType.CRAFT_RECIPE -> emptySet()
    }

    private fun localTiles(map: MapDefinition, type: QuestObjectiveType, targetId: Int): List<Pair<Int, Int>> = when (type) {
        QuestObjectiveType.KILL_NPC, QuestObjectiveType.TALK_TO_NPC ->
            map.npcSpawns.filter { it.npcId == targetId }.map { it.spawnX to it.spawnY }
        QuestObjectiveType.HARVEST_RESOURCE -> buildList {
            for (y in 0 until map.height) for (x in 0 until map.width) {
                if ((map.cells[y * map.width + x].attribute as? TileAttribute.ResourceNode)?.resourceId == targetId) {
                    add(x to y)
                }
            }
        }
        QuestObjectiveType.VISIT_MAP, QuestObjectiveType.COLLECT_ITEM, QuestObjectiveType.CRAFT_RECIPE -> emptyList()
    }

    private class Route(val target: Int, val hop: Int)

    private fun firstHop(maps: Map<Int, MapDefinition>, from: Int, targets: Set<Int>): Route? {
        val hopOf = HashMap<Int, Int>()
        var frontier = listOf(from)
        val seen = hashSetOf(from)
        while (frontier.isNotEmpty()) {
            val found = frontier.filter { it in targets }.minOrNull()
            if (found != null) return Route(found, hopOf.getValue(found))
            val next = sortedSetOf<Int>()
            for (id in frontier) {
                for (n in neighbours(maps[id])) {
                    if (n in maps && seen.add(n)) {
                        hopOf[n] = if (id == from) n else hopOf.getValue(id)
                        next.add(n)
                    }
                }
            }
            frontier = next.toList()
        }
        return null
    }

    private fun neighbours(map: MapDefinition?): List<Int> {
        if (map == null) return emptyList()
        val n = map.neighbors
        val out = sortedSetOf<Int>()
        for (id in listOf(n.northMapId, n.southMapId, n.eastMapId, n.westMapId)) if (id != 0) out.add(id)
        for (cell in map.cells) (cell.attribute as? TileAttribute.Warp)?.let { out.add(it.targetMapId) }
        return out.toList()
    }

    /** The tiles of [map] that lead to map [hop]: its warp tiles, and the open tiles of each border that meets it. */
    private fun exits(map: MapDefinition, hop: Int): List<Pair<Int, Int>> {
        val tiles = mutableListOf<Pair<Int, Int>>()
        for (y in 0 until map.height) for (x in 0 until map.width) {
            if ((map.cells[y * map.width + x].attribute as? TileAttribute.Warp)?.targetMapId == hop) tiles.add(x to y)
        }
        fun open(x: Int, y: Int) = map.cells[y * map.width + x].attribute !is TileAttribute.Blocked
        val n = map.neighbors
        if (n.northMapId == hop) for (x in 0 until map.width) if (open(x, 0)) tiles.add(x to 0)
        if (n.southMapId == hop) for (x in 0 until map.width) if (open(x, map.height - 1)) tiles.add(x to map.height - 1)
        if (n.westMapId == hop) for (y in 0 until map.height) if (open(0, y)) tiles.add(0 to y)
        if (n.eastMapId == hop) for (y in 0 until map.height) if (open(map.width - 1, y)) tiles.add(map.width - 1 to y)
        return tiles
    }
}
