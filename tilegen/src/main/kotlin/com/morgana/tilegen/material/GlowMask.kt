package com.morgana.tilegen.material

import com.morgana.tilegen.TileImage
import kotlin.math.abs
import kotlin.math.max
import kotlin.math.min

/**
 * Which pixels of a sheet glow: those whose hue is within [hueTolerance] degrees of one of [colors] (packed RGBA) and that
 * are at least [minSaturation] saturated and [minValue] bright. Hue, not an exact colour, so pixels the finish re-graded
 * still count; the saturation floor keeps pale highlights and greyish water of a similar hue out.
 */
data class GlowSpec(
    val colors: List<Int>,
    val hueTolerance: Float = 20f,
    val minSaturation: Float = 0.6f,
    val minValue: Float = 0.5f
) {
    init {
        require(colors.isNotEmpty()) { "glow needs at least one colour" }
        require(hueTolerance in 1f..90f) { "hueTolerance must be 1..90, got $hueTolerance" }
        require(minSaturation in 0f..1f) { "minSaturation must be 0..1, got $minSaturation" }
        require(minValue in 0f..1f) { "minValue must be 0..1, got $minValue" }
    }
}

/**
 * Glow masks: a copy of a sheet keeping only its glowing pixels (everything else clear), written beside the sheet as
 * `<id>_glow.png` so a client can draw just those pixels brighter, additively, without guessing from the colours itself.
 */
object GlowMask {
    /** Hue (0..360), saturation and value (0..1) of a packed RGBA colour. */
    fun hsv(rgba: Int): Triple<Float, Float, Float> {
        val r = ((rgba ushr 24) and 0xFF) / 255f
        val g = ((rgba ushr 16) and 0xFF) / 255f
        val b = ((rgba ushr 8) and 0xFF) / 255f
        val mx = max(r, max(g, b))
        val mn = min(r, min(g, b))
        val d = mx - mn
        val h = when {
            d == 0f -> 0f
            mx == r -> 60f * (((g - b) / d) % 6f)
            mx == g -> 60f * ((b - r) / d + 2f)
            else -> 60f * ((r - g) / d + 4f)
        }
        return Triple((h + 360f) % 360f, if (mx == 0f) 0f else d / mx, mx)
    }

    fun glows(rgba: Int, spec: GlowSpec): Boolean {
        if ((rgba and 0xFF) < 128) return false
        val (h, s, v) = hsv(rgba)
        if (s < spec.minSaturation || v < spec.minValue) return false
        return spec.colors.any { c ->
            val ch = hsv(c).first
            val dh = abs(h - ch).let { if (it > 180f) 360f - it else it }
            dh <= spec.hueTolerance
        }
    }

    /** The glowing pixels of [sheet] on a clear picture of the same size, or null when none glow. */
    fun of(sheet: TileImage, spec: GlowSpec): TileImage? {
        val out = TileImage(sheet.width, sheet.height)
        var any = false
        for (i in sheet.pixels.indices) {
            val p = sheet.pixels[i]
            if (glows(p, spec)) { out.pixels[i] = p or 0xFF; any = true }
        }
        return if (any) out else null
    }
}
