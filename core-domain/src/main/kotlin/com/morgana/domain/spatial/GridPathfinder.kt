package com.morgana.domain.spatial

import com.morgana.domain.map.MapProjection
import kotlin.math.abs

/** Result of a bounded deterministic A* search. [path] starts at `start` (`path.drop(1)` are the steps to take). */
data class PathResult(
    val path: List<TileCoord>,
    val reachedGoal: Boolean,
    val expandedNodes: Int
)

/**
 * Multi-source BFS flow field over one map grid. Each reachable tile stores the cardinal [Direction] that moves
 * closer to the nearest goal and the step [distance] (`-1` when unreachable or out of range).
 */
class FlowField(
    val mapId: Int,
    val width: Int,
    val height: Int,
    val goals: List<TileCoord>,
    val nextDir: Array<Direction?>,
    val distance: IntArray
) {
    fun stepFrom(tile: TileCoord): Direction? {
        if (tile.x !in 0 until width || tile.y !in 0 until height) return null
        return nextDir[tile.y * width + tile.x]
    }

    fun distanceFrom(tile: TileCoord): Int {
        if (tile.x !in 0 until width || tile.y !in 0 until height) return -1
        return distance[tile.y * width + tile.x]
    }
}

/**
 * Pure deterministic grid pathfinding (bounded A* and multi-source flow fields).
 * Uses integer costs (10 cardinal, 14 diagonal) and deterministic tie-breaking `(f, h, y, x)` so identical maps
 * and inputs always produce identical paths across runs and platforms.
 */
object GridPathfinder {
    const val DEFAULT_MAX_NODES = 256
    const val MAX_ALLOWED_NODES = 4096
    const val DEFAULT_FLOW_MAX_RANGE = 64
    const val MAX_FLOW_RANGE = 256

    private const val CARDINAL_COST = 10
    private const val DIAGONAL_COST = 14

    private val DIAGONALS = listOf(
        Direction.UP_LEFT,
        Direction.UP_RIGHT,
        Direction.DOWN_LEFT,
        Direction.DOWN_RIGHT
    )

    private class OpenNode(val idx: Int, val g: Int, val h: Int, val x: Int, val y: Int) : Comparable<OpenNode> {
        val f: Int = g + h
        override fun compareTo(other: OpenNode): Int {
            val cf = f.compareTo(other.f)
            if (cf != 0) return cf
            val ch = h.compareTo(other.h)
            if (ch != 0) return ch
            val cy = y.compareTo(other.y)
            if (cy != 0) return cy
            return x.compareTo(other.x)
        }
    }

    private class OpenHeap {
        private val items = ArrayList<OpenNode>()

        fun isNotEmpty(): Boolean = items.isNotEmpty()

        fun add(node: OpenNode) {
            items.add(node)
            var idx = items.size - 1
            while (idx > 0) {
                val parent = (idx - 1) ushr 1
                if (items[idx] >= items[parent]) break
                val tmp = items[idx]
                items[idx] = items[parent]
                items[parent] = tmp
                idx = parent
            }
        }

        fun poll(): OpenNode {
            val top = items[0]
            val last = items.removeAt(items.size - 1)
            if (items.isNotEmpty()) {
                items[0] = last
                var idx = 0
                val n = items.size
                while (true) {
                    val left = (idx shl 1) + 1
                    val right = left + 1
                    var smallest = idx
                    if (left < n && items[left] < items[smallest]) smallest = left
                    if (right < n && items[right] < items[smallest]) smallest = right
                    if (smallest == idx) break
                    val tmp = items[idx]
                    items[idx] = items[smallest]
                    items[smallest] = tmp
                    idx = smallest
                }
            }
            return top
        }
    }

    private fun heuristic(x: Int, y: Int, gx: Int, gy: Int, allowDiagonal: Boolean): Int {
        val dx = abs(gx - x)
        val dy = abs(gy - y)
        return if (allowDiagonal) {
            val diag = minOf(dx, dy)
            val straight = maxOf(dx, dy) - diag
            diag * DIAGONAL_COST + straight * CARDINAL_COST
        } else {
            (dx + dy) * CARDINAL_COST
        }
    }

    private fun distanceToGoal(x: Int, y: Int, gx: Int, gy: Int, allowDiagonal: Boolean): Int {
        val dx = abs(gx - x)
        val dy = abs(gy - y)
        return if (allowDiagonal) maxOf(dx, dy) else dx + dy
    }

    /**
     * Finds a deterministic path from [start] to [goal] (or within [stopDistance] tiles of [goal]).
     * When [goal] is unreachable or [maxNodes] is exhausted, returns the path to the reached tile closest to [goal]
     * with `reachedGoal = false`.
     */
    fun findPath(
        width: Int,
        height: Int,
        start: TileCoord,
        goal: TileCoord,
        maxNodes: Int = DEFAULT_MAX_NODES,
        allowDiagonal: Boolean = false,
        stopDistance: Int = 0,
        canStep: (from: TileCoord, to: TileCoord, dir: Direction) -> Boolean,
        tileCost: (TileCoord) -> Int = { 1 },
        projection: MapProjection = MapProjection.ORTHOGONAL
    ): PathResult {
        if (width <= 0 || height <= 0 || start.x !in 0 until width || start.y !in 0 until height) {
            return PathResult(emptyList(), reachedGoal = false, expandedNodes = 0)
        }
        val isHex = (projection == MapProjection.HEX)
        fun distGoal(x: Int, y: Int): Int =
            if (isHex) GridProjection.hexDistance(TileCoord(x, y), goal)
            else distanceToGoal(x, y, goal.x, goal.y, allowDiagonal)
        fun hGoal(x: Int, y: Int): Int =
            if (isHex) GridProjection.hexDistance(TileCoord(x, y), goal) * CARDINAL_COST
            else heuristic(x, y, goal.x, goal.y, allowDiagonal)

        val stop = stopDistance.coerceAtLeast(0)
        if (distGoal(start.x, start.y) <= stop) {
            return PathResult(listOf(start), reachedGoal = true, expandedNodes = 0)
        }
        if (goal.x !in 0 until width || goal.y !in 0 until height) {
            return PathResult(listOf(start), reachedGoal = false, expandedNodes = 0)
        }

        val limit = maxNodes.coerceIn(1, MAX_ALLOWED_NODES)
        val total = width * height
        val gScore = IntArray(total) { Int.MAX_VALUE }
        val parent = IntArray(total) { -1 }
        val closed = BooleanArray(total)

        val startIdx = start.y * width + start.x
        val startH = hGoal(start.x, start.y)
        gScore[startIdx] = 0
        parent[startIdx] = startIdx

        val open = OpenHeap()
        open.add(OpenNode(startIdx, 0, startH, start.x, start.y))

        var bestIdx = startIdx
        var bestH = startH
        var bestGoalIdx = -1
        var expanded = 0

        val neighbors = if (allowDiagonal) Direction.CARDINALS + DIAGONALS else Direction.CARDINALS

        while (open.isNotEmpty() && expanded < limit) {
            val cur = open.poll()
            if (closed[cur.idx]) continue
            closed[cur.idx] = true
            expanded += 1

            if (cur.h < bestH || (cur.h == bestH && cur.idx < bestIdx)) {
                bestH = cur.h
                bestIdx = cur.idx
            }
            if (distGoal(cur.x, cur.y) <= stop) {
                bestGoalIdx = cur.idx
                break
            }

            val from = TileCoord(cur.x, cur.y)
            if (isHex) {
                for (to in GridProjection.hexNeighbors(from)) {
                    if (to.x !in 0 until width || to.y !in 0 until height) continue
                    val nIdx = to.y * width + to.x
                    if (closed[nIdx]) continue
                    val dir = Direction.fromDelta((to.x - cur.x).coerceIn(-1, 1), (to.y - cur.y).coerceIn(-1, 1)) ?: Direction.RIGHT
                    if (!canStep(from, to, dir)) continue
                    val weight = tileCost(to).coerceAtLeast(1)
                    val tentativeG = cur.g + CARDINAL_COST * weight
                    if (tentativeG < gScore[nIdx]) {
                        gScore[nIdx] = tentativeG
                        parent[nIdx] = cur.idx
                        open.add(OpenNode(nIdx, tentativeG, hGoal(to.x, to.y), to.x, to.y))
                    }
                }
            } else {
                for (dir in neighbors) {
                    val nx = cur.x + dir.dx
                    val ny = cur.y + dir.dy
                    if (nx !in 0 until width || ny !in 0 until height) continue
                    val nIdx = ny * width + nx
                    if (closed[nIdx]) continue
                    val to = TileCoord(nx, ny)
                    val isDiag = dir.dx != 0 && dir.dy != 0
                    if (isDiag) {
                        val cornerX = TileCoord(nx, cur.y)
                        val cornerY = TileCoord(cur.x, ny)
                        val dirX = Direction.fromDelta(dir.dx, 0) ?: continue
                        val dirY = Direction.fromDelta(0, dir.dy) ?: continue
                        if (!canStep(from, cornerX, dirX) || !canStep(from, cornerY, dirY)) continue
                    }
                    if (!canStep(from, to, dir)) continue

                    val stepBase = if (isDiag) DIAGONAL_COST else CARDINAL_COST
                    val weight = tileCost(to).coerceAtLeast(1)
                    val tentativeG = cur.g + stepBase * weight
                    if (tentativeG < gScore[nIdx]) {
                        gScore[nIdx] = tentativeG
                        parent[nIdx] = cur.idx
                        open.add(OpenNode(nIdx, tentativeG, hGoal(nx, ny), nx, ny))
                    }
                }
            }
        }

        val endIdx = if (bestGoalIdx != -1) bestGoalIdx else bestIdx
        val path = ArrayList<TileCoord>()
        var at = endIdx
        while (at != -1) {
            path.add(TileCoord(at % width, at / width))
            if (at == startIdx) break
            at = parent[at]
        }
        path.reverse()
        return PathResult(path, reachedGoal = (bestGoalIdx != -1), expandedNodes = expanded)
    }

    /**
     * Bounded deterministic Dijkstra/BFS returning every tile reachable from [start] within [maxSteps] movement cost
     * (supporting `ORTHOGONAL`, `ISOMETRIC`, and `HEX` projections), ordered deterministically by `(cost, y, x)`.
     */
    fun reachableTiles(
        width: Int,
        height: Int,
        start: TileCoord,
        maxSteps: Int,
        projection: MapProjection = MapProjection.ORTHOGONAL,
        allowDiagonal: Boolean = false,
        canStep: (from: TileCoord, to: TileCoord, dir: Direction) -> Boolean,
        tileCost: (TileCoord) -> Int = { 1 }
    ): Map<TileCoord, Int> {
        if (width <= 0 || height <= 0 || maxSteps < 0 || start.x !in 0 until width || start.y !in 0 until height) {
            return emptyMap()
        }
        val total = width * height
        val dist = IntArray(total) { Int.MAX_VALUE }
        val startIdx = start.y * width + start.x
        dist[startIdx] = 0
        val open = OpenHeap()
        open.add(OpenNode(startIdx, 0, 0, start.x, start.y))
        val isHex = (projection == MapProjection.HEX)
        val dirs = if (allowDiagonal || projection == MapProjection.ISOMETRIC) Direction.CARDINALS + DIAGONALS else Direction.CARDINALS

        while (open.isNotEmpty()) {
            val cur = open.poll()
            if (cur.g > dist[cur.idx]) continue
            if (cur.g >= maxSteps) continue
            val from = TileCoord(cur.x, cur.y)
            val steps: List<Pair<TileCoord, Direction>> = if (isHex) {
                GridProjection.hexNeighbors(from).map { to ->
                    val d = Direction.fromDelta((to.x - cur.x).coerceIn(-1, 1), (to.y - cur.y).coerceIn(-1, 1)) ?: Direction.RIGHT
                    to to d
                }
            } else {
                dirs.map { d -> TileCoord(cur.x + d.dx, cur.y + d.dy) to d }
            }
            for ((to, dir) in steps) {
                if (to.x !in 0 until width || to.y !in 0 until height) continue
                if (!canStep(from, to, dir)) continue
                val nextCost = cur.g + tileCost(to).coerceAtLeast(1)
                if (nextCost > maxSteps) continue
                val nIdx = to.y * width + to.x
                if (nextCost < dist[nIdx]) {
                    dist[nIdx] = nextCost
                    open.add(OpenNode(nIdx, nextCost, 0, to.x, to.y))
                }
            }
        }

        val entries = ArrayList<Pair<TileCoord, Int>>()
        for (y in 0 until height) {
            for (x in 0 until width) {
                val c = dist[y * width + x]
                if (c <= maxSteps) entries.add(TileCoord(x, y) to c)
            }
        }
        entries.sortWith(compareBy({ it.second }, { it.first.y }, { it.first.x }))
        val out = LinkedHashMap<TileCoord, Int>(entries.size)
        for ((coord, cost) in entries) out[coord] = cost
        return out
    }

    /**
     * Builds a cardinal flow field expanding outward from [goals] up to [maxRange] steps.
     * For each neighbor `u` stepping in direction `dir` toward a visited tile `v`, [canStepToGoal] is checked
     * as `canStepToGoal(u, v, dir)` so one-way directional walls are respected accurately.
     */
    fun buildFlowField(
        mapId: Int,
        width: Int,
        height: Int,
        goals: List<TileCoord>,
        maxRange: Int = DEFAULT_FLOW_MAX_RANGE,
        canStepToGoal: (from: TileCoord, to: TileCoord, dir: Direction) -> Boolean
    ): FlowField {
        val total = (width * height).coerceAtLeast(0)
        val nextDir = arrayOfNulls<Direction>(total)
        val distance = IntArray(total) { -1 }
        if (width <= 0 || height <= 0 || goals.isEmpty()) {
            return FlowField(mapId, width.coerceAtLeast(0), height.coerceAtLeast(0), emptyList(), nextDir, distance)
        }
        val range = maxRange.coerceIn(1, MAX_FLOW_RANGE)
        val cleanGoals = goals
            .filter { it.x in 0 until width && it.y in 0 until height }
            .distinct()
            .sortedWith(compareBy({ it.y }, { it.x }))

        val queue = ArrayDeque<Int>()
        for (g in cleanGoals) {
            val idx = g.y * width + g.x
            distance[idx] = 0
            queue.addLast(idx)
        }

        while (queue.isNotEmpty()) {
            val vIdx = queue.removeFirst()
            val vDist = distance[vIdx]
            if (vDist >= range) continue
            val vx = vIdx % width
            val vy = vIdx / width
            val v = TileCoord(vx, vy)
            for (dirToGoal in Direction.CARDINALS) {
                // Neighbor u sits opposite dirToGoal from v, so stepping from u in dirToGoal lands on v.
                val ux = vx - dirToGoal.dx
                val uy = vy - dirToGoal.dy
                if (ux !in 0 until width || uy !in 0 until height) continue
                val uIdx = uy * width + ux
                if (distance[uIdx] != -1) continue
                val u = TileCoord(ux, uy)
                if (!canStepToGoal(u, v, dirToGoal)) continue
                distance[uIdx] = vDist + 1
                nextDir[uIdx] = dirToGoal
                queue.addLast(uIdx)
            }
        }
        return FlowField(mapId, width, height, cleanGoals, nextDir, distance)
    }
}
