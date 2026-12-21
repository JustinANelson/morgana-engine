package com.morgana.gameart.sprite

import com.morgana.artgen.*
import com.morgana.artgen.material.*
import com.morgana.artgen.spec.*
import com.morgana.artgen.sprite.*
import com.morgana.artgen.structure.*
import com.morgana.artgen.export.*
import com.morgana.artgen.autotile.*
import com.morgana.gameart.export.*
import com.morgana.gameart.whiteriver.*

import com.morgana.artgen.TileImage
import com.morgana.artgen.material.PaletteRamp
import com.morgana.artgen.material.PixelDither
import kotlin.math.abs
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sin
import kotlin.math.sqrt

/**
 * Silhouettes for the non-humanoid RPG monsters, each with a front, a side (facing left; the exporter mirrors it
 * for right) and a back view.
 *
 * Everything is built from a few shaded primitives drawn in painter's order (back to front): [capsule] (a tapered limb or
 * body, shaded like a lit cylinder), [blob] (a shaded ellipse) and [spike] (a triangle). All shading comes from the upper
 * left and is Bayer-dithered like the oak canopy, so a monster reads as a rounded volume. [SpriteFinish] adds the rim light
 * and the soft outline afterwards.
 *
 * Layout of the 32 x 48 cell: feet on y = 44, the ground shadow centred on y = 45.5, x centred on 16.
 */
internal class MonsterArt(internal val img: TileImage) {
    enum class View { FRONT, SIDE, BACK }

    /** Animation state of one frame. [walk] is -2, 0 or 2 (the stride), [flap] lifts wings, [bob] moves the whole body. */
    class Pose(val bob: Int, val phase: Int, val walk: Int, val flap: Int, val eye: Int)

    internal val dark = PaletteRamp.rgba(24, 20, 34)

    // ---- primitives -------------------------------------------------------------------------------------------------

    internal fun put(x: Int, y: Int, c: Int) {
        if (x in 1..30 && y in 1..46) img.setPixel(x, y, c)
    }

    internal fun shade(pal: PaletteRamp, dx: Float, dy: Float, d2: Float, bias: Float, x: Int, y: Int): Int {
        val z = sqrt(max(0f, 1f - d2))
        val light = (-dx * 0.42f - dy * 0.52f + z * 0.74f).coerceIn(0f, 1f)
        return PixelDither.sampleDithered(pal, (0.16f + light * 0.80f + bias).coerceIn(0.06f, 0.99f), x, y, 4, 0.16f)
    }

    /** A tapered limb from ([ax], [ay]) radius [ar] to ([bx], [by]) radius [br]. */
    fun capsule(ax: Float, ay: Float, ar: Float, bx: Float, by: Float, br: Float, pal: PaletteRamp, bias: Float = 0f) {
        val minX = (min(ax - ar, bx - br) - 1).toInt()
        val maxX = (max(ax + ar, bx + br) + 1).toInt()
        val minY = (min(ay - ar, by - br) - 1).toInt()
        val maxY = (max(ay + ar, by + br) + 1).toInt()
        val vx = bx - ax
        val vy = by - ay
        val len2 = vx * vx + vy * vy
        for (y in minY..maxY) {
            for (x in minX..maxX) {
                val px = x + 0.5f
                val py = y + 0.5f
                val t = if (len2 <= 0f) 0f else (((px - ax) * vx + (py - ay) * vy) / len2).coerceIn(0f, 1f)
                val cx = ax + vx * t
                val cy = ay + vy * t
                val r = ar + (br - ar) * t
                val dx = (px - cx) / r
                val dy = (py - cy) / r
                val d2 = dx * dx + dy * dy
                if (d2 <= 1f) put(x, y, shade(pal, dx, dy, d2, bias, x, y))
            }
        }
    }

    /** A shaded ellipse. */
    fun blob(cx: Float, cy: Float, rx: Float, ry: Float, pal: PaletteRamp, bias: Float = 0f) {
        for (y in (cy - ry).toInt() - 1..(cy + ry).toInt() + 1) {
            for (x in (cx - rx).toInt() - 1..(cx + rx).toInt() + 1) {
                val dx = (x + 0.5f - cx) / rx
                val dy = (y + 0.5f - cy) / ry
                val d2 = dx * dx + dy * dy
                if (d2 <= 1f) put(x, y, shade(pal, dx, dy, d2, bias, x, y))
            }
        }
    }

    /** A filled triangle (a horn, a spike, a feather, a wing panel), lighter toward the edge nearest the first vertex. */
    fun spike(x0: Float, y0: Float, x1: Float, y1: Float, x2: Float, y2: Float, pal: PaletteRamp, tone: Float = 0.6f) {
        val minX = floorI(min(x0, min(x1, x2)))
        val maxX = ceilI(max(x0, max(x1, x2)))
        val minY = floorI(min(y0, min(y1, y2)))
        val maxY = ceilI(max(y0, max(y1, y2)))
        val den = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
        if (abs(den) < 1e-4f) return
        for (y in minY..maxY) {
            for (x in minX..maxX) {
                val px = x + 0.5f
                val py = y + 0.5f
                val a = ((y1 - y2) * (px - x2) + (x2 - x1) * (py - y2)) / den
                val b = ((y2 - y0) * (px - x2) + (x0 - x2) * (py - y2)) / den
                val c = 1f - a - b
                if (a >= 0f && b >= 0f && c >= 0f) {
                    // Barycentric weight of the base vertex drives a soft gradient toward the tip.
                    put(x, y, PixelDither.sampleDithered(pal, (tone + (a - 0.33f) * 0.30f).coerceIn(0.06f, 0.99f), x, y, 4, 0.16f))
                }
            }
        }
    }

    internal fun floorI(v: Float) = kotlin.math.floor(v).toInt()
    internal fun ceilI(v: Float) = kotlin.math.ceil(v).toInt()

    /** Two-pixel eye with a dark brow when [big]. */
    internal fun eye(x: Int, y: Int, col: Int, big: Boolean = false) {
        put(x, y, col)
        put(x + 1, y, col)
        if (big) {
            put(x, y + 1, col)
            put(x + 1, y + 1, col)
        }
        put(x, y - 1, dark)
        put(x + 1, y - 1, dark)
    }

    internal fun dot(x: Int, y: Int, col: Int) = put(x, y, col)

    // ---- palettes ---------------------------------------------------------------------------------------------------

    internal fun natural(r: Int, g: Int, b: Int) =
        PaletteRamp.fromBaseColor(PaletteRamp.rgba(r, g, b), steps = 6, hueShift = 0.05f, valueSpread = 0.30f)

    internal val beak = natural(214, 164, 62)
    internal val bone = natural(214, 206, 188)
    internal val pink = natural(222, 150, 150)
    internal val skin = natural(196, 152, 118)
    internal val ember = natural(250, 150, 52)
    internal val glass = natural(150, 214, 232)
    internal val ice = natural(190, 232, 250)
    internal val stone = natural(120, 114, 112)
    internal val voidRamp = natural(40, 40, 70)
    internal val membrane = natural(92, 54, 84)

    // ---- dispatch ---------------------------------------------------------------------------------------------------

    /** Draws [kind]; returns false for the humanoid monsters, which are drawn from the paper-doll generator instead. */
    fun draw(kind: RpgEnemyKind, pal: PaletteRamp, view: View, cx: Int, pose: Pose, eyeCol: Int): Boolean {
        when (kind) {
            RpgEnemyKind.PHEASANT -> bird(pal, view, cx, pose, eyeCol, tail = 5, crest = true, breast = null, size = 1.1f)
            RpgEnemyKind.TURTLEDOVE -> bird(pal, view, cx, pose, eyeCol, tail = 2, crest = false, breast = bone, size = 1.0f)
            RpgEnemyKind.ROBIN -> bird(pal, view, cx, pose, eyeCol, tail = 1, crest = false, breast = natural(232, 122, 70), size = 0.9f)
            RpgEnemyKind.APPARITION -> ghost(pal, view, cx, pose, eyeCol)
            RpgEnemyKind.POLTERGEIST -> imp(pal, view, cx, pose, eyeCol)
            RpgEnemyKind.FIRE_SPIRIT -> flame(pal, view, cx, pose)
            RpgEnemyKind.WINGED_SNAKE -> snake(pal, view, cx, pose, eyeCol)
            RpgEnemyKind.RATLING -> rat(pal, view, cx, pose)
            RpgEnemyKind.MACAQUE -> ape(pal, view, cx, pose, eyeCol, 0.78f, Ape.MACAQUE)
            RpgEnemyKind.GIANT_APE -> ape(pal, view, cx, pose, eyeCol, 1f, Ape.GIANT)
            RpgEnemyKind.THUNDER_APE -> ape(pal, view, cx, pose, eyeCol, 1f, Ape.THUNDER)
            RpgEnemyKind.ELF_APE -> ape(pal, view, cx, pose, eyeCol, 0.92f, Ape.ELF)
            RpgEnemyKind.SAND_MONSTER -> beetle(pal, view, cx, pose, eyeCol)
            RpgEnemyKind.HILL_MONSTER -> golem(pal, view, cx, pose, eyeCol)
            RpgEnemyKind.SCORPION -> scorpion(pal, view, cx, pose, eyeCol)
            RpgEnemyKind.BLADE_GHOST -> reaper(pal, view, cx, pose)
            RpgEnemyKind.BIRDMAN -> harpy(pal, view, cx, pose, eyeCol, raptor = false)
            RpgEnemyKind.HAWKING -> harpy(pal, view, cx, pose, eyeCol, raptor = true)
            RpgEnemyKind.TERATO_DRAGON -> dragon(pal, view, cx, pose, eyeCol)
            RpgEnemyKind.SNOW_BANSHEE -> banshee(pal, view, cx, pose)
            RpgEnemyKind.BANDIT, RpgEnemyKind.SWORD_MASTER -> return false
        }
        return true
    }

    // ---- birds ------------------------------------------------------------------------------------------------------

    internal fun bird(pal: PaletteRamp, v: View, cx: Int, p: Pose, eyeCol: Int, tail: Int, crest: Boolean, breast: PaletteRamp?, size: Float) {
        val x = cx.toFloat()
        val by = 36f + p.bob
        val s = size
        val sw = p.walk / 2f
        when (v) {
            View.FRONT -> {
                capsule(x - 2.2f, by + 5f, 0.9f, x - 2.2f + sw, 44f, 0.8f, beak)
                capsule(x + 2.2f, by + 5f, 0.9f, x + 2.2f - sw, 44f, 0.8f, beak)
                capsule(x - 6f * s, by - 3f, 2.2f, x - 6.5f * s, by + 3f - p.flap, 1.5f, pal, -0.12f)
                capsule(x + 6f * s, by - 3f, 2.2f, x + 6.5f * s, by + 3f - p.flap, 1.5f, pal, -0.18f)
                blob(x, by, 6f * s, 6f * s, pal)
                if (breast != null) blob(x, by + 1.5f, 3.8f * s, 4.2f * s, breast)
                blob(x, by - 7.5f * s, 4.2f * s, 3.9f * s, pal, 0.04f)
                if (crest) {
                    spike(x - 1.5f, by - 10.5f, x + 1.5f, by - 10.5f, x - 2f, by - 15f, pal, 0.8f)
                    spike(x, by - 10.5f, x + 3f, by - 10.5f, x + 3.5f, by - 14f, pal, 0.7f)
                    blob(x, by - 6.2f, 3.2f, 2.2f, natural(206, 60, 52))
                }
                spike(x - 1.6f, by - 6.4f, x + 1.6f, by - 6.4f, x, by - 3.8f, beak, 0.7f)
                dot(cx - 3, (by - 8.6f).toInt(), if (p.eye == 1) eyeCol else dark)
                dot(cx + 2, (by - 8.6f).toInt(), if (p.eye == 1) eyeCol else dark)
            }
            View.SIDE -> {
                if (tail > 0) {
                    capsule(x + 4f, by - 1f, 2.4f, x + 9f + tail, by - 3f - tail / 2f, 1.2f, pal, -0.10f)
                    if (tail > 3) capsule(x + 4f, by, 1.8f, x + 10f + tail, by - 1f, 0.9f, pal, -0.20f)
                }
                capsule(x - 1f, by + 5f, 0.9f, x - 1f + sw, 44f, 0.8f, beak)
                capsule(x + 2.4f, by + 5f, 0.9f, x + 2.4f - sw, 44f, 0.8f, beak)
                blob(x + 1f, by, 7f * s, 5.2f * s, pal)
                if (breast != null) blob(x - 3f, by + 1.5f, 3.2f * s, 3.4f * s, breast)
                capsule(x, by - 2.5f, 2.5f, x + 4.5f, by + 2f - p.flap, 1.5f, pal, -0.14f)
                blob(x - 5.2f * s, by - 5.2f * s, 3.8f * s, 3.6f * s, pal, 0.04f)
                if (crest) spike(x - 6f, by - 8f, x - 3.5f, by - 8f, x - 1f, by - 13f, pal, 0.8f)
                spike(x - 8.2f * s, by - 6.4f, x - 8.2f * s, by - 4.2f, x - 11.4f * s, by - 5.2f, beak, 0.7f)
                dot((x - 6.6f * s).toInt(), (by - 6.4f).toInt(), if (p.eye == 1) eyeCol else dark)
            }
            View.BACK -> {
                if (tail > 0) spike(x - 3f, by + 3f, x + 3f, by + 3f, x, by + 7f + tail, pal, 0.35f)
                capsule(x - 2.2f, by + 5f, 0.9f, x - 2.2f + sw, 44f, 0.8f, beak)
                capsule(x + 2.2f, by + 5f, 0.9f, x + 2.2f - sw, 44f, 0.8f, beak)
                blob(x, by, 6f * s, 6f * s, pal, -0.05f)
                capsule(x - 6f * s, by - 3f, 2.2f, x - 6.5f * s, by + 3f - p.flap, 1.5f, pal, -0.12f)
                capsule(x + 6f * s, by - 3f, 2.2f, x + 6.5f * s, by + 3f - p.flap, 1.5f, pal, -0.18f)
                blob(x, by - 7.5f * s, 4.2f * s, 3.9f * s, pal, 0f)
                if (crest) spike(x - 1.5f, by - 10.5f, x + 1.5f, by - 10.5f, x, by - 15f, pal, 0.8f)
            }
        }
    }

    // ---- floating spirits -------------------------------------------------------------------------------------------

    internal fun hem(x: Float, y: Float, half: Int, pal: PaletteRamp, p: Pose, spread: Float = 2f, tone: Float = 0.38f) {
        for (i in -half..half) {
            val tipDrop = 4f + ((p.phase + abs(i)) % 3)
            spike(x + i * spread - 1.2f, y, x + i * spread + 1.2f, y, x + i * spread, y + tipDrop, pal, tone)
        }
    }

    internal fun ghost(pal: PaletteRamp, v: View, cx: Int, p: Pose, eyeCol: Int) {
        val x = cx.toFloat()
        val fy = 27f + p.bob
        val armUp = if (p.phase % 2 == 1) -2f else 0f
        hem(x, fy + 10f, 3, pal, p)
        capsule(x - 6.5f, fy + 1f, 2f, x - 11f, fy + 8f + armUp, 1.5f, pal, -0.16f)
        capsule(x + 6.5f, fy + 1f, 2f, x + 11f, fy + 8f + armUp, 1.5f, pal, -0.22f)
        capsule(x, fy - 3f, 6.8f, x, fy + 8f, 6f, pal)
        when (v) {
            View.FRONT -> {
                blob(x - 2.5f, fy - 4f, 1.9f, 2.4f, voidRamp)
                blob(x + 2.5f, fy - 4f, 1.9f, 2.4f, voidRamp)
                dot(cx - 3, (fy - 4f).toInt(), eyeCol)
                dot(cx + 2, (fy - 4f).toInt(), eyeCol)
                blob(x, fy + 1.5f, 1.4f, 2f, voidRamp)
            }
            View.SIDE -> {
                blob(x - 4f, fy - 4f, 1.9f, 2.4f, voidRamp)
                dot(cx - 5, (fy - 4f).toInt(), eyeCol)
                blob(x - 4.5f, fy + 1.5f, 1.2f, 1.8f, voidRamp)
            }
            View.BACK -> Unit
        }
    }

    internal fun imp(pal: PaletteRamp, v: View, cx: Int, p: Pose, eyeCol: Int) {
        val x = cx.toFloat()
        val fy = 30f + p.bob
        val lantern = natural(255, 214, 110)
        // lantern on a hook held out to the right (left on the side view's far hand)
        val lx = if (v == View.SIDE) x - 10f else x + 10f
        capsule(lx, fy - 6f, 0.7f, lx, fy - 2f, 0.7f, stone)
        blob(lx, fy + 1.5f, 3.4f, 4.2f, lantern)
        blob(lx, fy + 1.5f, 1.6f, 2.2f, natural(255, 250, 200))
        hem(x, fy + 7f, 2, pal, p, 2.2f)
        capsule(x - 5f, fy, 2f, x - 8f, fy + 6f, 1.5f, pal, -0.16f)
        capsule(x + 5f, fy, 2f, x + 8f, fy + 6f, 1.5f, pal, -0.22f)
        capsule(x, fy, 5.2f, x, fy + 6f, 4.6f, pal)
        blob(x, fy - 6.5f, 5.4f, 4.8f, pal, 0.05f)
        spike(x - 4.5f, fy - 8f, x - 3f, fy - 5f, x - 9f, fy - 11f, pal, 0.75f)
        spike(x + 4.5f, fy - 8f, x + 3f, fy - 5f, x + 9f, fy - 11f, pal, 0.6f)
        if (v != View.BACK) {
            val ex = if (v == View.SIDE) cx - 4 else cx - 3
            eye(ex, (fy - 7f).toInt(), eyeCol, true)
            if (v == View.FRONT) eye(cx + 2, (fy - 7f).toInt(), eyeCol, true)
            blob(if (v == View.SIDE) x - 4f else x, fy - 3.2f, 2.2f, 1.1f, voidRamp)
        }
    }

    internal fun flame(pal: PaletteRamp, v: View, cx: Int, p: Pose) {
        val x = cx.toFloat()
        val fy = 29f + p.bob
        val f = if (p.phase % 2 == 0) 1f else -1f
        // flickering tongues, back to front
        spike(x - 6f, fy - 4f, x - 1f, fy - 4f, x - 5f + f, fy - 15f, pal, 0.7f)
        spike(x + 6f, fy - 4f, x + 1f, fy - 4f, x + 5f - f, fy - 14f, pal, 0.62f)
        spike(x - 4f, fy - 6f, x + 4f, fy - 6f, x + f, fy - 18f, pal, 0.8f)
        capsule(x - 6.5f, fy + 2f, 2f, x - 10f, fy + 8f, 1.4f, pal, -0.1f)
        capsule(x + 6.5f, fy + 2f, 2f, x + 10f, fy + 8f, 1.4f, pal, -0.2f)
        blob(x, fy + 2f, 7.4f, 9f, pal)
        spike(x - 6f, fy + 8f, x - 2f, fy + 9f, x - 4f - f, fy + 14f, pal, 0.5f)
        spike(x + 6f, fy + 8f, x + 2f, fy + 9f, x + 4f + f, fy + 14f, pal, 0.45f)
        blob(x, fy + 3.5f, 4f, 5.4f, ember, 0.12f)
        blob(x, fy + 4.5f, 2.2f, 3.2f, natural(255, 240, 180), 0.2f)
        if (v != View.BACK) {
            val ex = if (v == View.SIDE) cx - 4 else cx - 3
            eye(ex, (fy - 1f).toInt(), dark, true)
            if (v == View.FRONT) eye(cx + 2, (fy - 1f).toInt(), dark, true)
        }
    }

    // ---- snake ------------------------------------------------------------------------------------------------------

    internal fun snake(pal: PaletteRamp, v: View, cx: Int, p: Pose, eyeCol: Int) {
        val x = cx.toFloat()
        val n = 11
        val xs = FloatArray(n)
        val ys = FloatArray(n)
        val rs = FloatArray(n)
        for (i in 0 until n) {
            val t = i / (n - 1f)
            ys[i] = 43f - i * 2.3f + p.bob
            xs[i] = x + sin(i * 0.85f + p.phase * 0.9f) * 4.2f * (1f - t * 0.35f)
            rs[i] = 3.9f - t * 1.2f
        }
        val wingY = ys[6]
        val wx = xs[6]
        val fl = p.flap * 1f
        // wings behind the body
        for ((i, tone) in listOf(0.55f, 0.66f, 0.78f).withIndex()) {
            spike(wx - 2f, wingY, wx - 15f + i, wingY - 11f + i * 5f - fl, wx - 7f, wingY + 4f + i * 2f, bone, tone)
            spike(wx + 2f, wingY, wx + 15f - i, wingY - 11f + i * 5f - fl, wx + 7f, wingY + 4f + i * 2f, bone, tone - 0.12f)
        }
        for (i in 0 until n - 1) capsule(xs[i], ys[i], rs[i], xs[i + 1], ys[i + 1], rs[i + 1], pal, if (i % 2 == 0) 0f else -0.08f)
        val hx = xs[n - 1]
        val hy = ys[n - 1]
        val face = if (v == View.SIDE) -2.5f else 0f
        blob(hx + face, hy - 1f, 4.2f, 3.6f, pal, 0.05f)
        if (v != View.BACK) {
            val sx = if (v == View.SIDE) hx - 6f else hx
            blob(sx, hy + 0.5f, 2.6f, 2f, pal, 0.05f)
            dot(hx.toInt() - 2 + face.toInt(), (hy - 2f).toInt(), if (p.eye == 1) eyeCol else dark)
            if (v == View.FRONT) dot(hx.toInt() + 2, (hy - 2f).toInt(), if (p.eye == 1) eyeCol else dark)
            val red = PaletteRamp.rgba(210, 60, 70)
            dot(sx.toInt(), (hy + 3f).toInt(), red)
            dot(sx.toInt() - 1, (hy + 4f).toInt(), red)
            dot(sx.toInt() + 1, (hy + 4f).toInt(), red)
        }
    }

    // ---- rat --------------------------------------------------------------------------------------------------------

    internal fun rat(pal: PaletteRamp, v: View, cx: Int, p: Pose) {
        val x = cx.toFloat()
        val by = 36f + p.bob
        val sw = p.walk / 2f
        val red = PaletteRamp.rgba(230, 70, 70)
        when (v) {
            View.FRONT -> {
                capsule(x + 5f, by + 5f, 1.1f, x + 11f, by + 2f, 0.9f, pink)
                capsule(x + 11f, by + 2f, 0.9f, x + 13f, by - 4f, 0.7f, pink)
                capsule(x - 3f, by + 4f, 2.2f, x - 3f + sw, 44f, 1.8f, pal, -0.08f)
                capsule(x + 3f, by + 4f, 2.2f, x + 3f - sw, 44f, 1.8f, pal, -0.14f)
                blob(x, by, 5.8f, 6.4f, pal)
                blob(x, by + 1.5f, 3.2f, 4f, pal, 0.14f)
                capsule(x - 5f, by - 2f, 1.7f, x - 6f, by + 3f, 1.4f, pal, -0.1f)
                capsule(x + 5f, by - 2f, 1.7f, x + 6f, by + 3f, 1.4f, pal, -0.16f)
                blob(x - 3.8f, by - 11f, 2.5f, 2.7f, pal, -0.05f)
                blob(x + 3.8f, by - 11f, 2.5f, 2.7f, pal, -0.1f)
                blob(x - 3.8f, by - 11f, 1.4f, 1.6f, pink)
                blob(x + 3.8f, by - 11f, 1.4f, 1.6f, pink)
                blob(x, by - 7.5f, 4.6f, 4f, pal, 0.05f)
                blob(x, by - 5.5f, 2.2f, 1.8f, pink)
                dot(cx - 3, (by - 8.5f).toInt(), red)
                dot(cx + 2, (by - 8.5f).toInt(), red)
                dot(cx, (by - 4.2f).toInt(), PaletteRamp.rgba(250, 244, 230))
            }
            View.SIDE -> {
                capsule(x + 7f, by + 3f, 1.1f, x + 13f, by, 0.9f, pink)
                capsule(x + 13f, by, 0.9f, x + 14f, by - 6f, 0.7f, pink)
                capsule(x + 4f, by + 3f, 2.2f, x + 4f - sw, 44f, 1.8f, pal, -0.14f)
                capsule(x - 2f, by + 3f, 2.2f, x - 2f + sw, 44f, 1.8f, pal, -0.08f)
                blob(x + 2f, by + 0.5f, 7.2f, 5.4f, pal)
                capsule(x - 4f, by, 1.5f, x - 6f, by + 4f, 1.3f, pal, -0.1f)
                blob(x - 5f, by - 5.5f, 3.9f, 3.6f, pal, 0.05f)
                capsule(x - 7.5f, by - 5f, 1.8f, x - 11f, by - 4.2f, 0.9f, pal, 0.05f)
                dot(cx - 12, (by - 4f).toInt(), pink.colors[0])
                blob(x - 3.2f, by - 10f, 2.3f, 2.6f, pal, -0.05f)
                blob(x - 3.2f, by - 10f, 1.2f, 1.5f, pink)
                dot(cx - 7, (by - 6.5f).toInt(), red)
            }
            View.BACK -> {
                capsule(x, by + 5f, 1.1f, x + 2f, by + 8f, 0.9f, pink)
                capsule(x - 3f, by + 4f, 2.2f, x - 3f + sw, 44f, 1.8f, pal, -0.08f)
                capsule(x + 3f, by + 4f, 2.2f, x + 3f - sw, 44f, 1.8f, pal, -0.14f)
                blob(x, by, 5.8f, 6.4f, pal, -0.05f)
                blob(x - 3.8f, by - 11f, 2.5f, 2.7f, pal, -0.05f)
                blob(x + 3.8f, by - 11f, 2.5f, 2.7f, pal, -0.1f)
                blob(x, by - 7.5f, 4.6f, 4f, pal)
            }
        }
    }

    // ---- apes -------------------------------------------------------------------------------------------------------

    enum class Ape { MACAQUE, GIANT, THUNDER, ELF }

}
