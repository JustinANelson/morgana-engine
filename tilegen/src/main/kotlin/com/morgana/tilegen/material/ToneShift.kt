package com.morgana.tilegen.material

import com.morgana.tilegen.TileImage

/**
 * Tone variants of a material for macro variation: copies of a tile shifted slightly warmer, cooler, darker or more worn,
 * so a map can pick one per area by a slow world-position noise and large floors drift in tone instead of repeating.
 *
 * Tone `k` (1 to [MAX]): 1 warmer, 2 cooler, 3 darker, 4 worn (paler, less saturated), 5 warm and dark, 6 cool and light.
 * [amount] (0 to 0.3) is how strong the shift is; 0.06 reads as the same material in a different light.
 */
object ToneShift {
    const val MAX = 6

    fun apply(source: TileImage, tone: Int, amount: Float): TileImage {
        require(tone in 1..MAX) { "tone must be 1..$MAX, got $tone" }
        val out = source.copy()
        val a = amount
        for (i in out.pixels.indices) {
            val p = out.pixels[i]
            val alpha = p and 0xFF
            if (alpha == 0) continue
            var r = ((p ushr 24) and 0xFF) / 255f
            var g = ((p ushr 16) and 0xFF) / 255f
            var b = ((p ushr 8) and 0xFF) / 255f
            when (tone) {
                1 -> { r *= 1f + a; g *= 1f + a * 0.35f; b *= 1f - a }
                2 -> { r *= 1f - a; g *= 1f + a * 0.1f; b *= 1f + a }
                3 -> { r *= 1f - a * 1.3f; g *= 1f - a * 1.3f; b *= 1f - a * 1.1f }
                4 -> {
                    val l = 0.3f * r + 0.59f * g + 0.11f * b
                    val k = (a * 2.5f).coerceAtMost(1f)
                    r = r + (l - r) * k + a * 0.5f
                    g = g + (l - g) * k + a * 0.5f
                    b = b + (l - b) * k + a * 0.45f
                }
                5 -> { r *= 1f - a * 0.2f; g *= 1f - a * 0.7f; b *= 1f - a * 1.5f }
                6 -> { r *= 1f + a * 0.2f; g *= 1f + a * 0.55f; b *= 1f + a * 0.95f }
            }
            fun c(v: Float) = (v * 255f + 0.5f).toInt().coerceIn(0, 255)
            out.pixels[i] = (c(r) shl 24) or (c(g) shl 16) or (c(b) shl 8) or alpha
        }
        return out
    }
}
