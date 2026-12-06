package com.morgana.tilegen.material

import com.morgana.tilegen.TileImage
import kotlin.math.abs
import kotlin.math.max
import kotlin.math.min
import kotlin.math.pow

/** A sheet-wide finishing pass a [com.morgana.tilegen.spec.TilesetSpec] can ask for (`"finish"` in the JSON). */
enum class TileFinish {
    /** Tiles are written exactly as the generators draw them. */
    NONE,

    /** [RmxpFinish]: graded colour, cleaned ground and bevelled, outlined props, closer to hand-pixelled RPG Maker XP sheets. */
    RMXP
}

/**
 * A finish that moves generated sheets toward the look of hand-pixelled RPG Maker XP tilesets.
 *
 * Generated art reads as generated for a few recurring reasons: ramps that only step in value (no hue shift), a narrow
 * value range with no real darks, flat colour blocks on objects, isolated single-pixel speckle on the ground and grey
 * drop shadows. This pass fixes each of those after drawing, so every generator benefits without being redrawn:
 *
 * * **Grade** ([gradeColor]): a tone curve that deepens shadows, a hue shift that turns shadows away from yellow and lights
 *   toward it (the usual pixel-art ramp rule, so greens shade to teal and browns to red-violet, never through each other),
 *   and more saturation in the mid tones and shadows. Terrain gets a gentle grade ([TERRAIN]) so the ground stays calm;
 *   objects a stronger one ([OBJECT]) so they stand off it.
 * * **Clean ground** ([despeckle]): a pixel that matches none of its eight neighbours while three of its four direct
 *   neighbours agree takes their colour. Wraps around the tile, so seamless tiles stay seamless.
 * * **Bevel objects** ([bevel]): every flat colour block at least five pixels across gets a lit band on its top and left
 *   edge and a shaded band on its bottom and right edge, so a tent face, a plank or a brick reads as a form.
 * * **Rim and outline** ([rim], [selOut]): the silhouette gets a lit inner rim at the upper left, a shaded one at the
 *   lower right, and its edge pixels become a darker, hue-shifted step of their own colour (darker on the shadow side).
 * * **Shadows**: translucent grey ground shadows become a translucent deep blue-violet.
 *
 * Every step is per pixel or per neighbourhood and uses no randomness, so the result is deterministic.
 */
object RmxpFinish {

    /** Strength of the colour grade; see [gradeColor]. */
    data class Grade(
        /** Exponent on luma: above 1 deepens the shadows. */
        val gamma: Float,
        /** S-curve strength around mid grey. */
        val contrast: Float,
        /** Hue turn (fraction of the colour wheel) of the darkest tones away from yellow. */
        val cool: Float,
        /** Hue turn of the lightest tones toward yellow. */
        val warm: Float,
        /** Extra saturation at mid grey. */
        val saturation: Float,
        /** Extra saturation in the shadows. */
        val shadowSaturation: Float,
        /** The grade never pushes saturation past this (a colour already above it keeps its own). */
        val maxSaturation: Float = 1f
    )

    /** Calm grade for ground, water, walls and autotiles. */
    val TERRAIN = Grade(gamma = 1.08f, contrast = 0.12f, cool = 0.035f, warm = 0.025f, saturation = 0.22f, shadowSaturation = 0.12f, maxSaturation = 0.78f)

    /** Stronger grade for props, so they stand off the ground. */
    val OBJECT = Grade(gamma = 1.15f, contrast = 0.30f, cool = 0.045f, warm = 0.03f, saturation = 0.30f, shadowSaturation = 0.20f, maxSaturation = 0.92f)

    private const val YELLOW = 1f / 6f
    private const val OPAQUE = 191
    private val SHADOW_TINT = PaletteRamp.rgba(26, 20, 51)
    private const val SHADOW_ALPHA_GAIN = 1.5f

    /** Ground finish: despeckles (wrapping when [seamless]) without grading. Grade the finished tile with [grade]. */
    fun cleanTerrain(source: TileImage, seamless: Boolean = true): TileImage = despeckle(source, seamless)

    /** Full object finish for a prop's whole picture: bevel, rim, [OBJECT] grade and outline. */
    fun finishObject(source: TileImage): TileImage = selOut(grade(rim(bevel(source)), OBJECT))

    /** Item and skill icons: bevel, [OBJECT] grade and outline (no rim: icons already carry a drawn outline). */
    fun finishIcon(source: TileImage): TileImage = selOut(grade(bevel(source), OBJECT))

    /**
     * Character and monster sheets: [OBJECT] grade and outline only. Bodies are already form-shaded per part, and a bevel
     * across every 64 px frame would band faces and hands.
     */
    fun finishSprite(source: TileImage): TileImage = selOut(grade(source, OBJECT))

    /** Grades every pixel of [source] with [grade]; translucent grey pixels (ground shadows) are tinted instead. */
    fun grade(source: TileImage, grade: Grade = TERRAIN): TileImage {
        val out = source.copy()
        val cache = HashMap<Int, Int>()
        for (y in 0 until source.height) {
            for (x in 0 until source.width) {
                val px = source.getPixel(x, y)
                val a = px and 0xFF
                if (a == 0) continue
                if (a < OPAQUE && chroma(px) < 38) {
                    val na = (a * SHADOW_ALPHA_GAIN).toInt().coerceAtMost(255)
                    out.setPixel(x, y, (SHADOW_TINT and 0xFFFFFF00.toInt()) or na)
                    continue
                }
                val rgb = px and 0xFFFFFF00.toInt()
                val graded = cache.getOrPut(rgb) { gradeColor(rgb or 0xFF, grade) and 0xFFFFFF00.toInt() }
                out.setPixel(x, y, graded or a)
            }
        }
        return out
    }

    /** Grades one colour (alpha kept); see the class comment. */
    fun gradeColor(rgba: Int, grade: Grade): Int {
        val a = rgba and 0xFF
        val r = ((rgba ushr 24) and 0xFF) / 255f
        val g = ((rgba ushr 16) and 0xFF) / 255f
        val b = ((rgba ushr 8) and 0xFF) / 255f
        val hsl = toHsl(r, g, b)
        var h = hsl[0]
        var s = hsl[1]
        val luma = 0.299f * r + 0.587f * g + 0.114f * b
        var ny = luma.coerceIn(0f, 1f).pow(grade.gamma)
        ny = (ny + grade.contrast * (ny - 0.5f) * (1f - abs(2f * ny - 1f))).coerceIn(0f, 1f)

        if (max(r, max(g, b)) - min(r, min(g, b)) > 0.03f) {
            val towardYellow = hueDelta(h, YELLOW)
            val sign = if (towardYellow >= 0f) 1f else -1f
            h = if (ny < 0.5f) {
                wrap(h - sign * grade.cool * (0.5f - ny) * 2f)
            } else {
                wrap(h + sign * min(abs(towardYellow), grade.warm * (ny - 0.5f) * 2f))
            }
        }
        val mid = 1f - abs(2f * ny - 1f)
        s = min(s * (1f + grade.saturation * mid + grade.shadowSaturation * max(0f, 0.5f - ny) * 2f), max(s, grade.maxSaturation))

        val rgb = fromHsl(h, s, hsl[2])
        val cy = 0.299f * rgb[0] + 0.587f * rgb[1] + 0.114f * rgb[2]
        val k = if (cy > 1e-4f) ny / cy else 0f
        val nr = if (cy > 1e-4f) rgb[0] * k else ny
        val ng = if (cy > 1e-4f) rgb[1] * k else ny
        val nb = if (cy > 1e-4f) rgb[2] * k else ny
        return PaletteRamp.rgba(c255(nr), c255(ng), c255(nb), a)
    }

    /**
     * Replaces isolated pixels in fully opaque images: a pixel whose colour none of its eight neighbours share, while
     * three or four of its four direct neighbours share one colour, takes that colour. Images with any transparency are
     * returned unchanged. [wrap] reads neighbours across the opposite edge, for seamless tiles.
     */
    fun despeckle(source: TileImage, wrap: Boolean = true): TileImage {
        val w = source.width
        val h = source.height
        for (i in 0 until w * h) if ((source.getPixel(i % w, i / w) and 0xFF) != 0xFF) return source
        val out = source.copy()
        fun at(x: Int, y: Int): Int? {
            if (wrap) return source.getPixel(Math.floorMod(x, w), Math.floorMod(y, h))
            if (x !in 0 until w || y !in 0 until h) return null
            return source.getPixel(x, y)
        }
        val n4x = intArrayOf(1, -1, 0, 0)
        val n4y = intArrayOf(0, 0, 1, -1)
        for (y in 0 until h) {
            for (x in 0 until w) {
                val c = source.getPixel(x, y)
                var shared = false
                loop@ for (dy in -1..1) for (dx in -1..1) {
                    if (dx == 0 && dy == 0) continue
                    if (at(x + dx, y + dy) == c) { shared = true; break@loop }
                }
                if (shared) continue
                val four = IntArray(4)
                var known = 0
                for (i in 0 until 4) at(x + n4x[i], y + n4y[i])?.let { four[known++] = it }
                var best = 0
                var bestCount = 0
                for (i in 0 until known) {
                    var n = 0
                    for (j in 0 until known) if (four[j] == four[i]) n++
                    if (n > bestCount) { bestCount = n; best = four[i] }
                }
                if (bestCount >= 3) out.setPixel(x, y, best)
            }
        }
        return out
    }

    /**
     * Lit and shaded bands inside each flat colour block: a pixel on the bottom (or right) edge of a block that is at
     * least five pixels deep in that direction is darkened, one on the top (or left) edge lightened.
     */
    fun bevel(source: TileImage): TileImage {
        val out = source.copy()
        for (y in 0 until source.height) {
            for (x in 0 until source.width) {
                val px = source.getPixel(x, y)
                if ((px and 0xFF) < OPAQUE) continue
                val up = sameRun(source, x, y, 0, -1)
                val down = sameRun(source, x, y, 0, 1)
                val left = sameRun(source, x, y, -1, 0)
                val right = sameRun(source, x, y, 1, 0)
                val amount = when {
                    up + down >= 5 && down == 0 -> -0.22f
                    left + right >= 5 && right == 0 -> -0.15f
                    up + down >= 5 && up == 0 -> 0.16f
                    left + right >= 5 && left == 0 -> 0.11f
                    else -> 0f
                }
                if (amount != 0f) out.setPixel(x, y, lighten(px, amount))
            }
        }
        return out
    }

    /** Lit inner rim at the upper left of the silhouette, shaded rim at the lower right; thin parts are left alone. */
    fun rim(source: TileImage): TileImage {
        val out = source.copy()
        for (y in 0 until source.height) {
            for (x in 0 until source.width) {
                val px = source.getPixel(x, y)
                if ((px and 0xFF) < OPAQUE) continue
                val lit = min(edgeRun(source, x, y, -1, 0), edgeRun(source, x, y, 0, -1))
                val dark = min(edgeRun(source, x, y, 1, 0), edgeRun(source, x, y, 0, 1))
                if (lit <= 2 && dark <= 2 && lit == dark) continue
                var amount = 0f
                if (lit == 1) amount += 0.22f else if (lit == 2) amount += 0.09f
                if (dark == 1) amount -= 0.20f else if (dark == 2) amount -= 0.09f
                if (amount != 0f) out.setPixel(x, y, lighten(px, amount))
            }
        }
        return out
    }

    /**
     * Selective outline: opaque pixels next to a transparent (or translucent) pixel inside the image become a darker,
     * more saturated step of their own colour, turned away from yellow; darker on the lower right than on the upper left.
     */
    fun selOut(source: TileImage): TileImage {
        val out = source.copy()
        val w = source.width
        val h = source.height
        val dx = intArrayOf(-1, 0, 1, 0)
        val dy = intArrayOf(0, -1, 0, 1)
        val weight = intArrayOf(1, 1, -1, -1)
        for (y in 0 until h) {
            for (x in 0 until w) {
                val px = source.getPixel(x, y)
                if ((px and 0xFF) < OPAQUE) continue
                var edge = false
                var lit = 0
                for (i in 0 until 4) {
                    val nx = x + dx[i]
                    val ny = y + dy[i]
                    if (nx !in 0 until w || ny !in 0 until h) continue
                    if ((source.getPixel(nx, ny) and 0xFF) < OPAQUE) {
                        edge = true
                        lit += weight[i]
                    }
                }
                if (!edge) continue
                val r = ((px ushr 24) and 0xFF) / 255f
                val g = ((px ushr 16) and 0xFF) / 255f
                val b = ((px ushr 8) and 0xFF) / 255f
                val hsl = toHsl(r, g, b)
                val sign = if (hueDelta(hsl[0], YELLOW) >= 0f) 1f else -1f
                val hue = wrap(hsl[0] - sign * 0.06f)
                val factor = if (lit > 0) 0.55f else 0.32f
                val rgb = fromHsl(hue, (hsl[1] * 1.2f + 0.05f).coerceAtMost(1f), hsl[2] * factor)
                out.setPixel(x, y, PaletteRamp.rgba(c255(rgb[0]), c255(rgb[1]), c255(rgb[2]), px and 0xFF))
            }
        }
        return out
    }

    /** Number of pixels past ([x], [y]) in direction ([dx], [dy]) with the same colour, capped at 8. */
    private fun sameRun(img: TileImage, x: Int, y: Int, dx: Int, dy: Int): Int {
        val c = img.getPixel(x, y)
        var n = 0
        while (n < 8) {
            val nx = x + dx * (n + 1)
            val ny = y + dy * (n + 1)
            if (nx !in 0 until img.width || ny !in 0 until img.height) break
            val p = img.getPixel(nx, ny)
            if ((p and 0xFF) < OPAQUE || !close(p, c)) break
            n++
        }
        return n
    }

    /** Distance from ([x], [y]) to the first non-opaque pixel (or the image edge) in a direction, capped at 3. */
    private fun edgeRun(img: TileImage, x: Int, y: Int, dx: Int, dy: Int): Int {
        for (n in 1..2) {
            val nx = x + dx * n
            val ny = y + dy * n
            if (nx !in 0 until img.width || ny !in 0 until img.height) return n
            if ((img.getPixel(nx, ny) and 0xFF) < OPAQUE) return n
        }
        return 3
    }

    private fun close(p: Int, c: Int): Boolean =
        abs(((p ushr 24) and 0xFF) - ((c ushr 24) and 0xFF)) <= 5 &&
            abs(((p ushr 16) and 0xFF) - ((c ushr 16) and 0xFF)) <= 5 &&
            abs(((p ushr 8) and 0xFF) - ((c ushr 8) and 0xFF)) <= 5

    /** Moves lightness toward white ([amount] > 0) or black ([amount] < 0) by that fraction, keeping hue and saturation. */
    private fun lighten(rgba: Int, amount: Float): Int {
        val hsl = toHsl(((rgba ushr 24) and 0xFF) / 255f, ((rgba ushr 16) and 0xFF) / 255f, ((rgba ushr 8) and 0xFF) / 255f)
        val l = hsl[2]
        val nl = (if (amount > 0f) l + amount * (1f - l) else l + amount * l).coerceIn(0f, 1f)
        val rgb = fromHsl(hsl[0], hsl[1], nl)
        return PaletteRamp.rgba(c255(rgb[0]), c255(rgb[1]), c255(rgb[2]), rgba and 0xFF)
    }

    private fun chroma(rgba: Int): Int {
        val r = (rgba ushr 24) and 0xFF
        val g = (rgba ushr 16) and 0xFF
        val b = (rgba ushr 8) and 0xFF
        return max(r, max(g, b)) - min(r, min(g, b))
    }

    private fun hueDelta(from: Float, to: Float): Float = wrap(to - from + 0.5f) - 0.5f

    private fun wrap(h: Float): Float {
        val m = h % 1f
        return if (m < 0f) m + 1f else m
    }

    private fun c255(v: Float): Int = (v * 255f + 0.5f).toInt().coerceIn(0, 255)

    /** RGB in 0..1 to hue, saturation, lightness in 0..1. */
    private fun toHsl(r: Float, g: Float, b: Float): FloatArray {
        val mx = max(r, max(g, b))
        val mn = min(r, min(g, b))
        val l = (mx + mn) / 2f
        if (mx - mn < 1e-6f) return floatArrayOf(0f, 0f, l)
        val d = mx - mn
        val s = if (l > 0.5f) d / (2f - mx - mn) else d / (mx + mn)
        val h = when (mx) {
            r -> ((g - b) / d + (if (g < b) 6f else 0f)) / 6f
            g -> ((b - r) / d + 2f) / 6f
            else -> ((r - g) / d + 4f) / 6f
        }
        return floatArrayOf(h, s, l)
    }

    private fun fromHsl(h: Float, s: Float, l: Float): FloatArray {
        if (s <= 0f) return floatArrayOf(l, l, l)
        val q = if (l < 0.5f) l * (1f + s) else l + s - l * s
        val p = 2f * l - q
        return floatArrayOf(hue2rgb(p, q, h + 1f / 3f), hue2rgb(p, q, h), hue2rgb(p, q, h - 1f / 3f))
    }

    private fun hue2rgb(p: Float, q: Float, tIn: Float): Float {
        val t = wrap(tIn)
        return when {
            t < 1f / 6f -> p + (q - p) * 6f * t
            t < 1f / 2f -> q
            t < 2f / 3f -> p + (q - p) * (2f / 3f - t) * 6f
            else -> p
        }
    }
}
