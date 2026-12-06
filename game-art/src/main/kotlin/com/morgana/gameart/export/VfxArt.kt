package com.morgana.gameart.export

import com.morgana.tilegen.TileImage
import com.morgana.tilegen.material.PaletteRamp
import kotlin.math.PI
import kotlin.math.abs
import kotlin.math.atan2
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt
import kotlin.math.sin

/**
 * Hand-pixelled spell and hit effects: five-frame strips of 32 x 32 cells (`assets/animations/<id>.png`).
 *
 * The older effects were single geometric circles and rings that only grew, which reads as generated. These follow how
 * RPG Maker effect sheets are drawn: a short anticipation frame, a peak frame with a bright core, then dissipation with
 * broken shapes, smoke or motes, and fading particles. Colour comes in hard bands of a five-step element ramp (white-hot
 * core to a deep edge), outer bands are translucent so the effect glows over the map, edges are irregular (lobes from a
 * few sine terms per effect) and every particle keeps its own direction from frame to frame. Deterministic.
 */
object VfxArt {
    const val CELL = 32
    const val FRAMES = 5

    private fun c(r: Int, g: Int, b: Int, a: Int = 255) = PaletteRamp.rgba(r, g, b, a)

    /** Five-step element ramps, index 0 the white-hot core, 4 the deepest edge. */
    private val FIRE = intArrayOf(c(255, 251, 226), c(255, 216, 98), c(250, 142, 42), c(204, 66, 30), c(112, 30, 26))
    private val HEAL = intArrayOf(c(255, 255, 240), c(214, 255, 196), c(132, 230, 148), c(64, 170, 112), c(28, 98, 82))
    private val FROST = intArrayOf(c(255, 255, 255), c(206, 242, 255), c(124, 204, 250), c(62, 132, 222), c(32, 62, 142))
    private val EMBER = intArrayOf(c(255, 250, 222), c(255, 226, 140), c(255, 176, 86), c(226, 112, 64), c(142, 58, 52))
    private val ARCANE = intArrayOf(c(255, 242, 255), c(240, 172, 255), c(192, 102, 242), c(122, 60, 192), c(62, 30, 112))
    private val DUST = intArrayOf(c(250, 244, 226), c(222, 204, 170), c(176, 152, 122), c(124, 104, 86), c(80, 66, 58))
    private val STEEL = intArrayOf(c(255, 255, 255), c(226, 238, 255), c(168, 196, 236), c(104, 128, 180), c(60, 70, 120))
    private val SMOKE = c(64, 56, 62)

    /** Every effect by its animation id, as Trevana's `data/animations` names them. */
    fun all(): Map<Int, TileImage> = linkedMapOf(
        1 to strip(::fireburst),
        2 to strip(::mendingLight),
        3 to strip(::frostNova),
        4 to strip(::rekindle),
        5 to strip(::arcaneBurst),
        6 to strip(::impactSlam),
        7 to strip(::swordSlash)
    )

    private fun strip(frame: (TileImage, Int) -> Unit): TileImage {
        val out = TileImage(CELL * FRAMES, CELL)
        for (t in 0 until FRAMES) {
            val cell = TileImage(CELL, CELL)
            frame(cell, t)
            out.drawImage(cell, 0, 0, CELL, CELL, t * CELL, 0)
        }
        return out
    }

    // ---------------------------------------------------------------- effects

    fun fireburst(img: TileImage, t: Int) {
        val cx = 15.5f
        val cy = 16.5f
        val sparks = particles(seed = 11, count = 9)
        when (t) {
            0 -> {
                blob(img, cx, cy, 4.5f, FIRE, lobes = 0.15f, phase = 0.4f)
                sparkRing(img, cx, cy, sparks, 5f, 2f, FIRE, 255)
            }
            1 -> {
                blob(img, cx, cy, 9.5f, FIRE, lobes = 0.2f, phase = 1.1f)
                sparkRing(img, cx, cy, sparks, 9f, 4f, FIRE, 255)
            }
            2 -> {
                blob(img, cx, cy, 13.5f, FIRE, lobes = 0.22f, phase = 1.9f)
                sparkRing(img, cx, cy, sparks, 13f, 3f, FIRE, 230)
            }
            3 -> {
                blob(img, cx, cy, 14f, FIRE, lobes = 0.26f, phase = 2.6f, hole = 0.55f, fade = 0.85f, shift = 1)
                puffs(img, cx, cy, particles(seed = 12, count = 5), 9f, 2.5f, SMOKE, 120)
                embers(img, cx, cy, sparks, 15f, FIRE[1], 220)
            }
            else -> {
                puffs(img, cx, cy - 2, particles(seed = 12, count = 5), 11f, 3.2f, SMOKE, 80)
                embers(img, cx, cy - 1, sparks, 16f, FIRE[2], 150)
            }
        }
    }

    fun mendingLight(img: TileImage, t: Int) {
        val cx = 15.5f
        val motes = particles(seed = 21, count = 7)
        val glow = intArrayOf(0, 1, 2, 1, 0)[t]
        if (glow > 0) ellipseBands(img, cx, 26f, 9f + glow * 2, 3f + glow * 0.6f, HEAL, alpha = 150 + glow * 40, from = 1)
        // A soft column of light that rises and thins.
        val colAlpha = intArrayOf(60, 120, 150, 90, 30)[t]
        for (y in 2..27) for (x in 0 until CELL) {
            val d = abs(x + 0.5f - cx) / (5f - abs(y - 16f) * 0.12f)
            if (d < 1f) img.drawPixel(x, y, withAlpha(if (d < 0.45f) HEAL[0] else HEAL[1], (colAlpha * (1f - d * 0.6f)).toInt()))
        }
        motes.forEachIndexed { i, p ->
            val x = cx + (p.dx * 11f)
            val y = 27f - ((t + p.speed * 2f) * 5f + i % 3)
            if (y < 1f) return@forEachIndexed
            val alpha = if (t == 4) 140 else 255
            if (i % 3 == 0) star(img, x, y, 2, HEAL[0], HEAL[2], alpha) else plus(img, x, y, HEAL[1], HEAL[3], alpha)
        }
    }

    fun frostNova(img: TileImage, t: Int) {
        val cx = 15.5f
        val cy = 16.5f
        val shards = particles(seed = 31, count = 10)
        when (t) {
            0 -> {
                blob(img, cx, cy, 5f, FROST, lobes = 0f, phase = 0f)
                star(img, cx, cy, 5, FROST[0], FROST[1], 255)
            }
            1 -> {
                ring(img, cx, cy, 7f, 3f, FROST, 255)
                shardRing(img, cx, cy, shards, 7f, 4, FROST, 255)
                blob(img, cx, cy, 3f, FROST, lobes = 0f, phase = 0f, fade = 0.8f)
            }
            2 -> {
                ring(img, cx, cy, 11f, 3f, FROST, 235)
                shardRing(img, cx, cy, shards, 11f, 5, FROST, 255)
            }
            3 -> {
                ring(img, cx, cy, 13.5f, 2f, FROST, 170, broken = 0.35f)
                shardRing(img, cx, cy, shards, 13f, 3, FROST, 200)
                glints(img, cx, cy, particles(seed = 32, count = 4), 9f, FROST, 255)
            }
            else -> {
                puffs(img, cx, cy, particles(seed = 33, count = 6), 12f, 2.6f, FROST[1], 70)
                glints(img, cx, cy, particles(seed = 32, count = 4), 11f, FROST, 200)
            }
        }
    }

    fun rekindle(img: TileImage, t: Int) {
        val cx = 15.5f
        val cy = 18f
        val core = floatArrayOf(3f, 6f, 8f, 6.5f, 4f)[t]
        val fade = floatArrayOf(0.8f, 1f, 1f, 0.75f, 0.45f)[t]
        blob(img, cx, cy, core, EMBER, lobes = 0.12f, phase = t * 0.7f, from = 1, fade = fade * 0.7f)
        // Embers spiral up around the target.
        for (i in 0 until 8) {
            val a = i * (2 * PI / 8).toFloat() + t * 0.9f
            val r = 10f - t * 0.8f
            val x = cx + cos(a) * r
            val y = cy + sin(a) * r * 0.45f - t * 3f - (i % 3)
            if (y < 1f) continue
            val front = sin(a) > 0f
            val alpha = ((if (front) 255 else 170) * fade).toInt()
            if (i % 2 == 0) star(img, x, y, 1, EMBER[0], EMBER[2], alpha) else mote(img, x, y, EMBER[1], EMBER[3], alpha)
        }
        if (t in 1..3) star(img, cx, cy - 1, 3 + (t % 2), EMBER[0], EMBER[1], 230)
    }

    fun arcaneBurst(img: TileImage, t: Int) {
        val cx = 15.5f
        val cy = 16.5f
        val motes = particles(seed = 51, count = 8)
        when (t) {
            0 -> {
                motes.forEach { p -> mote(img, cx + p.dx * 13f, cy + p.dy * 13f, ARCANE[1], ARCANE[3], 230) }
                blob(img, cx, cy, 2.5f, ARCANE, lobes = 0f, phase = 0f)
            }
            1 -> {
                motes.forEach { p -> trail(img, cx + p.dx * 7f, cy + p.dy * 7f, p.dx, p.dy, 4, ARCANE[1], ARCANE[3], 255) }
                blob(img, cx, cy, 4.5f, ARCANE, lobes = 0.1f, phase = 0.5f)
            }
            2 -> {
                blob(img, cx, cy, 11.5f, ARCANE, lobes = 0.14f, phase = 1.3f)
                star(img, cx, cy, 6, ARCANE[0], ARCANE[1], 255)
            }
            3 -> {
                ring(img, cx, cy, 12.5f, 2f, ARCANE, 220)
                runes(img, cx, cy, 12.5f, 0.6f, ARCANE)
                blob(img, cx, cy, 6f, ARCANE, lobes = 0.1f, phase = 2f, from = 2, fade = 0.6f)
                glints(img, cx, cy, particles(seed = 52, count = 4), 8f, ARCANE, 255)
            }
            else -> {
                ring(img, cx, cy, 14f, 1f, ARCANE, 120, broken = 0.45f)
                runes(img, cx, cy, 14f, 1.1f, ARCANE, alpha = 150)
                glints(img, cx, cy, particles(seed = 52, count = 4), 11f, ARCANE, 170)
            }
        }
    }

    fun impactSlam(img: TileImage, t: Int) {
        val cx = 15.5f
        val cy = 20.5f
        val debris = particles(seed = 61, count = 7)
        when (t) {
            0 -> {
                star(img, cx, cy - 2, 7, DUST[0], c(255, 236, 160), 255)
                ellipseBands(img, cx, cy, 5f, 2f, DUST, 220, from = 0)
            }
            1 -> {
                ellipseRing(img, cx, cy, 9f, 4f, DUST, 240)
                speedLines(img, cx, cy - 2, debris, 5f, 5, DUST[0], 230)
                chips(img, cx, cy, debris, 6f, -3f, DUST, 255)
            }
            2 -> {
                ellipseRing(img, cx, cy, 13f, 6f, DUST, 200)
                puffs(img, cx, cy, particles(seed = 62, count = 6), 11f, 2.8f, DUST[1], 170, flatten = 0.5f)
                chips(img, cx, cy, debris, 10f, -5f, DUST, 255)
            }
            3 -> {
                puffs(img, cx, cy - 1, particles(seed = 62, count = 6), 13f, 3.4f, DUST[2], 130, flatten = 0.5f)
                chips(img, cx, cy, debris, 12f, -2f, DUST, 230)
            }
            else -> {
                puffs(img, cx, cy - 2, particles(seed = 62, count = 6), 14f, 3.8f, DUST[2], 70, flatten = 0.5f)
                chips(img, cx, cy, debris, 13f, 2f, DUST, 150)
            }
        }
    }

    fun swordSlash(img: TileImage, t: Int) {
        val cx = 15.5f
        val cy = 17f
        // Head angle sweeps from upper left to lower right (radians, 0 = right, y down).
        val head = floatArrayOf(-2.2f, -1.2f, 0.1f, 0.6f, 0.75f)[t]
        val span = floatArrayOf(0.7f, 1.7f, 2.6f, 2.4f, 1.6f)[t]
        val alpha = intArrayOf(255, 255, 255, 190, 100)[t]
        crescent(img, cx, cy, 11.5f, head, span, if (t < 3) 4.5f else 3f, STEEL, alpha)
        if (t in 1..2) {
            val tx = cx + cos(head) * 11.5f
            val ty = cy + sin(head) * 11.5f
            star(img, tx, ty, 3, STEEL[0], STEEL[1], 255)
        }
        if (t >= 3) glints(img, cx, cy, particles(seed = 71, count = 3), 12f, STEEL, alpha)
    }

    // ---------------------------------------------------------------- primitives

    private class Particle(val dx: Float, val dy: Float, val speed: Float, val size: Int)

    /** [count] particles spread round the circle with a little jitter, the same for every frame of an effect. */
    private fun particles(seed: Int, count: Int): List<Particle> {
        val rnd = java.util.Random(seed.toLong())
        return List(count) { i ->
            val a = (i + rnd.nextFloat() * 0.6f) * (2 * PI / count).toFloat()
            Particle(cos(a), sin(a), 0.7f + rnd.nextFloat() * 0.6f, 1 + rnd.nextInt(2))
        }
    }

    private fun withAlpha(rgba: Int, a: Int): Int = (rgba and 0xFFFFFF00.toInt()) or a.coerceIn(0, 255)

    private fun put(img: TileImage, x: Float, y: Float, rgba: Int, a: Int) {
        val ix = x.toInt()
        val iy = y.toInt()
        if (ix in 0 until img.width && iy in 0 until img.height && a > 0) img.drawPixel(ix, iy, withAlpha(rgba, a))
    }

    /**
     * A banded, lobed fireball-like shape: ramp step by normalised distance from [from] outward, outermost band
     * translucent, [hole] cuts the middle out (a burnt-out centre), [shift] darkens every band by that many steps.
     */
    private fun blob(
        img: TileImage, cx: Float, cy: Float, r: Float, ramp: IntArray, lobes: Float, phase: Float,
        hole: Float = 0f, fade: Float = 1f, from: Int = 0, shift: Int = 0
    ) {
        for (y in 0 until img.height) for (x in 0 until img.width) {
            val dx = x + 0.5f - cx
            val dy = y + 0.5f - cy
            val a = atan2(dy, dx)
            val rr = r * (1f + lobes * (0.6f * sin(5 * a + phase) + 0.4f * sin(9 * a + phase * 2.3f)))
            val n = hypot(dx, dy) / rr
            if (n > 1f || n < hole) continue
            val band = when {
                n < 0.32f -> 0
                n < 0.55f -> 1
                n < 0.76f -> 2
                n < 0.9f -> 3
                else -> 4
            }
            val idx = (max(band, from) + shift).coerceAtMost(4)
            val alpha = if (band == 4) 170 else if (hole > 0f && n < hole + 0.12f) 150 else 255
            put(img, x.toFloat(), y.toFloat(), ramp[idx], (alpha * fade).toInt())
        }
    }

    /** A ring of width [w]: bright in the middle of the band, darker at its edges; [broken] removes arcs. */
    private fun ring(img: TileImage, cx: Float, cy: Float, r: Float, w: Float, ramp: IntArray, alpha: Int, broken: Float = 0f) {
        for (y in 0 until img.height) for (x in 0 until img.width) {
            val dx = x + 0.5f - cx
            val dy = y + 0.5f - cy
            val d = abs(hypot(dx, dy) - r) / (w / 2f + 0.5f)
            if (d > 1f) continue
            if (broken > 0f && sin(atan2(dy, dx) * 3f + r) < broken * 2f - 1f) continue
            val idx = if (d < 0.4f) 1 else if (d < 0.75f) 2 else 3
            put(img, x.toFloat(), y.toFloat(), ramp[idx], if (idx == 3) alpha * 2 / 3 else alpha)
        }
    }

    private fun ellipseBands(img: TileImage, cx: Float, cy: Float, rx: Float, ry: Float, ramp: IntArray, alpha: Int, from: Int) {
        for (y in 0 until img.height) for (x in 0 until img.width) {
            val n = hypot((x + 0.5f - cx) / rx, (y + 0.5f - cy) / ry)
            if (n > 1f) continue
            val idx = max(from, if (n < 0.4f) 0 else if (n < 0.7f) 1 else 2)
            put(img, x.toFloat(), y.toFloat(), ramp[idx], if (n > 0.7f) alpha * 2 / 3 else alpha)
        }
    }

    private fun ellipseRing(img: TileImage, cx: Float, cy: Float, rx: Float, ry: Float, ramp: IntArray, alpha: Int) {
        for (y in 0 until img.height) for (x in 0 until img.width) {
            val n = hypot((x + 0.5f - cx) / rx, (y + 0.5f - cy) / ry)
            if (n !in 0.72f..1f) continue
            // The near (lower) half of the ring is brighter, as if the shock wave catches the light.
            val idx = if (y + 0.5f > cy) (if (n < 0.86f) 0 else 1) else (if (n < 0.86f) 1 else 2)
            put(img, x.toFloat(), y.toFloat(), ramp[idx], alpha)
        }
    }

    /** Short sparks flying out from radius [r]: a bright head and a [len]-pixel tail toward the centre. */
    private fun sparkRing(img: TileImage, cx: Float, cy: Float, ps: List<Particle>, r: Float, len: Float, ramp: IntArray, alpha: Int) {
        for (p in ps) {
            val rr = r * p.speed
            trail(img, cx + p.dx * rr, cy + p.dy * rr, p.dx, p.dy, len.roundToInt(), ramp[0], ramp[2], alpha)
        }
    }

    private fun trail(img: TileImage, hx: Float, hy: Float, dx: Float, dy: Float, len: Int, head: Int, tail: Int, alpha: Int) {
        for (i in len downTo 1) {
            put(img, hx - dx * i, hy - dy * i, tail, alpha * (len - i + 1) / (len + 1))
        }
        put(img, hx, hy, head, alpha)
    }

    private fun embers(img: TileImage, cx: Float, cy: Float, ps: List<Particle>, r: Float, rgba: Int, alpha: Int) {
        for ((i, p) in ps.withIndex()) if (i % 2 == 0) put(img, cx + p.dx * r * p.speed, cy + p.dy * r * p.speed + 1, rgba, alpha)
    }

    /** Soft round puffs (smoke, mist, dust): a core and a fainter rim. */
    private fun puffs(img: TileImage, cx: Float, cy: Float, ps: List<Particle>, r: Float, size: Float, rgba: Int, alpha: Int, flatten: Float = 1f) {
        for (p in ps) {
            val px = cx + p.dx * r * p.speed
            val py = cy + p.dy * r * p.speed * flatten
            for (y in (py - size - 1).toInt()..(py + size + 1).toInt()) for (x in (px - size - 1).toInt()..(px + size + 1).toInt()) {
                val n = hypot(x + 0.5f - px, y + 0.5f - py) / size
                if (n <= 0.6f) put(img, x.toFloat(), y.toFloat(), rgba, alpha)
                else if (n <= 1f) put(img, x.toFloat(), y.toFloat(), rgba, alpha / 2)
            }
        }
    }

    /** Ice shards: thin wedges pointing outward from radius [r], white tip, blue root. */
    private fun shardRing(img: TileImage, cx: Float, cy: Float, ps: List<Particle>, r: Float, len: Int, ramp: IntArray, alpha: Int) {
        for (p in ps) {
            val bx = cx + p.dx * r
            val by = cy + p.dy * r
            val l = len + p.size - 1
            for (i in 0..l) {
                val x = bx + p.dx * i
                val y = by + p.dy * i
                val idx = if (i >= l - 1) 0 else if (i > l / 2) 1 else 2
                put(img, x, y, ramp[idx], alpha)
                if (i < l / 2) {
                    // Widen the root by one pixel to either side so the shard reads as a wedge.
                    put(img, x - p.dy, y + p.dx, ramp[3], alpha * 3 / 4)
                    put(img, x + p.dy, y - p.dx, ramp[3], alpha * 3 / 4)
                }
            }
        }
    }

    private fun glints(img: TileImage, cx: Float, cy: Float, ps: List<Particle>, r: Float, ramp: IntArray, alpha: Int) {
        for ((i, p) in ps.withIndex()) star(img, cx + p.dx * r * p.speed, cy + p.dy * r * p.speed, 1 + i % 2, ramp[0], ramp[2], alpha)
    }

    /** Four-point star: a white centre, arms of [arm] pixels fading to [edge]. */
    private fun star(img: TileImage, x: Float, y: Float, arm: Int, core: Int, edge: Int, alpha: Int) {
        put(img, x, y, core, alpha)
        for (i in 1..arm) {
            val a = alpha * (arm - i + 1) / (arm + 1)
            val col = if (i == 1) core else edge
            put(img, x + i, y, col, a); put(img, x - i, y, col, a)
            put(img, x, y + i, col, a); put(img, x, y - i, col, a)
        }
        if (arm >= 3) {
            put(img, x + 1, y + 1, edge, alpha / 2); put(img, x - 1, y - 1, edge, alpha / 2)
            put(img, x + 1, y - 1, edge, alpha / 2); put(img, x - 1, y + 1, edge, alpha / 2)
        }
    }

    private fun plus(img: TileImage, x: Float, y: Float, core: Int, edge: Int, alpha: Int) {
        put(img, x, y, core, alpha)
        put(img, x + 1, y, edge, alpha); put(img, x - 1, y, edge, alpha)
        put(img, x, y + 1, edge, alpha); put(img, x, y - 1, edge, alpha)
    }

    private fun mote(img: TileImage, x: Float, y: Float, core: Int, edge: Int, alpha: Int) {
        put(img, x, y, core, alpha)
        put(img, x + 1, y, edge, alpha * 2 / 3)
        put(img, x, y + 1, edge, alpha * 2 / 3)
        put(img, x + 1, y + 1, edge, alpha / 3)
    }

    /** Radial speed lines starting [r] out, for a hit's shock. */
    private fun speedLines(img: TileImage, cx: Float, cy: Float, ps: List<Particle>, r: Float, len: Int, rgba: Int, alpha: Int) {
        for (p in ps) {
            if (p.dy > 0.3f) continue // no lines into the ground
            for (i in 0 until len) put(img, cx + p.dx * (r + i), cy + p.dy * (r + i) * 0.7f, rgba, alpha * (len - i) / len)
        }
    }

    /** Debris chips thrown out to [r] and up by [lift]: a lit pixel over a shaded one. */
    private fun chips(img: TileImage, cx: Float, cy: Float, ps: List<Particle>, r: Float, lift: Float, ramp: IntArray, alpha: Int) {
        for (p in ps) {
            val x = cx + p.dx * r * p.speed
            val y = cy + p.dy * r * 0.4f + lift * p.speed
            put(img, x, y, ramp[1], alpha)
            put(img, x, y + 1, ramp[3], alpha)
            if (p.size > 1) put(img, x + 1, y + 1, ramp[4], alpha)
        }
    }

    /** Six rune dots (2 x 2) on a circle, turned by [turn] radians. */
    private fun runes(img: TileImage, cx: Float, cy: Float, r: Float, turn: Float, ramp: IntArray, alpha: Int = 255) {
        for (i in 0 until 6) {
            val a = turn + i * (PI / 3).toFloat()
            val x = cx + cos(a) * r
            val y = cy + sin(a) * r
            put(img, x - 1, y - 1, ramp[0], alpha); put(img, x, y - 1, ramp[1], alpha)
            put(img, x - 1, y, ramp[1], alpha); put(img, x, y, ramp[2], alpha)
        }
    }

    /**
     * A sword-trail crescent of radius [r] whose leading edge is at angle [head] and which trails back [span] radians:
     * thickest and white near the head, thinner and darker toward the tail, with a dark inner edge.
     */
    private fun crescent(img: TileImage, cx: Float, cy: Float, r: Float, head: Float, span: Float, width: Float, ramp: IntArray, alpha: Int) {
        for (y in 0 until img.height) for (x in 0 until img.width) {
            val dx = x + 0.5f - cx
            val dy = y + 0.5f - cy
            var back = head - atan2(dy, dx)
            while (back < 0f) back += (2 * PI).toFloat()
            while (back > 2 * PI) back -= (2 * PI).toFloat()
            if (back > span) continue
            val along = back / span // 0 at the head, 1 at the tail
            val w = width * (1f - along * 0.8f) * min(1f, (back + 0.12f) / 0.35f)
            val off = hypot(dx, dy) - r // > 0 outside the arc
            if (off < -w || off > 0.8f) continue
            val inner = -off / max(w, 0.1f) // 0 at the outer edge, 1 at the inner edge
            val idx = when {
                along < 0.25f && inner < 0.6f -> 0
                inner < 0.45f -> 1
                inner < 0.8f -> 2
                else -> 3
            }
            put(img, x.toFloat(), y.toFloat(), ramp[idx], (alpha * (1f - along * 0.55f)).toInt())
        }
    }
}
