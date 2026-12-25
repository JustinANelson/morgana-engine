package com.morgana.domain.spatial

import com.morgana.domain.map.MapProjection
import kotlin.math.abs
import kotlin.math.floor
import kotlin.math.roundToInt

/**
 * Pure deterministic grid projection & neighborhood math for `ORTHOGONAL`,
 * 2:1 diamond `ISOMETRIC`, and pointy-top odd-r `HEX` maps.
 * Mirrored bit-for-bit in `client-cpp/src/render/GridProjection.hpp`.
 */
object GridProjection {
    private const val SQRT3_HALF = 0.8660254f
    private const val INV_SQRT3 = 0.57735027f

    /** Projects fractional tile coordinates `(tx, ty)` to projected world pixels at center of that tile. */
    fun tileToProjected(tx: Float, ty: Float, tileSize: Float, projection: MapProjection): Pair<Float, Float> {
        val ts = tileSize.coerceAtLeast(1f)
        return when (projection) {
            MapProjection.ORTHOGONAL -> (tx + 0.5f) * ts to (ty + 0.5f) * ts
            MapProjection.ISOMETRIC -> (tx - ty) * ts to (tx + ty) * (ts * 0.5f)
            MapProjection.HEX -> {
                val odd = (floor(ty + 0.5f).toInt() and 1) != 0
                val x = (tx + if (odd) 0.5f else 0f) * ts
                val y = ty * (ts * SQRT3_HALF)
                x to y
            }
        }
    }

    /** Inverts projected world pixels `(wx, wy)` back to the containing discrete [TileCoord]. */
    fun projectedToTile(wx: Float, wy: Float, tileSize: Float, projection: MapProjection): TileCoord {
        val ts = tileSize.coerceAtLeast(1f)
        return when (projection) {
            MapProjection.ORTHOGONAL -> TileCoord(floor(wx / ts).toInt(), floor(wy / ts).toInt())
            MapProjection.ISOMETRIC -> {
                val u = wx / ts
                val v = wy / (ts * 0.5f)
                val tx = floor((u + v) * 0.5f + 0.5f).toInt()
                val ty = floor((v - u) * 0.5f + 0.5f).toInt()
                TileCoord(tx, ty)
            }
            MapProjection.HEX -> {
                val r = ts * INV_SQRT3
                val qf = (INV_SQRT3 * wx - (1f / 3f) * wy) / r
                val rf = ((2f / 3f) * wy) / r
                val sf = -qf - rf
                var rq = qf.roundToInt()
                var rr = rf.roundToInt()
                val rs = sf.roundToInt()
                val dq = abs(rq - qf)
                val dr = abs(rr - rf)
                val ds = abs(rs - sf)
                if (dq > dr && dq > ds) {
                    rq = -rr - rs
                } else if (dr > ds) {
                    rr = -rq - rs
                }
                val col = rq + ((rr - (rr and 1)) shr 1)
                TileCoord(col, rr)
            }
        }
    }

    /** Exact 6 neighbors for a pointy-top odd-r hex tile. */
    fun hexNeighbors(coord: TileCoord): List<TileCoord> {
        val odd = (coord.y and 1) != 0
        return if (odd) {
            listOf(
                TileCoord(coord.x + 1, coord.y),
                TileCoord(coord.x, coord.y - 1),
                TileCoord(coord.x + 1, coord.y - 1),
                TileCoord(coord.x - 1, coord.y),
                TileCoord(coord.x, coord.y + 1),
                TileCoord(coord.x + 1, coord.y + 1)
            )
        } else {
            listOf(
                TileCoord(coord.x + 1, coord.y),
                TileCoord(coord.x - 1, coord.y - 1),
                TileCoord(coord.x, coord.y - 1),
                TileCoord(coord.x - 1, coord.y),
                TileCoord(coord.x - 1, coord.y + 1),
                TileCoord(coord.x, coord.y + 1)
            )
        }
    }

    /** Exact cube distance between two pointy-top odd-r hex tiles. */
    fun hexDistance(a: TileCoord, b: TileCoord): Int {
        val aq = a.x - ((a.y - (a.y and 1)) shr 1)
        val ar = a.y
        val bq = b.x - ((b.y - (b.y and 1)) shr 1)
        val br = b.y
        val dq = abs(aq - bq)
        val dr = abs(ar - br)
        val ds = abs((-aq - ar) - (-bq - br))
        return maxOf(dq, dr, ds)
    }

    /** Canonical neighbors for [coord] under [projection] (4-way orthogonal, 8-way iso, 6-way hex). */
    fun neighborsFor(coord: TileCoord, projection: MapProjection): List<TileCoord> = when (projection) {
        MapProjection.ORTHOGONAL -> Direction.CARDINALS.map { coord.step(it) }
        MapProjection.ISOMETRIC -> Direction.entries.map { coord.step(it) }
        MapProjection.HEX -> hexNeighbors(coord)
    }

    /** Grid distance between [a] and [b] under [projection]. */
    fun distanceFor(a: TileCoord, b: TileCoord, projection: MapProjection): Int = when (projection) {
        MapProjection.ORTHOGONAL -> a.manhattanDistanceTo(b)
        MapProjection.ISOMETRIC -> a.chebyshevDistanceTo(b)
        MapProjection.HEX -> hexDistance(a, b)
    }
}
