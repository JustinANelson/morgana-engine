package com.morgana.tilegen.structure

import com.morgana.tilegen.NamedTile
import com.morgana.tilegen.TileImage
import com.morgana.tilegen.material.PaletteRamp
import com.morgana.tilegen.material.TileNoise

/**
 * A castle wall set in the `a4Layout` naming (`<name>_void|top|bot_left|center|right`) drawn as a walkable-looking rampart:
 * `void` is light flagstone with a crenellated rim on its open sides, `top` is flagstone running into a row of merlons, and
 * `bot` is the brick face with a plinth. A block of this set (see the map-builder `wall` op) reads as a stone wall you could
 * walk along, in the calm outlined style of the rest of the Citadel kit. Drawn at 32 px and scaled for other tile sizes.
 */
object CastleWalls {
    private fun hex(s: String): Int {
        val v = s.removePrefix("#").toInt(16)
        return PaletteRamp.rgba((v shr 16) and 255, (v shr 8) and 255, v and 255)
    }

    // Cool blue-slate castle stone palette with crisp dark navy-indigo outlines and bright beveled highlights.
    private val stone = intArrayOf(hex("#262b44"), hex("#505d7b"), hex("#6e7f9f"), hex("#93a5c2"), hex("#b9c9e0"), hex("#dce6f5"))
    private val brick = intArrayOf(hex("#232840"), hex("#475470"), hex("#657696"), hex("#8799b8"), hex("#a9bad4"), hex("#cfdced"))

    private enum class Side { LEFT, CENTER, RIGHT }

    private fun floor(img: TileImage, seed: Long, ox: Int, oy: Int, y0: Int, y1: Int) {
        for (y in y0..y1) for (x in 0 until 32) {
            val fy = (y + oy) / 16
            val off = if (fy % 2 == 0) 0 else 8
            val fx = (x + off + ox) / 16
            val ly = (y + oy) % 16
            val lx = (x + off + ox) % 16
            val joint = ly == 0 || lx == 0
            val bevel = ly == 1 || lx == 1
            val h = TileNoise.hash(fx, fy, seed)
            val baseTone = when {
                h > 0.78f -> stone[5]
                h < 0.22f -> stone[3]
                else -> stone[4]
            }
            img.setPixel(x, y, when {
                joint -> stone[2]
                bevel && h > 0.35f -> stone[5]
                else -> baseTone
            })
        }
    }

    private fun rim(img: TileImage, side: Side, y0: Int, y1: Int) {
        if (side == Side.CENTER) return
        for (y in y0..y1) {
            val merlon = (y / 8) % 2 == 0
            for (k in 0..7) {
                val x = if (side == Side.LEFT) k else 31 - k
                val outer = k == 0
                val innerOutline = k == 6
                val innerShadow = k == 7
                img.setPixel(x, y, when {
                    innerShadow -> stone[2]
                    !merlon -> when {
                        outer -> stone[0]
                        innerOutline -> stone[1]
                        else -> stone[2]
                    }
                    outer -> stone[0]
                    innerOutline -> stone[0]
                    k < 3 -> stone[5]
                    else -> stone[4]
                })
            }
            if (merlon && (y % 8 == 0 || y % 8 == 7)) {
                for (k in 0..6) img.setPixel(if (side == Side.LEFT) k else 31 - k, y, stone[0])
            }
        }
    }

    private fun voidTile(side: Side, seed: Long): TileImage {
        val t = TileImage(32, 32)
        floor(t, seed, 0, 0, 0, 31)
        rim(t, side, 0, 31)
        return t
    }

    private fun topTile(side: Side, seed: Long): TileImage {
        val t = TileImage(32, 32)
        floor(t, seed, 0, 0, 0, 14)
        rim(t, side, 0, 14)
        // Subtle inner drop shadow behind the front parapet.
        for (x in 0 until 32) {
            if (side == Side.LEFT && x <= 6) continue
            if (side == Side.RIGHT && x >= 25) continue
            t.setPixel(x, 14, stone[2])
        }
        // Chunky 3D merlon row along the front edge with bright lit tops and deep recessed crenels.
        for (y in 15..31) for (x in 0 until 32) {
            val m = x % 16
            val isMerlon = m in 1..11
            if (isMerlon) {
                val edge = m == 1 || m == 11 || y == 15 || y == 31
                t.setPixel(x, y, when {
                    edge -> stone[0]
                    y in 16..20 -> stone[5]
                    y == 21 -> stone[3]
                    y >= 29 -> stone[2]
                    m < 5 -> stone[4]
                    else -> stone[3]
                })
            } else {
                t.setPixel(x, y, when {
                    y == 15 || y == 31 -> stone[0]
                    y in 16..21 -> stone[1]
                    y in 22..27 -> stone[2]
                    else -> stone[3]
                })
            }
        }
        if (side == Side.LEFT) for (y in 0..31) t.setPixel(0, y, stone[0])
        if (side == Side.RIGHT) for (y in 0..31) t.setPixel(31, y, stone[0])
        return t
    }

    private fun botTile(side: Side, seed: Long): TileImage {
        val t = TileImage(32, 32)
        for (y in 0 until 32) for (x in 0 until 32) {
            val course = y / 8
            val off = if (course % 2 == 0) 0 else 8
            val bx = (x + off) / 16
            val ly = y % 8
            val lx = (x + off) % 16
            val joint = ly == 0 || lx == 0
            val h = TileNoise.hash(bx, course, seed + 5)
            var c = when {
                joint -> brick[1]
                ly == 1 && h > 0.35f -> brick[4]
                h > 0.72f -> brick[4]
                h < 0.22f -> brick[2]
                else -> brick[3]
            }
            if (y < 4) c = if (y == 0) brick[0] else brick[1]          // corbel overhang shade under merlons
            if (y == 26) c = brick[4]                                  // plinth top bevel
            if (y >= 27) c = if (y == 31) brick[0] else if (joint) brick[0] else brick[2]  // stepped plinth
            t.setPixel(x, y, c)
        }
        // Arched dark arrow-slit embrasure with recessed stone sill.
        for (y in 9..20) {
            t.setPixel(14, y, brick[1])
            t.setPixel(15, y, brick[0])
            t.setPixel(16, y, brick[0])
            t.setPixel(17, y, brick[4])
        }
        t.setPixel(15, 8, brick[1]); t.setPixel(16, 8, brick[1])
        t.setPixel(14, 21, brick[4]); t.setPixel(15, 21, brick[5]); t.setPixel(16, 21, brick[5]); t.setPixel(17, 21, brick[4])
        if (side == Side.LEFT) for (y in 0..31) t.setPixel(0, y, brick[0])
        if (side == Side.RIGHT) for (y in 0..31) t.setPixel(31, y, brick[0])
        return t
    }

    private fun scale(t: TileImage, size: Int): TileImage {
        if (size == 32) return t
        val out = TileImage(size, size)
        for (y in 0 until size) for (x in 0 until size) out.setPixel(x, y, t.getPixel(x * 32 / size, y * 32 / size))
        return out
    }

    fun generate(name: String, tileSize: Int, seed: Long = 11L): List<NamedTile> {
        val sides = listOf(Side.LEFT to "left", Side.CENTER to "center", Side.RIGHT to "right")
        val out = ArrayList<NamedTile>()
        for ((part, f) in listOf<Pair<String, (Side, Long) -> TileImage>>("void" to ::voidTile, "top" to ::topTile, "bot" to ::botTile)) {
            for ((side, label) in sides) out += NamedTile("${name}_${part}_$label", scale(f(side, seed), tileSize))
        }
        return out
    }
}
