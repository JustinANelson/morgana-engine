package com.morgana.domain.spatial

import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.sqrt

/** Result of an integer Bresenham raycast across a tile grid. */
data class RaycastHit(
    val hit: Boolean,
    val tileX: Int,
    val tileY: Int,
    val lastOpenX: Int,
    val lastOpenY: Int,
    val steps: Int
)

/**
 * Pure deterministic 2D grid visibility helpers: Bresenham raycasting, symmetric line-of-sight, 8-octant recursive
 * shadowcasting FOV, and directional vision-cone checks. Uses no clock, randomness, or `java.util.*`.
 */
object GridVisibility {
    const val MAX_RADIUS = 48
    const val DEFAULT_MAX_RAY_STEPS = 128
    const val MAX_RAY_STEPS = 512

    // Standard 8-octant transform multipliers (xx, xy, yx, yy) matching classic recursive shadowcasting.
    private val OCTANT_XX = intArrayOf(1, 0, 0, -1, -1, 0, 0, 1)
    private val OCTANT_XY = intArrayOf(0, 1, -1, 0, 0, -1, 1, 0)
    private val OCTANT_YX = intArrayOf(0, 1, 1, 0, 0, -1, -1, 0)
    private val OCTANT_YY = intArrayOf(1, 0, 0, 1, -1, 0, 0, -1)

    /**
     * Walks an integer Bresenham ray from ([x0], [y0]) toward ([x1], [y1]) up to [maxSteps].
     * The origin is never treated as blocking; stops on the first out-of-bounds or opaque tile.
     */
    fun raycast(
        width: Int,
        height: Int,
        x0: Int,
        y0: Int,
        x1: Int,
        y1: Int,
        maxSteps: Int = DEFAULT_MAX_RAY_STEPS,
        isOpaque: (Int, Int) -> Boolean
    ): RaycastHit {
        val limit = maxSteps.coerceIn(1, MAX_RAY_STEPS)
        val dx = abs(x1 - x0)
        val dy = -abs(y1 - y0)
        val sx = if (x0 < x1) 1 else -1
        val sy = if (y0 < y1) 1 else -1
        var err = dx + dy
        var x = x0
        var y = y0
        var prevX = x0
        var prevY = y0
        var steps = 0

        while (true) {
            if (x == x1 && y == y1) {
                return RaycastHit(hit = false, tileX = x, tileY = y, lastOpenX = x, lastOpenY = y, steps = steps)
            }
            if (steps >= limit) {
                return RaycastHit(hit = false, tileX = x, tileY = y, lastOpenX = prevX, lastOpenY = prevY, steps = steps)
            }
            val e2 = 2 * err
            if (e2 >= dy) { err += dy; x += sx }
            if (e2 <= dx) { err += dx; y += sy }
            steps += 1
            if (x !in 0 until width || y !in 0 until height || isOpaque(x, y)) {
                return RaycastHit(hit = true, tileX = x, tileY = y, lastOpenX = prevX, lastOpenY = prevY, steps = steps)
            }
            prevX = x
            prevY = y
        }
    }

    /**
     * True when no opaque tile stands strictly between ([x0], [y0]) and ([x1], [y1]).
     * Starts at the lexicographically smaller endpoint so `A -> B` and `B -> A` always agree.
     */
    fun hasLineOfSight(
        width: Int,
        height: Int,
        x0: Int,
        y0: Int,
        x1: Int,
        y1: Int,
        isOpaque: (Int, Int) -> Boolean
    ): Boolean {
        if (x0 !in 0 until width || y0 !in 0 until height || x1 !in 0 until width || y1 !in 0 until height) {
            return false
        }
        val (ax, ay, bx, by) = if (x0 < x1 || (x0 == x1 && y0 <= y1)) {
            intArrayOf(x0, y0, x1, y1)
        } else {
            intArrayOf(x1, y1, x0, y0)
        }
        val dx = abs(bx - ax)
        val dy = -abs(by - ay)
        val sx = if (ax < bx) 1 else -1
        val sy = if (ay < by) 1 else -1
        var err = dx + dy
        var x = ax
        var y = ay
        while (true) {
            if (x == bx && y == by) return true
            if (!(x == ax && y == ay) && isOpaque(x, y)) return false
            val e2 = 2 * err
            if (e2 >= dy) { err += dy; x += sx }
            if (e2 <= dx) { err += dx; y += sy }
        }
    }

    /**
     * Computes 8-octant recursive shadowcasting field-of-view around ([originX], [originY]) within [radius] tiles
     * (Euclidean disc `dx*dx + dy*dy <= r*r`). Opaque tiles directly struck by a visible ray are marked visible
     * so room walls render cleanly, while everything behind them stays hidden.
     */
    fun computeFov(
        width: Int,
        height: Int,
        originX: Int,
        originY: Int,
        radius: Int,
        isOpaque: (Int, Int) -> Boolean
    ): BooleanArray {
        val visible = BooleanArray((width * height).coerceAtLeast(0))
        if (width <= 0 || height <= 0) return visible
        val r = radius.coerceIn(0, MAX_RADIUS)
        val rSq = r * r
        if (originX in 0 until width && originY in 0 until height) {
            visible[originY * width + originX] = true
        }
        if (r == 0) return visible

        fun castLight(
            row: Int,
            startSlopeIn: Double,
            endSlope: Double,
            xx: Int,
            xy: Int,
            yx: Int,
            yy: Int
        ) {
            var startSlope = startSlopeIn
            if (startSlope < endSlope) return
            var nextStartSlope = startSlope
            for (i in row..r) {
                var blocked = false
                val dy = -i
                for (dx in -i..0) {
                    val leftSlope = (dx - 0.5) / (dy + 0.5)
                    val rightSlope = (dx + 0.5) / (dy - 0.5)
                    if (startSlope < rightSlope) continue
                    if (endSlope > leftSlope) break

                    val mapX = originX + dx * xx + dy * xy
                    val mapY = originY + dx * yx + dy * yy
                    val inBounds = mapX in 0 until width && mapY in 0 until height
                    if (inBounds && dx * dx + dy * dy <= rSq) {
                        visible[mapY * width + mapX] = true
                    }
                    val opaque = !inBounds || isOpaque(mapX, mapY)
                    if (blocked) {
                        if (opaque) {
                            nextStartSlope = rightSlope
                            continue
                        } else {
                            blocked = false
                            startSlope = nextStartSlope
                        }
                    } else if (opaque && i < r) {
                        blocked = true
                        castLight(i + 1, startSlope, leftSlope, xx, xy, yx, yy)
                        nextStartSlope = rightSlope
                    }
                }
                if (blocked) break
            }
        }

        for (oct in 0 until 8) {
            castLight(1, 1.0, 0.0, OCTANT_XX[oct], OCTANT_XY[oct], OCTANT_YX[oct], OCTANT_YY[oct])
        }
        return visible
    }

    /** True when offset ([dx], [dy]) lies inside a vision cone centered on [facing] with half-angle [coneHalfAngleDeg]. */
    fun inVisionCone(dx: Int, dy: Int, facing: Direction, coneHalfAngleDeg: Int): Boolean {
        if (dx == 0 && dy == 0) return true
        val clamped = coneHalfAngleDeg.coerceIn(1, 180)
        if (clamped >= 180) return true
        val fl = sqrt((facing.dx * facing.dx + facing.dy * facing.dy).toDouble())
        val vl = sqrt((dx * dx + dy * dy).toDouble())
        if (fl == 0.0 || vl == 0.0) return true
        val dot = (dx * facing.dx + dy * facing.dy) / (vl * fl)
        return dot >= cos(clamped * kotlin.math.PI / 180.0) - 1e-9
    }

    /** Returns visible tiles in deterministic row-major `(y, x)` order, optionally clipped to a vision cone. */
    fun visibleTiles(
        width: Int,
        height: Int,
        originX: Int,
        originY: Int,
        radius: Int,
        isOpaque: (Int, Int) -> Boolean,
        facing: Direction? = null,
        coneHalfAngleDeg: Int = 180
    ): List<TileCoord> {
        val fov = computeFov(width, height, originX, originY, radius, isOpaque)
        val out = ArrayList<TileCoord>()
        val useCone = facing != null && coneHalfAngleDeg < 180
        for (y in 0 until height) {
            for (x in 0 until width) {
                if (!fov[y * width + x]) continue
                if (useCone && !inVisionCone(x - originX, y - originY, facing!!, coneHalfAngleDeg)) continue
                out.add(TileCoord(x, y))
            }
        }
        return out
    }
}
