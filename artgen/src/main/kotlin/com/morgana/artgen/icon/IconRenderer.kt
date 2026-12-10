package com.morgana.artgen.icon

import com.morgana.artgen.TileImage
import com.morgana.artgen.material.PaletteRamp
import com.morgana.artgen.material.RmxpFinish
import kotlin.math.abs
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt

/**
 * Deterministic 1x pixel-art icon and projectile renderer.
 * Draws onto a 32x32 canonical canvas and scales by nearest-neighbour if [size] != 32.
 */
object IconRenderer {
    private const val BASE = 32

    fun render(entry: IconEntry, size: Int = BASE, finish: IconFinish = IconFinish.RMXP): TileImage {
        val canvas = TileImage(BASE, BASE)
        val p = PaletteRamp.fromBaseColor(entry.primary, 5)
        val s = PaletteRamp.fromBaseColor(entry.secondary, 5)
        val a = PaletteRamp.fromBaseColor(entry.accent, 5)

        when (entry.kind) {
            IconKind.COIN -> drawCoin(canvas, p, s, a)
            IconKind.TWIN_DAGGERS -> drawTwinDaggers(canvas, p, s, a, entry.variant)
            IconKind.DAGGER -> drawDagger(canvas, p, s, a)
            IconKind.SWORD -> drawSword(canvas, p, s, a, wide = false)
            IconKind.GREATSWORD -> drawSword(canvas, p, s, a, wide = true)
            IconKind.AXE -> drawAxe(canvas, p, s, a, doubleBit = false)
            IconKind.HALBERD -> drawAxe(canvas, p, s, a, doubleBit = true)
            IconKind.STAFF -> drawStaff(canvas, p, s, a, crystal = entry.variant > 0)
            IconKind.SCEPTER -> drawScepter(canvas, p, s, a)
            IconKind.GRIMOIRE -> drawGrimoire(canvas, p, s, a)
            IconKind.CIRCLET -> drawCirclet(canvas, p, s, a)
            IconKind.HELM -> drawHelm(canvas, p, s, a)
            IconKind.JACKET -> drawArmor(canvas, p, s, a, style = 0)
            IconKind.HARNESS -> drawArmor(canvas, p, s, a, style = 1)
            IconKind.ROBE -> drawRobe(canvas, p, s, a)
            IconKind.MAIL -> drawArmor(canvas, p, s, a, style = 2)
            IconKind.PLATE -> drawArmor(canvas, p, s, a, style = 3)
            IconKind.BANGLE -> drawRing(canvas, p, s, a, thick = 3f)
            IconKind.BAND -> drawRing(canvas, p, s, a, thick = 2.2f)
            IconKind.CHARM -> drawCharm(canvas, p, s, a)
            IconKind.SEAL -> drawSeal(canvas, p, s, a)
            IconKind.LOCKET -> drawLocket(canvas, p, s, a)
            IconKind.VIAL -> drawBottle(canvas, p, s, a, tall = false)
            IconKind.CELL -> drawCell(canvas, p, s, a)
            IconKind.AMPOULE -> drawBottle(canvas, p, s, a, tall = true)
            IconKind.STIM -> drawStim(canvas, p, s, a)
            IconKind.SIGIL -> drawSigil(canvas, p, s, a)
            IconKind.DATA_CHIP -> drawDataChip(canvas, p, s, a)
            IconKind.SHARD -> drawShard(canvas, p, s, a)
            IconKind.CORE -> drawCore(canvas, p, s, a)
            IconKind.WIRE -> drawWire(canvas, p, s, a)
            IconKind.CIRCUIT -> drawCircuit(canvas, p, s, a)
            IconKind.MODULE -> drawModule(canvas, p, s, a)
            IconKind.RADAR -> drawRadar(canvas, p, s, a)
            IconKind.KEY -> drawKey(canvas, p, s, a)
            IconKind.LEDGER -> drawGrimoire(canvas, p, s, a)
            IconKind.TAG -> drawTag(canvas, p, s, a)
            IconKind.TREAT -> drawTreat(canvas, p, s, a)
            IconKind.ORB -> drawOrb(canvas, p, s, a)
        }

        val outlined = addDarkOutline(canvas)
        val finished = if (finish == IconFinish.RMXP) RmxpFinish.finishIcon(outlined) else outlined
        return if (size == BASE) finished else scaleNearest(finished, size, size)
    }

    // ---- primitives ----

    private fun px(img: TileImage, x: Int, y: Int, col: Int) {
        if (x in 1 until BASE - 1 && y in 1 until BASE - 1) img.setPixel(x, y, col)
    }

    private fun fillRect(img: TileImage, x0: Int, y0: Int, w: Int, h: Int, col: Int) {
        for (y in y0 until y0 + h) for (x in x0 until x0 + w) px(img, x, y, col)
    }

    private fun fillDisc(img: TileImage, cx: Float, cy: Float, r: Float, ramp: PaletteRamp) {
        for (y in 1 until BASE - 1) {
            for (x in 1 until BASE - 1) {
                val dx = x - cx
                val dy = y - cy
                val d = hypot(dx, dy)
                if (d <= r) {
                    val lit = (-dx - dy) / max(1f, r * 1.4f)
                    val tone = when {
                        lit > 0.35f -> ramp.colors[4]
                        lit > 0.05f -> ramp.colors[3]
                        lit > -0.25f -> ramp.colors[2]
                        else -> ramp.colors[1]
                    }
                    img.setPixel(x, y, tone)
                }
            }
        }
    }

    private fun drawLine(img: TileImage, x0: Int, y0: Int, x1: Int, y1: Int, col: Int, thickness: Int = 1) {
        val steps = max(abs(x1 - x0), abs(y1 - y0)).coerceAtLeast(1)
        for (i in 0..steps) {
            val t = i.toFloat() / steps
            val x = (x0 + (x1 - x0) * t).roundToInt()
            val y = (y0 + (y1 - y0) * t).roundToInt()
            for (oy in -(thickness - 1) / 2..thickness / 2) {
                for (ox in -(thickness - 1) / 2..thickness / 2) {
                    px(img, x + ox, y + oy, col)
                }
            }
        }
    }

    private fun addDarkOutline(src: TileImage): TileImage {
        val out = src.copy()
        val ink = PaletteRamp.rgba(18, 16, 26)
        for (y in 0 until BASE) {
            for (x in 0 until BASE) {
                if ((src.getPixel(x, y) and 0xFF) != 0) continue
                val n = (y > 0 && (src.getPixel(x, y - 1) and 0xFF) > 128)
                val s = (y < BASE - 1 && (src.getPixel(x, y + 1) and 0xFF) > 128)
                val w = (x > 0 && (src.getPixel(x - 1, y) and 0xFF) > 128)
                val e = (x < BASE - 1 && (src.getPixel(x + 1, y) and 0xFF) > 128)
                if (n || s || w || e) out.setPixel(x, y, ink)
            }
        }
        return out
    }

    private fun scaleNearest(src: TileImage, w: Int, h: Int): TileImage {
        val out = TileImage(w, h)
        for (y in 0 until h) {
            val sy = (y * src.height) / h
            for (x in 0 until w) {
                val sx = (x * src.width) / w
                out.setPixel(x, y, src.getPixel(sx, sy))
            }
        }
        return out
    }

    // ---- icon drawers ----

    private fun drawCoin(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp) {
        fillDisc(img, 15.5f, 15.5f, 10.5f, p)
        fillDisc(img, 15.5f, 15.5f, 7.2f, s)
        fillRect(img, 14, 11, 3, 10, a.colors[4])
        fillRect(img, 13, 12, 1, 2, a.colors[3])
    }

    private fun drawDagger(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp) {
        drawLine(img, 7, 24, 12, 19, s.colors[1], 2)
        drawLine(img, 10, 17, 15, 22, s.colors[3], 2)
        drawLine(img, 12, 19, 25, 6, p.colors[2], 3)
        drawLine(img, 13, 18, 25, 6, p.colors[4], 1)
        px(img, 24, 7, a.colors[4])
    }

    private fun drawTwinDaggers(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp, variant: Int) {
        drawLine(img, 5, 24, 9, 20, s.colors[1], 2)
        drawLine(img, 8, 21, 20, 9, p.colors[3], 2)
        drawLine(img, 9, 20, 20, 9, p.colors[4], 1)
        drawLine(img, 11, 25, 15, 21, s.colors[1], 2)
        drawLine(img, 14, 22, 26, 10, p.colors[2], 2)
        drawLine(img, 15, 21, 26, 10, a.colors[4], 1)
        if (variant > 0) {
            px(img, 20, 9, a.colors[4])
            px(img, 26, 10, a.colors[4])
        }
    }

    private fun drawSword(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp, wide: Boolean) {
        val w = if (wide) 4 else 2
        drawLine(img, 5, 26, 10, 21, s.colors[1], 2)
        drawLine(img, 8, 18, 14, 24, s.colors[3], 2)
        drawLine(img, 11, 20, 26, 5, p.colors[2], w)
        drawLine(img, 12, 19, 26, 5, p.colors[4], 1)
        px(img, 11, 21, a.colors[4])
    }

    private fun drawAxe(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp, doubleBit: Boolean) {
        drawLine(img, 6, 26, 24, 8, s.colors[2], 2)
        for (y in 6..15) for (x in 17..26) {
            if (hypot((x - 20).toFloat(), (y - 10).toFloat()) in 3.0..6.5 && x >= 19) {
                px(img, x, y, if (x > 23) p.colors[4] else p.colors[2])
            }
        }
        if (doubleBit) {
            for (y in 6..14) for (x in 13..20) {
                if (hypot((x - 18).toFloat(), (y - 10).toFloat()) in 2.5..5.5 && x <= 18) {
                    px(img, x, y, if (x < 15) p.colors[4] else p.colors[2])
                }
            }
        }
        px(img, 23, 9, a.colors[4])
    }

    private fun drawStaff(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp, crystal: Boolean) {
        drawLine(img, 6, 26, 21, 11, s.colors[2], 2)
        if (crystal) {
            fillRect(img, 20, 5, 6, 7, a.colors[3])
            px(img, 22, 4, a.colors[4])
            px(img, 23, 4, a.colors[4])
            px(img, 21, 6, a.colors[4])
        } else {
            fillDisc(img, 22.5f, 8.5f, 4.2f, a)
        }
        px(img, 19, 12, p.colors[3])
    }

    private fun drawScepter(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp) {
        drawLine(img, 7, 25, 19, 13, p.colors[2], 2)
        fillDisc(img, 21f, 10f, 5f, s)
        fillDisc(img, 21f, 10f, 2.5f, a)
    }

    private fun drawGrimoire(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp) {
        fillRect(img, 7, 5, 18, 22, p.colors[1])
        fillRect(img, 9, 6, 15, 20, p.colors[3])
        fillRect(img, 7, 5, 3, 22, s.colors[2])
        fillRect(img, 13, 11, 7, 7, a.colors[3])
        fillRect(img, 15, 13, 3, 3, a.colors[4])
    }

    private fun drawCirclet(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp) {
        for (x in 7..24) {
            val y = 17 + ((x - 15.5f) * (x - 15.5f) * 0.05f).roundToInt()
            px(img, x, y, p.colors[3])
            px(img, x, y + 1, s.colors[2])
        }
        fillRect(img, 14, 13, 4, 5, a.colors[4])
    }

    private fun drawHelm(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp) {
        fillDisc(img, 15.5f, 14.5f, 9f, p)
        fillRect(img, 10, 17, 12, 6, s.colors[1])
        fillRect(img, 14, 10, 4, 9, s.colors[3])
        px(img, 15, 12, a.colors[4])
    }

    private fun drawArmor(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp, style: Int) {
        fillRect(img, 8, 8, 16, 17, p.colors[2])
        fillRect(img, 9, 9, 14, 7, p.colors[3])
        fillRect(img, 5, 8, 4, 8, s.colors[2])
        fillRect(img, 23, 8, 4, 8, s.colors[2])
        fillRect(img, 13, 7, 6, 3, s.colors[1])
        if (style >= 2) {
            fillRect(img, 10, 12, 12, 2, p.colors[4])
            fillRect(img, 10, 18, 12, 2, s.colors[3])
        }
        fillRect(img, 14, 14, 4, 4, a.colors[4])
    }

    private fun drawRobe(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp) {
        fillRect(img, 10, 6, 12, 11, p.colors[3])
        fillRect(img, 8, 16, 16, 11, p.colors[2])
        fillRect(img, 6, 8, 4, 10, s.colors[2])
        fillRect(img, 22, 8, 4, 10, s.colors[2])
        fillRect(img, 14, 9, 4, 16, a.colors[3])
    }

    private fun drawRing(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp, thick: Float) {
        for (y in 4 until BASE - 4) {
            for (x in 4 until BASE - 4) {
                val d = hypot(x - 15.5f, y - 16f)
                if (d in (9f - thick)..(9f + thick)) {
                    px(img, x, y, if (y < 15) p.colors[4] else s.colors[2])
                }
            }
        }
        fillRect(img, 14, 6, 4, 4, a.colors[4])
    }

    private fun drawCharm(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp) {
        drawLine(img, 11, 6, 15, 11, s.colors[3], 1)
        drawLine(img, 20, 6, 16, 11, s.colors[3], 1)
        fillDisc(img, 15.5f, 18f, 6.5f, p)
        fillDisc(img, 15.5f, 18f, 3f, a)
    }

    private fun drawSeal(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp) {
        fillDisc(img, 15.5f, 15.5f, 10f, s)
        fillDisc(img, 15.5f, 15.5f, 7f, p)
        drawLine(img, 11, 15, 20, 15, a.colors[4], 2)
        drawLine(img, 15, 11, 15, 20, a.colors[4], 2)
    }

    private fun drawLocket(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp) {
        drawLine(img, 10, 5, 15, 11, s.colors[3], 1)
        drawLine(img, 21, 5, 16, 11, s.colors[3], 1)
        fillRect(img, 10, 11, 12, 14, p.colors[3])
        fillRect(img, 13, 14, 6, 8, a.colors[4])
    }

    private fun drawBottle(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp, tall: Boolean) {
        fillRect(img, 13, 5, 6, 3, s.colors[2])
        fillRect(img, 14, 8, 4, 4, s.colors[4])
        if (tall) {
            fillRect(img, 10, 12, 12, 14, p.colors[2])
            fillRect(img, 11, 16, 10, 9, p.colors[4])
            fillRect(img, 12, 14, 2, 10, a.colors[4])
        } else {
            fillDisc(img, 15.5f, 19.5f, 7.5f, p)
            fillDisc(img, 14f, 18f, 2.5f, a)
        }
    }

    private fun drawCell(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp) {
        fillRect(img, 10, 6, 12, 20, s.colors[2])
        fillRect(img, 12, 9, 8, 14, p.colors[3])
        fillRect(img, 13, 11, 6, 4, a.colors[4])
        fillRect(img, 13, 17, 6, 4, a.colors[3])
    }

    private fun drawStim(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp) {
        drawLine(img, 7, 25, 22, 10, s.colors[3], 3)
        drawLine(img, 11, 21, 18, 14, p.colors[4], 2)
        drawLine(img, 22, 10, 26, 6, a.colors[4], 1)
    }

    private fun drawSigil(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp) {
        fillDisc(img, 15.5f, 15.5f, 9.5f, s)
        drawLine(img, 15, 7, 23, 15, p.colors[4], 2)
        drawLine(img, 23, 15, 15, 23, p.colors[4], 2)
        drawLine(img, 15, 23, 7, 15, p.colors[4], 2)
        drawLine(img, 7, 15, 15, 7, p.colors[4], 2)
        fillRect(img, 14, 14, 3, 3, a.colors[4])
    }

    private fun drawDataChip(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp) {
        fillRect(img, 7, 8, 18, 16, s.colors[2])
        fillRect(img, 9, 10, 14, 12, p.colors[2])
        for (i in 0..3) {
            px(img, 10 + i * 3, 6, a.colors[3])
            px(img, 10 + i * 3, 25, a.colors[3])
        }
        fillRect(img, 12, 13, 8, 6, a.colors[4])
    }

    private fun drawShard(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp) {
        for (y in 5..26) {
            val halfW = (6f - abs(y - 15.5f) * 0.45f).roundToInt().coerceAtLeast(1)
            for (x in (15 - halfW)..(15 + halfW)) {
                px(img, x, y, if (x < 15) p.colors[4] else s.colors[2])
            }
        }
        px(img, 14, 12, a.colors[4])
        px(img, 14, 13, a.colors[4])
    }

    private fun drawCore(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp) {
        fillDisc(img, 15.5f, 15.5f, 9f, s)
        fillDisc(img, 15.5f, 15.5f, 5.5f, p)
        fillDisc(img, 14.5f, 14.5f, 2.8f, a)
    }

    private fun drawWire(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp) {
        drawLine(img, 7, 22, 12, 10, p.colors[3], 2)
        drawLine(img, 12, 10, 19, 21, s.colors[3], 2)
        drawLine(img, 19, 21, 24, 9, p.colors[3], 2)
        fillRect(img, 5, 21, 4, 4, a.colors[4])
        fillRect(img, 23, 7, 4, 4, a.colors[4])
    }

    private fun drawCircuit(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp) {
        fillRect(img, 7, 7, 18, 18, s.colors[1])
        drawLine(img, 9, 11, 21, 11, p.colors[3], 1)
        drawLine(img, 15, 11, 15, 21, p.colors[3], 1)
        fillRect(img, 13, 13, 5, 5, a.colors[4])
    }

    private fun drawModule(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp) {
        fillRect(img, 8, 7, 16, 18, s.colors[2])
        fillRect(img, 10, 9, 12, 14, p.colors[3])
        fillRect(img, 12, 12, 8, 4, a.colors[4])
        fillRect(img, 12, 18, 8, 3, a.colors[3])
    }

    private fun drawRadar(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp) {
        fillDisc(img, 15.5f, 15.5f, 10f, s)
        drawLine(img, 15, 6, 15, 25, p.colors[2], 1)
        drawLine(img, 6, 15, 25, 15, p.colors[2], 1)
        drawLine(img, 15, 15, 22, 9, a.colors[4], 2)
        px(img, 20, 19, a.colors[4])
    }

    private fun drawKey(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp) {
        fillDisc(img, 10.5f, 11.5f, 5f, p)
        fillDisc(img, 10.5f, 11.5f, 2f, s)
        drawLine(img, 14, 15, 24, 25, p.colors[3], 2)
        drawLine(img, 20, 21, 23, 18, a.colors[4], 2)
        drawLine(img, 22, 23, 25, 20, a.colors[4], 2)
    }

    private fun drawTag(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp) {
        fillRect(img, 9, 7, 14, 18, p.colors[3])
        fillRect(img, 14, 9, 4, 3, s.colors[1])
        fillRect(img, 11, 14, 10, 6, a.colors[4])
    }

    private fun drawTreat(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp) {
        fillDisc(img, 15.5f, 16f, 8.5f, p)
        fillRect(img, 11, 13, 10, 4, a.colors[4])
        px(img, 13, 11, s.colors[4])
        px(img, 18, 12, s.colors[4])
    }

    private fun drawOrb(img: TileImage, p: PaletteRamp, s: PaletteRamp, a: PaletteRamp) {
        fillDisc(img, 15.5f, 15.5f, 9.5f, s)
        fillDisc(img, 14.5f, 14.5f, 6.5f, p)
        fillDisc(img, 13f, 13f, 3.2f, a)
    }
}
