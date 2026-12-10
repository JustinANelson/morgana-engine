package com.morgana.artgen.vfx

import com.morgana.artgen.TileImage
import com.morgana.artgen.material.PaletteRamp
import kotlin.math.PI
import kotlin.math.abs
import kotlin.math.atan2
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt
import kotlin.math.sin
import kotlin.random.Random

/**
 * Deterministic horizontal-strip VFX renderer (`cellSize * frames` x `cellSize`).
 */
object VfxRenderer {

    fun renderStrip(entry: VfxEntry, cellSize: Int = 48, frames: Int = 5): TileImage {
        val out = TileImage(cellSize * frames, cellSize)
        val ramp = intArrayOf(
            entry.core,
            blend(entry.core, entry.primary, 0.45f),
            entry.primary,
            blend(entry.primary, entry.secondary, 0.55f),
            entry.secondary
        )
        for (f in 0 until frames) {
            val cell = TileImage(cellSize, cellSize)
            val progress = if (frames <= 1) 0.5f else f.toFloat() / (frames - 1)
            renderFrame(cell, entry, ramp, f, frames, progress)
            out.drawImage(cell, 0, 0, cellSize, cellSize, f * cellSize, 0)
        }
        return out
    }

    private fun renderFrame(
        img: TileImage,
        entry: VfxEntry,
        ramp: IntArray,
        frame: Int,
        totalFrames: Int,
        t: Float
    ) {
        val s = img.width
        val cx = (s - 1) / 2f
        val cy = (s - 1) / 2f
        val maxR = s * 0.42f
        val rng = Random(entry.seed)
        val angles = FloatArray(10) { (rng.nextFloat() * 2f * PI).toFloat() }
        val speeds = FloatArray(10) { 0.55f + rng.nextFloat() * 0.55f }

        when (entry.kind) {
            VfxKind.FIRE_BURST, VfxKind.SPARK_BURST -> {
                val r = maxR * (0.25f + 0.85f * sin(t * PI * 0.85).toFloat())
                val hole = if (t > 0.55f) (t - 0.55f) * 1.4f else 0f
                val alpha = if (t > 0.75f) (1f - (t - 0.75f) * 3.2f).coerceIn(0.15f, 1f) else 1f
                drawLobedBlob(img, cx, cy, r, ramp, lobes = 0.22f, phase = frame * 0.7f, hole = hole, alphaScale = alpha)
                drawSparks(img, cx, cy, angles, speeds, maxR * (0.3f + t * 0.75f), ramp, alpha)
            }
            VfxKind.HEAL_PULSE, VfxKind.PHASE_BLINK -> {
                val r = maxR * (0.3f + t * 0.65f)
                val alpha = (1f - abs(t - 0.4f) * 0.9f).coerceIn(0.25f, 1f)
                drawRing(img, cx, cy, r, max(2f, s * 0.08f), ramp, alpha)
                drawRing(img, cx, cy, r * 0.55f, max(1.5f, s * 0.05f), ramp, alpha * 0.8f)
                drawMotes(img, cx, cy, angles, speeds, r, -t * s * 0.18f, ramp, alpha)
            }
            VfxKind.FROST_RING, VfxKind.FROST_SHATTER -> {
                val r = maxR * (0.28f + t * 0.68f)
                val alpha = if (t > 0.7f) (1f - (t - 0.7f) * 2.5f).coerceIn(0.2f, 1f) else 1f
                drawRing(img, cx, cy, r, max(2.5f, s * 0.10f), ramp, alpha)
                val shards = 6
                for (i in 0 until shards) {
                    val ang = i * (2f * PI.toFloat() / shards) + frame * 0.15f
                    val dist = r * (if (entry.kind == VfxKind.FROST_SHATTER) 0.5f + t * 0.55f else 0.85f)
                    val sx = cx + cos(ang) * dist
                    val sy = cy + sin(ang) * dist
                    drawDiamond(img, sx, sy, max(2f, s * 0.08f * (1f - t * 0.35f)), ramp[1], alpha)
                }
            }
            VfxKind.LIGHT_PILLAR -> {
                val halfW = s * (0.12f + 0.14f * sin(t * PI).toFloat())
                val alpha = if (t > 0.75f) (1f - (t - 0.75f) * 3f).coerceIn(0.2f, 1f) else 1f
                for (y in 2 until s - 2) {
                    val vFade = 1f - abs(y - cy) / (s * 0.52f)
                    if (vFade <= 0f) continue
                    for (x in 2 until s - 2) {
                        val d = abs(x - cx) / max(1f, halfW)
                        if (d <= 1f) {
                            val idx = (d * 4f).roundToInt().coerceIn(0, 4)
                            val col = withAlpha(ramp[idx], (255 * alpha * vFade).roundToInt().coerceIn(0, 255))
                            blendPixel(img, x, y, col)
                        }
                    }
                }
                drawMotes(img, cx, cy, angles, speeds, halfW * 1.4f, -t * s * 0.25f, ramp, alpha)
            }
            VfxKind.SHADOW_IMPACT, VfxKind.HEAVY_SLAM, VfxKind.SUNDER_IMPACT, VfxKind.GUARD_SHOCKWAVE -> {
                val r = maxR * (0.25f + t * 0.72f)
                val alpha = if (t > 0.65f) (1f - (t - 0.65f) * 2.4f).coerceIn(0.15f, 1f) else 1f
                drawRing(img, cx, cy, r, max(3f, s * 0.12f), ramp, alpha)
                if (t < 0.75f) {
                    drawLobedBlob(img, cx, cy, r * 0.52f, ramp, lobes = 0.28f, phase = frame * 0.9f, hole = 0f, alphaScale = alpha * 0.9f)
                }
                drawSparks(img, cx, cy, angles, speeds, r * 1.05f, ramp, alpha)
            }
            VfxKind.QUICK_SLASH -> drawSlashArc(img, cx, cy, maxR, ramp, startDeg = -135f, sweepDeg = 170f, t = t, width = s * 0.11f)
            VfxKind.REVERSE_SLASH -> drawSlashArc(img, cx, cy, maxR, ramp, startDeg = 45f, sweepDeg = -170f, t = t, width = s * 0.11f)
            VfxKind.CROSS_SLASH -> {
                drawSlashArc(img, cx, cy, maxR, ramp, startDeg = -135f, sweepDeg = 160f, t = t, width = s * 0.09f)
                drawSlashArc(img, cx, cy, maxR, ramp, startDeg = -45f, sweepDeg = -160f, t = t, width = s * 0.09f)
            }
            VfxKind.HEAVY_CLEAVE, VfxKind.STEEL_FAN -> {
                drawSlashArc(img, cx, cy, maxR * 1.05f, ramp, startDeg = -160f, sweepDeg = 210f, t = t, width = s * 0.15f)
                if (entry.kind == VfxKind.STEEL_FAN) {
                    drawSparks(img, cx, cy, angles, speeds, maxR * (0.4f + t * 0.6f), ramp, 1f - t * 0.4f)
                }
            }
            VfxKind.PIERCING_LUNGE -> {
                val len = s * (0.28f + t * 0.52f)
                val alpha = if (t > 0.75f) (1f - (t - 0.75f) * 3f).coerceIn(0.2f, 1f) else 1f
                val x0 = (cx - len * 0.5f).roundToInt()
                val x1 = (cx + len * 0.5f).roundToInt()
                for (x in x0..x1) {
                    val u = if (x1 == x0) 1f else (x - x0).toFloat() / (x1 - x0)
                    val halfH = max(1f, s * 0.11f * (1f - u * 0.65f))
                    for (y in (cy - halfH).roundToInt()..(cy + halfH).roundToInt()) {
                        val dy = abs(y - cy) / halfH
                        val idx = (dy * 3.5f).roundToInt().coerceIn(0, 4)
                        blendPixel(img, x, y, withAlpha(ramp[idx], (255 * alpha).roundToInt()))
                    }
                }
            }
            VfxKind.GLITCH_STEP -> {
                val alpha = if (t > 0.75f) (1f - (t - 0.75f) * 3f).coerceIn(0.2f, 1f) else 0.95f
                val bands = 7
                for (b in 0 until bands) {
                    val yCenter = (s * 0.18f + b * (s * 0.64f / bands)).roundToInt()
                    val offset = ((rng.nextFloat() - 0.5f) * s * 0.36f).roundToInt()
                    val halfW = (s * (0.14f + rng.nextFloat() * 0.22f) * (1f - t * 0.4f)).roundToInt()
                    val col = withAlpha(ramp[b % 4], (235 * alpha).roundToInt())
                    for (y in (yCenter - 1)..(yCenter + 1)) {
                        for (x in (cx.roundToInt() + offset - halfW)..(cx.roundToInt() + offset + halfW)) {
                            blendPixel(img, x, y, col)
                        }
                    }
                }
            }
        }
    }

    private fun drawLobedBlob(
        img: TileImage, cx: Float, cy: Float, radius: Float, ramp: IntArray,
        lobes: Float, phase: Float, hole: Float, alphaScale: Float
    ) {
        if (radius <= 0.5f) return
        for (y in 0 until img.height) {
            for (x in 0 until img.width) {
                val dx = x - cx
                val dy = y - cy
                val ang = atan2(dy, dx)
                val mod = 1f + lobes * sin(ang * 3f + phase) + lobes * 0.5f * cos(ang * 5f - phase)
                val d = hypot(dx, dy) / (radius * mod)
                if (d <= 1f && d >= hole) {
                    val band = (d * 4.5f).toInt().coerceIn(0, 4)
                    val a = ((255 - band * 32) * alphaScale).roundToInt().coerceIn(0, 255)
                    blendPixel(img, x, y, withAlpha(ramp[band], a))
                }
            }
        }
    }

    private fun drawRing(img: TileImage, cx: Float, cy: Float, radius: Float, thickness: Float, ramp: IntArray, alphaScale: Float) {
        val inner = max(0f, radius - thickness)
        for (y in 0 until img.height) {
            for (x in 0 until img.width) {
                val d = hypot(x - cx, y - cy)
                if (d in inner..radius) {
                    val norm = abs((d - (inner + radius) * 0.5f) / max(0.5f, thickness * 0.5f))
                    val band = (norm * 4f).roundToInt().coerceIn(0, 4)
                    val a = ((255 - band * 35) * alphaScale).roundToInt().coerceIn(0, 255)
                    blendPixel(img, x, y, withAlpha(ramp[band], a))
                }
            }
        }
    }

    private fun drawSlashArc(
        img: TileImage, cx: Float, cy: Float, radius: Float, ramp: IntArray,
        startDeg: Float, sweepDeg: Float, t: Float, width: Float
    ) {
        val head = startDeg + sweepDeg * min(1f, t * 1.25f)
        val tail = startDeg + sweepDeg * max(0f, (t - 0.25f) * 1.15f)
        val lo = min(head, tail)
        val hi = max(head, tail)
        val alpha = if (t > 0.72f) (1f - (t - 0.72f) * 3f).coerceIn(0.15f, 1f) else 1f
        for (y in 0 until img.height) {
            for (x in 0 until img.width) {
                val dx = x - cx
                val dy = y - cy
                val d = hypot(dx, dy)
                if (d !in (radius - width)..radius) continue
                var deg = Math.toDegrees(atan2(dy.toDouble(), dx.toDouble())).toFloat()
                while (deg < lo - 180f) deg += 360f
                while (deg > hi + 180f) deg -= 360f
                if (deg in lo..hi) {
                    val radialNorm = abs((d - (radius - width * 0.5f)) / max(0.5f, width * 0.5f))
                    val band = (radialNorm * 4f).roundToInt().coerceIn(0, 4)
                    blendPixel(img, x, y, withAlpha(ramp[band], ((255 - band * 28) * alpha).roundToInt().coerceIn(0, 255)))
                }
            }
        }
    }

    private fun drawSparks(img: TileImage, cx: Float, cy: Float, angles: FloatArray, speeds: FloatArray, dist: Float, ramp: IntArray, alpha: Float) {
        for (i in angles.indices) {
            val d = dist * speeds[i]
            val sx = (cx + cos(angles[i]) * d).roundToInt()
            val sy = (cy + sin(angles[i]) * d).roundToInt()
            val col = withAlpha(ramp[i % 3], (240 * alpha).roundToInt().coerceIn(0, 255))
            blendPixel(img, sx, sy, col)
            blendPixel(img, sx - cos(angles[i]).roundToInt(), sy - sin(angles[i]).roundToInt(), withAlpha(ramp[2], (160 * alpha).roundToInt().coerceIn(0, 255)))
        }
    }

    private fun drawMotes(img: TileImage, cx: Float, cy: Float, angles: FloatArray, speeds: FloatArray, radius: Float, yOff: Float, ramp: IntArray, alpha: Float) {
        for (i in angles.indices) {
            val sx = (cx + cos(angles[i]) * radius * 0.7f * speeds[i]).roundToInt()
            val sy = (cy + sin(angles[i]) * radius * 0.45f + yOff * speeds[i]).roundToInt()
            val col = withAlpha(ramp[i % 2], (235 * alpha).roundToInt().coerceIn(0, 255))
            blendPixel(img, sx, sy, col)
            blendPixel(img, sx, sy - 1, withAlpha(ramp[1], (150 * alpha).roundToInt().coerceIn(0, 255)))
        }
    }

    private fun drawDiamond(img: TileImage, cx: Float, cy: Float, r: Float, color: Int, alpha: Float) {
        val ri = r.roundToInt().coerceAtLeast(1)
        val ix = cx.roundToInt()
        val iy = cy.roundToInt()
        val col = withAlpha(color, (230 * alpha).roundToInt().coerceIn(0, 255))
        for (dy in -ri..ri) for (dx in -ri..ri) {
            if (abs(dx) + abs(dy) <= ri) blendPixel(img, ix + dx, iy + dy, col)
        }
    }

    private fun blendPixel(img: TileImage, x: Int, y: Int, rgba: Int) {
        if (x in 0 until img.width && y in 0 until img.height) img.drawPixel(x, y, rgba)
    }

    private fun withAlpha(rgba: Int, a: Int): Int = (rgba and 0xFFFFFF00.toInt()) or (a and 0xFF)

    private fun blend(a: Int, b: Int, t: Float): Int {
        val ar = (a ushr 24) and 0xFF; val ag = (a ushr 16) and 0xFF; val ab = (a ushr 8) and 0xFF
        val br = (b ushr 24) and 0xFF; val bg = (b ushr 16) and 0xFF; val bb = (b ushr 8) and 0xFF
        return PaletteRamp.rgba(
            (ar + (br - ar) * t).roundToInt(),
            (ag + (bg - ag) * t).roundToInt(),
            (ab + (bb - ab) * t).roundToInt(),
            255
        )
    }
}
