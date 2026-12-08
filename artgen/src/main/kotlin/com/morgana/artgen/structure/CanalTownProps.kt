package com.morgana.artgen.structure

import com.morgana.artgen.TileImage
import com.morgana.artgen.material.PaletteRamp
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.sin

/**
 * Canal-town architectural props: monumental rune portal arch and dusk Mediterranean townhouses.
 */
internal object CanalTownProps {
    fun drawRunePortalArch(
        img: TileImage,
        w: Int,
        h: Int,
        stone: PaletteRamp,
        data: PaletteRamp
    ) {
        val outline = PaletteRamp.rgba(16, 18, 26)
        val glow = PaletteRamp.rgba(0x42, 0xF0, 0xEA)
        val glowBright = PaletteRamp.rgba(0xA8, 0xFF, 0xFA)
        fun rect(x0: Int, y0: Int, x1: Int, y1: Int, c: Int) {
            for (y in y0.coerceAtLeast(0)..y1.coerceAtMost(h - 1)) {
                for (x in x0.coerceAtLeast(0)..x1.coerceAtMost(w - 1)) img.setPixel(x, y, c)
            }
        }
        val pL0 = 18; val pL1 = 44
        val pR0 = w - 45; val pR1 = w - 19
        val stoneLight = stone.sample(0.75f)
        for ((x0, x1) in listOf(pL0 to pL1, pR0 to pR1)) {
            rect(x0 - 4, h - 14, x1 + 4, h - 3, outline)
            rect(x0 - 3, h - 13, x1 + 3, h - 4, stone.shadow)
            rect(x0 - 3, h - 13, x1 + 3, h - 11, stoneLight)
            rect(x0, 32, x1, h - 12, outline)
            rect(x0 + 1, 33, x1 - 1, h - 13, stone.mid)
            rect(x0 + 1, 33, x0 + 6, h - 13, stoneLight)
            rect(x1 - 5, 33, x1 - 1, h - 13, stone.shadow)
            val mx = (x0 + x1) / 2
            rect(mx - 1, 44, mx + 1, h - 22, data.shadow)
            rect(mx, 46, mx, h - 24, glow)
            rect(x0 - 2, 30, x1 + 2, 35, stone.highlight)
        }
        val cx = w * 0.5f
        val cy = h * 0.41f
        val outerR = 49f
        val innerR = 35f
        for (y in (cy - outerR - 2).toInt().coerceAtLeast(0)..(cy + outerR + 2).toInt().coerceAtMost(h - 1)) {
            for (x in (cx - outerR - 2).toInt().coerceAtLeast(0)..(cx + outerR + 2).toInt().coerceAtMost(w - 1)) {
                val dx = x + 0.5f - cx
                val dy = y + 0.5f - cy
                val d = hypot(dx, dy)
                if (dy > 26f && abs(dx) < 34f) continue
                if (d in (innerR - 1.5f)..(outerR + 1.5f)) {
                    val isEdge = d < innerR + 0.8f || d > outerR - 0.8f
                    val lightFactor = (-0.5f * (dx / outerR) - 0.6f * (dy / outerR))
                    val col = when {
                        isEdge -> outline
                        lightFactor > 0.35f -> stone.highlight
                        lightFactor > 0.0f -> stoneLight
                        lightFactor > -0.35f -> stone.mid
                        else -> stone.shadow
                    }
                    img.setPixel(x, y, col)
                }
            }
        }
        val panels = 9
        val midR = (outerR + innerR) * 0.5f
        for (i in 0 until panels) {
            val ang = -Math.PI + (i + 0.5) * (Math.PI * 1.15 / panels) - 0.12
            val px = (cx + cos(ang) * midR).toInt()
            val py = (cy + sin(ang) * midR).toInt()
            rect(px - 3, py - 2, px + 3, py + 2, data.shadow)
            rect(px - 2, py - 1, px + 2, py + 1, glow)
            img.setPixel(px, py, glowBright)
        }
        rect((cx - 7).toInt(), (cy - outerR - 4).toInt(), (cx + 7).toInt(), (cy - outerR + 5).toInt(), outline)
        rect((cx - 6).toInt(), (cy - outerR - 3).toInt(), (cx + 6).toInt(), (cy - outerR + 4).toInt(), stoneLight)
        rect((cx - 2).toInt(), (cy - outerR - 1).toInt(), (cx + 2).toInt(), (cy - outerR + 2).toInt(), glow)
    }

    fun drawCanalTownhouse(
        img: TileImage,
        w: Int,
        h: Int,
        wall: PaletteRamp,
        roof: PaletteRamp
    ) {
        val outline = PaletteRamp.rgba(18, 16, 24)
        val trim = PaletteRamp.rgba(72, 54, 42)
        val winGlow = PaletteRamp.rgba(255, 212, 118)
        val winWarm = PaletteRamp.rgba(232, 164, 72)
        val wallLight = wall.sample(0.75f)
        val roofLight = roof.sample(0.75f)
        val roofDeep = roof.sample(0.15f)
        fun rect(x0: Int, y0: Int, x1: Int, y1: Int, c: Int) {
            for (y in y0.coerceAtLeast(0)..y1.coerceAtMost(h - 1)) {
                for (x in x0.coerceAtLeast(0)..x1.coerceAtMost(w - 1)) img.setPixel(x, y, c)
            }
        }
        val x0 = 6; val x1 = w - 7
        val roofBot = 52
        val midFloorY = 104
        for (y in 8..roofBot) {
            val t = (y - 8).toFloat() / (roofBot - 8)
            val rx0 = (x0 - 3 + (1f - t) * 18f).toInt()
            val rx1 = (x1 + 3 - (1f - t) * 18f).toInt()
            for (x in rx0..rx1) {
                val isBorder = y == 8 || y == roofBot || x == rx0 || x == rx1
                val shingle = ((y - 8) % 6 == 0) || (((x + (y / 6) * 4) % 8 == 0) && (y % 6 < 4))
                val c = when {
                    isBorder -> outline
                    y > roofBot - 3 -> roofDeep
                    x < (rx0 + rx1) / 2 -> if (shingle) roof.mid else roofLight
                    else -> if (shingle) roof.shadow else roof.mid
                }
                img.setPixel(x, y, c)
            }
        }
        rect(x0, roofBot, x1, h - 3, outline)
        rect(x0 + 1, roofBot + 1, x1 - 1, midFloorY, wallLight)
        rect(x0 + 1, midFloorY + 1, x1 - 1, h - 4, wall.mid)
        rect(x1 - 7, roofBot + 1, x1 - 1, h - 4, wall.shadow)
        for (y in (midFloorY + 8) until (h - 4) step 8) {
            rect(x0 + 1, y, x1 - 1, y, wall.shadow)
        }
        rect(x0 - 1, midFloorY - 2, x1 + 1, midFloorY + 2, outline)
        rect(x0, midFloorY - 1, x1, midFloorY + 1, wall.highlight)
        rect(x0, h - 10, x1, h - 4, wall.shadow)
        for (wx in listOf(x0 + 18, x1 - 34)) {
            rect(wx, roofBot + 14, wx + 16, roofBot + 36, outline)
            rect(wx + 1, roofBot + 15, wx + 15, roofBot + 35, trim)
            rect(wx + 3, roofBot + 17, wx + 13, roofBot + 33, winGlow)
            rect(wx + 8, roofBot + 17, wx + 8, roofBot + 33, trim)
            rect(wx + 3, roofBot + 25, wx + 13, roofBot + 25, trim)
            rect(wx - 1, roofBot + 36, wx + 17, roofBot + 38, wall.highlight)
        }
        rect(x0 + 14, midFloorY - 11, x1 - 14, midFloorY - 2, outline)
        rect(x0 + 15, midFloorY - 10, x1 - 15, midFloorY - 8, wall.highlight)
        for (bx in (x0 + 18) until (x1 - 16) step 6) {
            rect(bx, midFloorY - 8, bx + 1, midFloorY - 3, trim)
        }
        val dx0 = w / 2 - 12; val dx1 = w / 2 + 12
        rect(dx0, h - 38, dx1, h - 4, outline)
        rect(dx0 + 2, h - 36, dx1 - 2, h - 4, trim)
        rect(dx0 + 4, h - 34, dx1 - 4, h - 6, PaletteRamp.rgba(34, 24, 22))
        rect(dx0 - 4, h - 44, dx1 + 4, h - 37, outline)
        for (ax in (dx0 - 3)..(dx1 + 3)) {
            val stripe = ((ax - dx0) / 5) % 2 == 0
            rect(ax, h - 43, ax, h - 38, if (stripe) roofLight else wall.highlight)
        }
        val swx = x1 - 30
        rect(swx, h - 36, swx + 16, h - 18, outline)
        rect(swx + 2, h - 34, swx + 14, h - 20, winWarm)
        rect(swx + 8, h - 34, swx + 8, h - 20, trim)
    }
}
