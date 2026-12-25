package com.morgana.domain.sim

import com.morgana.domain.entity.MapNpcInstance
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.FlowField
import com.morgana.domain.spatial.GridPathfinder
import com.morgana.domain.spatial.PathResult
import com.morgana.domain.spatial.TileCoord

internal data class FlowFieldCacheKey(
    val mapId: Int,
    val goals: List<TileCoord>,
    val maxRange: Int,
    val navVersion: Long
)

internal data class CachedNpcPath(
    val mapId: Int,
    val targetTile: TileCoord,
    val steps: List<TileCoord>,
    val cursor: Int,
    val computedAtTick: Long,
    val navVersion: Long
)

private const val MAX_FLOW_FIELD_CACHE = 32

internal fun WorldSimulation.bumpMapNavVersion(mapId: Int) {
    mapNavVersion[mapId] = (mapNavVersion[mapId] ?: 0L) + 1L
    flowFieldCache.keys.removeAll { it.mapId == mapId }
}

internal fun WorldSimulation.clearMapNavCaches(mapId: Int) {
    bumpMapNavVersion(mapId)
    npcPathCache.entries.removeAll { it.value.mapId == mapId }
}

internal fun WorldSimulation.canTraverseForPath(
    map: MapDefinition,
    from: TileCoord,
    to: TileCoord,
    dir: Direction,
    isNpc: Boolean = false,
    ignoreEntities: Boolean = false,
    ignoreObjects: Boolean = false,
    ignoreNpcInstanceId: String? = null,
    targetTile: TileCoord? = null,
    maxClimb: Int = 8,
    maxDrop: Int = 8
): Boolean {
    if (!map.isInBounds(to)) return false
    val diff = (map.getCell(to)?.elevation ?: 0) - (map.getCell(from)?.elevation ?: 0)
    if (diff > maxClimb || -diff > maxDrop) return false
    val unlocked = unlockedDoors[map.id]?.keys ?: emptySet()
    val depleted = mapResources[map.id]?.filterValues { it.depleted }?.keys ?: emptySet()
    if (!map.canTraverse(from, to, dir, isNpc = isNpc, unlockedDoors = unlocked, depletedResources = depleted)) {
        return false
    }
    if (!ignoreObjects && isTileBlockedByObject(map.id, to.x, to.y)) return false
    if (!ignoreEntities && to != targetTile) {
        val playerHere = players.values.any {
            it.isAlive(game.lifeVitalId) && it.position.mapId == map.id && it.position.tileX == to.x && it.position.tileY == to.y
        }
        if (playerHere) return false
        val npcHere = mapNpcs[map.id]?.any {
            it.isAlive && it.instanceId != ignoreNpcInstanceId && npcOccupiesTile(it, to.x, to.y)
        } ?: false
        if (npcHere) return false
    }
    return true
}

private fun WorldSimulation.tileCostFn(
    map: MapDefinition,
    useTerrainCost: Boolean,
    terrainCosts: Map<String, Int>
): (TileCoord) -> Int {
    if (!useTerrainCost && terrainCosts.isEmpty()) return { 1 }
    val catalog = com.morgana.domain.map.TilesetCatalog(tilesets.values)
    return { coord ->
        val cell = map.getCell(coord)
        if (cell == null) 1 else catalog.moveCost(cell, terrainCosts)
    }
}

internal fun WorldSimulation.findTilePath(
    mapId: Int,
    from: TileCoord,
    to: TileCoord,
    maxNodes: Int = GridPathfinder.DEFAULT_MAX_NODES,
    allowDiagonal: Boolean = false,
    stopDistance: Int = 0,
    ignoreEntities: Boolean = false,
    ignoreObjects: Boolean = false,
    maxClimb: Int = 8,
    maxDrop: Int = 8,
    useTerrainCost: Boolean = false,
    terrainCosts: Map<String, Int> = emptyMap()
): PathResult {
    val map = maps[mapId] ?: return PathResult(emptyList(), reachedGoal = false, expandedNodes = 0)
    return GridPathfinder.findPath(
        width = map.width,
        height = map.height,
        start = from,
        goal = to,
        maxNodes = maxNodes,
        allowDiagonal = allowDiagonal,
        stopDistance = stopDistance,
        canStep = { a, b, dir ->
            canTraverseForPath(
                map, a, b, dir,
                isNpc = false,
                ignoreEntities = ignoreEntities,
                ignoreObjects = ignoreObjects,
                targetTile = to,
                maxClimb = maxClimb,
                maxDrop = maxDrop
            )
        },
        tileCost = tileCostFn(map, useTerrainCost, terrainCosts),
        projection = map.projection
    )
}

internal fun WorldSimulation.reachableTilesFor(
    mapId: Int,
    from: TileCoord,
    maxSteps: Int,
    allowDiagonal: Boolean = false,
    ignoreEntities: Boolean = false,
    ignoreObjects: Boolean = false,
    maxClimb: Int = 8,
    maxDrop: Int = 8,
    useTerrainCost: Boolean = false,
    terrainCosts: Map<String, Int> = emptyMap()
): Map<TileCoord, Int> {
    val map = maps[mapId] ?: return emptyMap()
    return GridPathfinder.reachableTiles(
        width = map.width,
        height = map.height,
        start = from,
        maxSteps = maxSteps.coerceIn(0, 64),
        projection = map.projection,
        allowDiagonal = allowDiagonal,
        canStep = { a, b, dir ->
            canTraverseForPath(
                map, a, b, dir,
                isNpc = false,
                ignoreEntities = ignoreEntities,
                ignoreObjects = ignoreObjects,
                maxClimb = maxClimb,
                maxDrop = maxDrop
            )
        },
        tileCost = tileCostFn(map, useTerrainCost, terrainCosts)
    )
}

internal fun WorldSimulation.flowFieldFor(
    mapId: Int,
    goals: List<TileCoord>,
    maxRange: Int = GridPathfinder.DEFAULT_FLOW_MAX_RANGE
): FlowField? {
    val map = maps[mapId] ?: return null
    val normalized = goals
        .filter { map.isInBounds(it) }
        .distinct()
        .sortedWith(compareBy({ it.y }, { it.x }))
    if (normalized.isEmpty()) return null
    val range = maxRange.coerceIn(1, GridPathfinder.MAX_FLOW_RANGE)
    val ver = mapNavVersion[mapId] ?: 0L
    val key = FlowFieldCacheKey(mapId, normalized, range, ver)
    flowFieldCache[key]?.let { return it }
    val field = GridPathfinder.buildFlowField(mapId, map.width, map.height, normalized, range) { from, to, dir ->
        canTraverseForPath(map, from, to, dir, isNpc = false, ignoreEntities = true, ignoreObjects = false)
    }
    if (flowFieldCache.size >= MAX_FLOW_FIELD_CACHE) {
        val oldest = flowFieldCache.keys.firstOrNull()
        if (oldest != null) flowFieldCache.remove(oldest)
    }
    flowFieldCache[key] = field
    return field
}

/**
 * Computes (or advances a cached) deterministic A* path for [npc] chasing [targetTile].
 * Returns the immediate next tile to step toward, or null when already adjacent/at target or no path exists.
 */
internal fun WorldSimulation.nextNpcPathStep(
    npc: MapNpcInstance,
    map: MapDefinition,
    targetTile: TileCoord,
    maxNodes: Int,
    repathTicks: Int
): TileCoord? {
    val here = npc.tileCoord
    if (here == targetTile || here.manhattanDistanceTo(targetTile) <= 1) {
        npcPathCache.remove(npc.instanceId)
        return null
    }
    val navVer = mapNavVersion[map.id] ?: 0L
    var cached = npcPathCache[npc.instanceId]
    if (cached != null) {
        if (cached.mapId != map.id || cached.targetTile != targetTile || cached.navVersion != navVer ||
            currentTick - cached.computedAtTick >= repathTicks.coerceAtLeast(1)
        ) {
            cached = null
        } else {
            var idx = cached.cursor
            while (idx < cached.steps.size && cached.steps[idx] == here) idx += 1
            if (idx >= cached.steps.size) {
                cached = null
            } else {
                val next = cached.steps[idx]
                val dir = Direction.fromDelta(next.x - here.x, next.y - here.y)
                if (dir == null || here.manhattanDistanceTo(next) != 1 ||
                    !canTraverseForPath(map, here, next, dir, isNpc = true, ignoreEntities = true, ignoreObjects = false, ignoreNpcInstanceId = npc.instanceId, targetTile = targetTile)
                ) {
                    cached = null
                } else {
                    cached = cached.copy(cursor = idx)
                    npcPathCache[npc.instanceId] = cached
                    return next
                }
            }
        }
    }
    val result = GridPathfinder.findPath(
        width = map.width,
        height = map.height,
        start = here,
        goal = targetTile,
        maxNodes = maxNodes.coerceIn(16, GridPathfinder.MAX_ALLOWED_NODES),
        allowDiagonal = false,
        stopDistance = 1,
        canStep = { a, b, dir ->
            canTraverseForPath(map, a, b, dir, isNpc = true, ignoreEntities = true, ignoreObjects = false, ignoreNpcInstanceId = npc.instanceId, targetTile = targetTile)
        }
    )
    val steps = if (result.path.size > 1) result.path.drop(1) else emptyList()
    if (steps.isEmpty()) {
        npcPathCache.remove(npc.instanceId)
        return null
    }
    npcPathCache[npc.instanceId] = CachedNpcPath(map.id, targetTile, steps, 0, currentTick, navVer)
    return steps[0]
}
