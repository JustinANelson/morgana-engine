package com.morgana.tilegen.structure

import com.morgana.tilegen.NamedTile
import com.morgana.tilegen.TileImage
import com.morgana.tilegen.material.PaletteRamp
import com.morgana.tilegen.material.TileNoise
import kotlin.math.PI
import kotlin.math.abs
import kotlin.math.atan2
import kotlin.math.floor
import kotlin.math.roundToInt
import kotlin.math.sqrt

/** The designs a [StampGenerator] can draw. */
enum class StampKind {
    /**
     * A square paved panel: concentric rings of curved paving stones round a carved centre medallion (an eight-point star),
     * one ring laid in a contrasting band stone, a thin inlaid ring of the accent colour, and a bevelled frame of the band
     * stone round the edge. The rings run on into the corners as arcs. Meant to sit round a fountain or a gate.
     */
    RADIAL_PAVING
}

/**
 * Stamps (meta-tiles): a ground design drawn as one picture across several tiles and then cut into them, for things no single
 * repeating tile can show (a ring of pavers round a centrepiece, an inlaid border). Tile (x, y) of a stamp is
 * `<name>_s<x>_<y>`; every tile is opaque, so a map builder can lay the stamp straight onto the ground.
 */
class StampGenerator(private val seed: Long = 1337L, private val tileSize: Int = 32) {

    /**
     * Draws a [kind] stamp [widthTiles] x [heightTiles] tiles in the [main] stone ramp, with [band] for the frame, the band
     * ring and the medallion star, and [accent] for the inlay. [ringWidth] and [stoneLength] are the paving stones' depth and
     * length in pixels; [centerRadius] the medallion's radius in pixels.
     */
    fun draw(
        kind: StampKind, widthTiles: Int, heightTiles: Int, main: PaletteRamp, band: PaletteRamp, accent: Int,
        ringWidth: Float = 13f, stoneLength: Float = 15f, centerRadius: Float = 28f
    ): TileImage = when (kind) {
        StampKind.RADIAL_PAVING -> radialPaving(widthTiles * tileSize, heightTiles * tileSize, main, band, accent, ringWidth, stoneLength, centerRadius)
    }

    /** [draw], cut into tiles named `<name>_s<x>_<y>` in reading order. */
    fun generate(name: String, kind: StampKind, widthTiles: Int, heightTiles: Int, main: PaletteRamp, band: PaletteRamp, accent: Int,
                 ringWidth: Float = 13f, stoneLength: Float = 15f, centerRadius: Float = 28f, finish: (TileImage) -> TileImage = { it }): List<NamedTile> {
        val whole = finish(draw(kind, widthTiles, heightTiles, main, band, accent, ringWidth, stoneLength, centerRadius))
        return (0 until heightTiles).flatMap { y ->
            (0 until widthTiles).map { x -> NamedTile("${name}_s${x}_$y", whole.crop(x * tileSize, y * tileSize, tileSize, tileSize)) }
        }
    }

    private fun radialPaving(
        w: Int, h: Int, main: PaletteRamp, band: PaletteRamp, accent: Int, ringWidth: Float, stoneLength: Float, centerRadius: Float
    ): TileImage {
        val out = TileImage(w, h)
        val m = main.colors
        val b = band.colors
        fun mt(i: Int) = m[i.coerceIn(0, m.lastIndex)]
        fun bt(i: Int) = b[i.coerceIn(0, b.lastIndex)]
        val mh = m.lastIndex
        val bh = b.lastIndex
        val cx = w / 2f
        val cy = h / 2f
        val frame = (tileSize / 5).coerceAtLeast(4)
        val inner = minOf(w, h) / 2f - frame
        // The band ring is the third ring; the inlay sits on the outermost ring boundary that still closes inside the frame.
        val bandRing = 2
        var inlayRing = 0
        while (centerRadius + (inlayRing + 2) * ringWidth < inner - 3f) inlayRing++
        val inlayR = centerRadius + (inlayRing + 1) * ringWidth

        // Stone ids: medallion = -1, then ring * 4096 + stone.
        val id = IntArray(w * h)
        for (py in 0 until h) for (px in 0 until w) {
            val dx = px + 0.5f - cx
            val dy = py + 0.5f - cy
            val r = sqrt(dx * dx + dy * dy)
            if (r < centerRadius) { id[py * w + px] = -1; continue }
            val ring = floor((r - centerRadius) / ringWidth).toInt()
            val mid = centerRadius + (ring + 0.5f) * ringWidth
            val n = (2f * PI.toFloat() * mid / stoneLength).roundToInt().coerceAtLeast(6)
            val theta = (atan2(dy, dx) / (2f * PI.toFloat()) + 1f) % 1f
            val a = theta * n + if (ring % 2 == 1) 0.5f else 0f
            id[py * w + px] = ring * 4096 + (floor(a).toInt() % n)
        }
        fun at(x: Int, y: Int) = id[y.coerceIn(0, h - 1) * w + x.coerceIn(0, w - 1)]
        fun joint(x: Int, y: Int): Boolean { val v = at(x, y); return v != at(x + 1, y) || v != at(x, y + 1) }

        for (py in 0 until h) for (px in 0 until w) {
            val k = at(px, py)
            val dx = px + 0.5f - cx
            val dy = py + 0.5f - cy
            val r = sqrt(dx * dx + dy * dy)
            val color: Int
            if (k == -1) {
                // Medallion: a band-stone eight-point star on a pale disc, a dark rim and an accent spark at the very centre.
                val theta = atan2(dy, dx)
                val tri = abs(((theta * 8f / PI.toFloat()) % 2f + 2f) % 2f - 1f)  // 1 at the star's points, 0 between
                val star = centerRadius * (0.38f + 0.5f * tri)
                color = when {
                    r > centerRadius - 1.5f -> mt(0)
                    r < 2.2f -> accent
                    r < star - 1f -> if (dx + dy < 0f) bt(bh - 1) else bt(bh - 3)
                    r < star -> bt(1)
                    r > centerRadius - 3f -> mt(mh - 3)
                    else -> mt(mh - 1)
                }
            } else {
                val ring = k / 4096
                val inBand = ring == bandRing
                val tint = TileNoise.hash(k, 3, seed)
                fun tone(i: Int) = if (inBand) bt(i) else mt(i)
                val hi = if (inBand) bh else mh
                val base = if (tint > 0.8f) hi - 1 else if (tint > 0.35f) hi - 2 else hi - 3
                color = when {
                    joint(px, py) -> mt(0)
                    joint(px - 1, py) || joint(px, py - 1) -> tone(minOf(base + 1, hi))
                    joint(px + 1, py) || joint(px, py + 1) -> tone(base - 1)
                    TileNoise.hash(px, py, seed + 7L) > 0.975f -> tone(base - 1)
                    else -> tone(base)
                }
            }
            out.setPixel(px, py, color)
        }
        // The inlay: a two-pixel ring of the accent colour, bright at its centre, set in dark mortar.
        for (py in 0 until h) for (px in 0 until w) {
            val dx = px + 0.5f - cx
            val dy = py + 0.5f - cy
            val d = abs(sqrt(dx * dx + dy * dy) - inlayR)
            if (d < 0.7f) out.setPixel(px, py, accent)
            else if (d < 1.4f) out.setPixel(px, py, darken(accent))
            else if (d < 2.1f) out.setPixel(px, py, mt(0))
        }
        // The frame: dark outline, a bevelled band of band stone lit from the upper left, and a dark inner line.
        for (py in 0 until h) for (px in 0 until w) {
            val e = minOf(minOf(px, py), minOf(w - 1 - px, h - 1 - py))
            if (e >= frame) continue
            val litSide = px < w - 1 - px && px == e || py < h - 1 - py && py == e
            val c = when (e) {
                0, frame - 1 -> bt(0)
                1 -> if (litSide) bt(bh) else bt(2)
                else -> if (TileNoise.hash(px / 6, py / 6, seed + 11L) > 0.5f) bt(bh - 2) else bt(bh - 3)
            }
            out.setPixel(px, py, c)
        }
        return out
    }

    private fun darken(rgba: Int): Int {
        val r = ((rgba ushr 24) and 0xFF) * 6 / 10
        val g = ((rgba ushr 16) and 0xFF) * 6 / 10
        val bl = ((rgba ushr 8) and 0xFF) * 6 / 10
        return (r shl 24) or (g shl 16) or (bl shl 8) or 0xFF
    }
}
