package com.morgana.artgen.sprite.hero

import com.morgana.artgen.TileImage
import com.morgana.artgen.material.PaletteRamp
import kotlin.math.abs
import kotlin.math.atan2
import kotlin.math.ceil
import kotlin.math.floor
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sqrt

/** A five-step colour ramp (deep shadow to highlight) for one material; [shiny] metals take harder light. */
internal class Mat(val ramp: IntArray, val shiny: Boolean = false) {
    companion object {
        fun of(base: Int, shiny: Boolean = false, spread: Float = 0.44f): Mat =
            Mat(PaletteRamp.fromBaseColor(base, 5, hueShift = 0.10f, valueSpread = if (shiny) spread + 0.08f else spread).colors, shiny)
    }
}

/**
 * Projects character space to a 3/4 top-down cell for one facing: x on screen, depth toward the viewer, and the screen
 * row (a nearer point sits a little lower, as the ground recedes upward).
 */
internal class View(val facing: HeroFacing, val cx: Float, val groundY: Float, val scale: Float = 1f) {
    private val tilt = 0.3f
    fun sx(p: V3): Float = cx + scale * when (facing) { HeroFacing.S -> -p.x; HeroFacing.N -> p.x; HeroFacing.E -> p.z; HeroFacing.W -> -p.z }
    fun depth(p: V3): Float = scale * when (facing) { HeroFacing.S -> p.z; HeroFacing.N -> -p.z; HeroFacing.E -> p.x; HeroFacing.W -> -p.x }
    fun sy(p: V3): Float = groundY - p.y * scale + depth(p) * tilt

    /** A view-space normal (x right, y down, z toward the viewer) in character space. */
    fun toLocal(n: V3): V3 = when (facing) {
        HeroFacing.S -> V3(-n.x, -n.y, n.z)
        HeroFacing.N -> V3(n.x, -n.y, -n.z)
        HeroFacing.E -> V3(n.z, -n.y, n.x)
        HeroFacing.W -> V3(-n.z, -n.y, -n.x)
    }

    /** A character-space direction in view space. */
    fun toView(d: V3): V3 = V3(sx(d) - cx, -d.y, depth(d))

    /** The local half extent shown across the screen for a cross-section [halfWidth] (x) by [halfDepth] (z). */
    fun across(halfWidth: Float, halfDepth: Float): Float = scale * if (facing == HeroFacing.S || facing == HeroFacing.N) halfWidth else halfDepth
    fun through(halfWidth: Float, halfDepth: Float): Float = scale * if (facing == HeroFacing.S || facing == HeroFacing.N) halfDepth else halfWidth
}

/**
 * A depth-tested pixel canvas. Every pixel remembers its material, tone (0..4), depth, part and layer, so the finish can
 * draw contour lines where a nearer part crosses a farther one, outline the silhouette and add a rim light, and so one
 * layer (a piece of gear) can be cut out of the whole figure with everything in front of it already hidden.
 */
internal class HeroCanvas(val w: Int, val h: Int, val view: View) {
    val depth = FloatArray(w * h) { -1e9f }
    val mat = arrayOfNulls<Mat>(w * h)
    val tone = IntArray(w * h)
    val part = IntArray(w * h) { -1 }
    val layer = IntArray(w * h) { -1 }
    private var nextPart = 0
    var currentLayer = 0

    fun newPart(): Int = nextPart++

    fun plot(x: Int, y: Int, d: Float, m: Mat, t: Int, p: Int) {
        if (x !in 0 until w || y !in 0 until h) return
        val i = y * w + x
        if (d < depth[i]) return
        depth[i] = d; mat[i] = m; tone[i] = t.coerceIn(0, 4); part[i] = p; layer[i] = currentLayer
    }

    /** Light from the upper left and a little in front; returns a tone 0..4. */
    fun shade(n: V3, m: Mat, bias: Float = 0f): Int {
        val l = -0.50f * n.x - 0.60f * n.y + 0.62f * n.z + bias
        val v = if (m.shiny) l * 1.35f - 0.1f else l
        return when {
            v > 0.80f -> 4
            v > 0.48f -> 3
            v > 0.16f -> 2
            v > -0.18f -> 1
            else -> 0
        }
    }

    /**
     * A ball (head, hand, shoulder guard). [pick] sees the character-space normal and returns the material for that spot,
     * or null to leave it empty (hair partings, a helmet's face opening). [radial] widens the outline by screen angle
     * (0 = up, clockwise) for spikes.
     */
    fun sphere(
        c: V3, r: Float, m: Mat, p: Int = newPart(), bias: Float = 0f,
        radial: ((Float) -> Float)? = null,
        pick: ((V3) -> Mat?)? = null
    ) {
        val cx = view.sx(c); val cy = view.sy(c); val cd = view.depth(c)
        val sr = r * view.scale
        val reach = sr + 3f * view.scale
        for (y in floor(cy - reach).toInt()..ceil(cy + reach).toInt()) for (x in floor(cx - reach).toInt()..ceil(cx + reach).toInt()) {
            val dx = x + 0.5f - cx; val dy = y + 0.5f - cy
            val rr = if (radial != null) sr + radial(atan2(dx, -dy)) * view.scale else sr
            val d2 = (dx * dx + dy * dy) / (rr * rr)
            if (d2 > 1f) continue
            val nz = sqrt(1f - d2)
            val n = V3(dx / rr, dy / rr, nz)
            val use = if (pick != null) pick(view.toLocal(n)) ?: continue else m
            plot(x, y, cd + nz * sr, use, shade(n, use, bias), p)
        }
    }

    /**
     * An ellipsoid with optional [chinTaper] on the lower half (for sculpted anime heads).
     */
    fun ellipsoid(
        c: V3, rx: Float, ry: Float, rz: Float, m: Mat, p: Int = newPart(), bias: Float = 0f,
        chinTaper: Float = 0f,
        pick: ((V3) -> Mat?)? = null
    ) {
        val cx = view.sx(c); val cy = view.sy(c); val cd = view.depth(c)
        val ax = view.across(rx, rz)
        val az = view.through(rx, rz)
        val ay = ry * view.scale
        val reachX = ax + 2f * view.scale
        val reachY = ay + 2f * view.scale
        for (y in floor(cy - reachY).toInt()..ceil(cy + reachY).toInt()) {
            val ny = (y + 0.5f - cy) / ay
            if (abs(ny) > 1f) continue
            val taper = if (chinTaper > 0f && ny > 0.15f) 1f - chinTaper * ((ny - 0.15f) / 0.85f) else 1f
            val rowAx = max(0.5f, ax * taper)
            for (x in floor(cx - reachX).toInt()..ceil(cx + reachX).toInt()) {
                val nx = (x + 0.5f - cx) / rowAx
                val d2 = nx * nx + ny * ny
                if (d2 > 1f) continue
                val nz = sqrt(1f - d2)
                val n = V3(nx, ny, nz).norm()
                val use = if (pick != null) pick(view.toLocal(n)) ?: continue else m
                plot(x, y, cd + nz * az, use, shade(n, use, bias), p)
            }
        }
    }

    /** A tapered limb from [a] to [b] with radii [ra] and [rb]. */
    fun capsule(a: V3, b: V3, ra: Float, rb: Float, m: Mat, p: Int = newPart(), bias: Float = 0f) {
        val ax = view.sx(a); val ay = view.sy(a); val ad = view.depth(a)
        val bx = view.sx(b); val by = view.sy(b); val bd = view.depth(b)
        val sra = ra * view.scale; val srb = rb * view.scale
        val vx = bx - ax; val vy = by - ay
        val l2 = max(vx * vx + vy * vy, 1e-4f)
        val rmax = max(sra, srb)
        for (y in floor(min(ay, by) - rmax - 1).toInt()..ceil(max(ay, by) + rmax + 1).toInt()) {
            for (x in floor(min(ax, bx) - rmax - 1).toInt()..ceil(max(ax, bx) + rmax + 1).toInt()) {
                val px = x + 0.5f - ax; val py = y + 0.5f - ay
                val t = ((px * vx + py * vy) / l2).coerceIn(0f, 1f)
                val ox = px - vx * t; val oy = py - vy * t
                val r = sra + (srb - sra) * t
                val dist = sqrt(ox * ox + oy * oy)
                if (dist > r) continue
                val s = dist / r
                val nz = sqrt(max(0f, 1f - s * s))
                val n = if (dist < 1e-4f) V3(0f, 0f, 1f) else V3(ox / dist * s, oy / dist * s, nz)
                plot(x, y, ad + (bd - ad) * t + nz * r, m, shade(n, m, bias), p)
            }
        }
    }

    /**
     * A vertical body of elliptic cross-sections (torso, skirt, coat tails). [rows] go from the lowest to the highest
     * local height: (y, centre, half width, half depth). [pick] sees the surface point as (x / half width, y,
     * z / half depth) in character space and may return another material or null for a gap.
     */
    fun trunk(
        rows: List<TrunkRow>, m: Mat, p: Int = newPart(), bias: Float = 0f,
        roundTop: Boolean = true,
        depthBias: Float = 0f,
        pick: ((Float, Float, Float) -> Mat?)? = null
    ) {
        if (rows.size < 2) return
        val top = rows.last().y; val bottom = rows.first().y
        val y0 = floor(view.sy(rows.last().center.copy(y = top)) - 2).toInt()
        val y1 = ceil(view.sy(rows.first().center.copy(y = bottom)) + 2).toInt()
        for (y in y0..y1) {
            // Find the local height whose row lands on this screen row (rows are near vertical).
            var ly = (view.groundY - (y + 0.5f)) / view.scale
            var row = rowAt(rows, ly)
            ly += (view.depth(row.center) * 0.3f) / view.scale
            if (ly < bottom || ly > top) continue
            row = rowAt(rows, ly)
            val hw = view.across(row.hw, row.hd)
            val hd = view.through(row.hw, row.hd)
            if (hw <= 0.2f) continue
            val cxs = view.sx(row.center)
            val cd = view.depth(row.center)
            val topness = if (roundTop) ((ly - (top - 2.2f)) / 2.2f).coerceIn(0f, 1f) else 0f
            for (x in floor(cxs - hw - 1).toInt()..ceil(cxs + hw + 1).toInt()) {
                val u = (x + 0.5f - cxs) / hw
                val shrink = 1f - topness * topness * 0.55f
                if (abs(u) > shrink) continue
                val uu = u / shrink
                val nz = sqrt(max(0f, 1f - uu * uu))
                val n = V3(uu, -topness * 0.8f, nz).norm()
                val use = if (pick != null) {
                    val loc = view.toLocal(V3(uu, 0f, nz))
                    pick(loc.x, ly, loc.z) ?: continue
                } else m
                plot(x, y, cd + nz * hd + depthBias * view.scale, use, shade(n, use, bias), p)
            }
        }
    }

    private fun rowAt(rows: List<TrunkRow>, y: Float): TrunkRow {
        if (y <= rows.first().y) return rows.first()
        if (y >= rows.last().y) return rows.last()
        for (i in 1 until rows.size) {
            val a = rows[i - 1]; val b = rows[i]
            if (y <= b.y) {
                val t = (y - a.y) / max(1e-4f, b.y - a.y)
                return TrunkRow(y, a.center.lerp(b.center, t), a.hw + (b.hw - a.hw) * t, a.hd + (b.hd - a.hd) * t)
            }
        }
        return rows.last()
    }

    /**
     * A flat plate facing [normal] (a shield), a disc of [radius] or, with [halfW] and [halfH], a rectangle; a one-pixel
     * rim in [rim].
     */
    fun plate(c: V3, normal: V3, m: Mat, rim: Mat, radius: Float = 0f, halfW: Float = 0f, halfH: Float = 0f, p: Int = newPart()) {
        val n = view.toView(normal.norm())
        val cx = view.sx(c); val cy = view.sy(c); val cd = view.depth(c)
        val nz = if (abs(n.z) < 0.25f) (if (n.z < 0) -0.25f else 0.25f) else n.z
        val sradius = radius * view.scale
        val shalfW = halfW * view.scale
        val shalfH = halfH * view.scale
        val reach = max(sradius, max(shalfW, shalfH)) + 2f * view.scale
        // In-plane axes: up, and across (perpendicular to up and the normal).
        val upV = view.toView(V3(0f, 1f, 0f))
        val acrossV = V3(n.y * upV.z - n.z * upV.y, n.z * upV.x - n.x * upV.z, n.x * upV.y - n.y * upV.x).norm()
        for (y in floor(cy - reach).toInt()..ceil(cy + reach).toInt()) for (x in floor(cx - reach).toInt()..ceil(cx + reach).toInt()) {
            val dx = x + 0.5f - cx; val dy = y + 0.5f - cy
            val dz = -(n.x * dx + n.y * dy) / nz
            val q = V3(dx, dy, dz)
            val inside: Boolean
            val edge: Boolean
            if (sradius > 0f) {
                val d = q.len()
                inside = d <= sradius; edge = d > sradius - 1.1f * view.scale
            } else {
                val a = abs(q.dot(acrossV)); val v = abs(q.dot(upV))
                inside = a <= shalfW && v <= shalfH; edge = a > shalfW - 1.1f * view.scale || v > shalfH - 1.1f * view.scale
            }
            if (!inside) continue
            val bulge = if (sradius > 0f) q * (0.35f / sradius) else V3.ZERO
            val sn = V3(n.x + bulge.x, n.y + bulge.y, n.z).norm()
            val sm = if (edge) rim else m
            plot(x, y, cd + dz, sm, shade(if (n.z < 0) V3(-sn.x, sn.y, -sn.z) else sn, sm), p)
        }
    }

    /** Sets one pixel over what is there when it is part [onPart] (a face detail on the head). */
    fun detail(x: Int, y: Int, m: Mat, t: Int, onPart: Int, setLayer: Int = -1) {
        if (x !in 0 until w || y !in 0 until h) return
        val i = y * w + x
        if (part[i] != onPart) return
        mat[i] = m; tone[i] = t
        if (setLayer >= 0) layer[i] = setLayer
    }

    /**
     * The finished picture of the pixels whose layer is in [layers]: contour lines one tone darker where a part meets a
     * nearer one, a dark outline around the silhouette, and a cool rim light on the shadowed right edge.
     */
    fun finish(layers: Set<Int>): TileImage {
        val out = TileImage(w, h)
        val keep = BooleanArray(w * h) { mat[it] != null && layer[it] in layers }
        val t = tone.copyOf()
        for (y in 0 until h) for (x in 0 until w) {
            val i = y * w + x
            if (!keep[i]) continue
            // Contour: a nearer, different part right beside this pixel throws a line on it.
            var nearer = false
            for ((ox, oy) in NEIGHBOURS) {
                val nx = x + ox; val ny = y + oy
                if (nx !in 0 until w || ny !in 0 until h) continue
                val j = ny * w + nx
                if (mat[j] == null || part[j] == part[i]) continue
                if (depth[j] > depth[i] + 0.75f * view.scale) { nearer = true; break }
            }
            if (nearer) t[i] = max(0, t[i] - 1) - if (t[i] >= 3) 1 else 0
            // Rim light on the shadow side against empty space.
            val right = if (x + 1 < w) mat[i + 1] else null
            if (right == null && t[i] <= 2 && y > 0) t[i] = t[i] + 1
        }
        for (i in 0 until w * h) if (keep[i]) out.pixels[i] = mat[i]!!.ramp[t[i]]
        // Outline.
        for (y in 0 until h) for (x in 0 until w) {
            val i = y * w + x
            if (keep[i]) continue
            // Outline only empty space, or a farther pixel of another layer (so gear outlines over the body behind it).
            var src = -1
            for ((ox, oy) in NEIGHBOURS) {
                val nx = x + ox; val ny = y + oy
                if (nx !in 0 until w || ny !in 0 until h) continue
                val j = ny * w + nx
                if (keep[j] && (mat[i] == null || depth[i] < depth[j] - 1.2f * view.scale)) { src = j; break }
            }
            if (src < 0) continue
            out.pixels[i] = outlineOf(mat[src]!!.ramp[0])
        }
        return out
    }

    private fun outlineOf(c: Int): Int {
        val r = (c ushr 24) and 0xFF; val g = (c ushr 16) and 0xFF; val b = (c ushr 8) and 0xFF
        return PaletteRamp.rgba((r * 0.22f + 16 * 0.78f).toInt(), (g * 0.22f + 14 * 0.78f).toInt(), (b * 0.22f + 26 * 0.78f).toInt())
    }

    companion object {
        private val NEIGHBOURS = listOf(1 to 0, -1 to 0, 0 to 1, 0 to -1)
    }
}

internal data class TrunkRow(val y: Float, val center: V3, val hw: Float, val hd: Float)
