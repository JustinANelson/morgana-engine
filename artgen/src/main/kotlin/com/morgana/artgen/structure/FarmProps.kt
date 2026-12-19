package com.morgana.artgen.structure

import com.morgana.artgen.TileImage
import com.morgana.artgen.material.PaletteRamp
import com.morgana.artgen.material.SpriteFinish
import com.morgana.artgen.material.TileNoise
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.roundToInt
import kotlin.math.sin

/**
 * Multi-tile rural and farm buildings in the calm, smooth top-down style of [HouseProps]:
 * scalloped shingle or thatch roofs, cream plaster / red barn boards, stone foundations, lit windows,
 * timber framing, spinning windmill sails, stone bakery oven, fenced livestock pen, and lake pier.
 *
 * Every prop is drawn at 32 px per tile and scaled by nearest neighbour if the target tile size differs.
 * Placement rule: bottom row of tiles is the footprint; rows above are fringe. Deterministic for a seed.
 */
object FarmProps {
    private fun hex(s: String): Int {
        val v = s.removePrefix("#").toInt(16)
        return PaletteRamp.rgba((v shr 16) and 255, (v shr 8) and 255, v and 255)
    }

    private fun ramp(vararg h: String) = PaletteRamp(IntArray(h.size) { hex(h[it]) })
    private fun tone(r: PaletteRamp, i: Int): Int = r.colors[i.coerceIn(0, r.colors.lastIndex)]

    private val roofRed = ramp("#4f1a1a", "#7e2a26", "#a83c30", "#cc5a46", "#e88a68")
    private val roofGreen = ramp("#1b3f34", "#2b5e4c", "#3d7e66", "#5a9e84", "#86c0a4")
    private val roofThatch = ramp("#5e3f18", "#85612a", "#b0863a", "#d4aa50", "#eecf78")
    private val roofSlate = ramp("#232d46", "#374a72", "#4e6694", "#6c86b4", "#98b0d6")

    private val barnRed = ramp("#4c1816", "#7a2620", "#a6362c", "#c84a3c", "#e2725c")
    private val plaster = ramp("#6a5842", "#a39076", "#cdbd9c", "#e4d6b8", "#f6edd2")
    private val stone = ramp("#34373f", "#575c68", "#7a808c", "#9ea5b0", "#c2c9d2")
    private val brick = ramp("#4d251d", "#7b392b", "#a4503a", "#c66c4e", "#e09270")
    private val timber = ramp("#2a1a10", "#46301e", "#664a30", "#866244", "#a47c58")
    private val woodLight = ramp("#4a3320", "#765336", "#9c744c", "#be9466", "#dbb688")
    private val siloMetal = ramp("#3e4854", "#667484", "#8e9ead", "#b4c2d0", "#dce4ec")
    private val sailCream = ramp("#7a6850", "#b29e80", "#dcd0b8", "#efe6d4", "#fbf6ea")
    private val glassGlow = ramp("#7a4a1c", "#c88a2c", "#f0b84a", "#ffd878", "#fff2b8")
    private val fireGlow = ramp("#7a2210", "#c84a18", "#f08222", "#ffc046", "#fff2a8")
    private val hayRamp = ramp("#6e4e18", "#9e7426", "#c89c3c", "#e2be58", "#f4dc80")
    private val waterTrough = ramp("#1d405c", "#2d6086", "#4484b0", "#6caad0", "#a4d4ee")
    private val shadowColor = PaletteRamp.rgba(30, 28, 48, 88)

    private class Cv(val img: TileImage, val seed: Long) {
        fun px(x: Int, y: Int, c: Int) {
            if (x in 0 until img.width && y in 0 until img.height) img.setPixel(x, y, c)
        }

        fun rect(x0: Int, y0: Int, x1: Int, y1: Int, c: Int) {
            for (y in y0..y1) for (x in x0..x1) px(x, y, c)
        }

        fun blend(x: Int, y: Int, c: Int) {
            if (x in 0 until img.width && y in 0 until img.height) img.drawPixel(x, y, c)
        }

        fun ellipse(cx: Float, cy: Float, rx: Float, ry: Float, c: Int, blendAlpha: Boolean = false) {
            for (y in (cy - ry).toInt()..(cy + ry).toInt()) {
                for (x in (cx - rx).toInt()..(cx + rx).toInt()) {
                    val d = hypot((x - cx) / rx, (y - cy) / ry)
                    if (d <= 1f) {
                        if (blendAlpha) blend(x, y, c) else px(x, y, c)
                    }
                }
            }
        }

        fun line(x0: Int, y0: Int, x1: Int, y1: Int, thickness: Int, c: Int) {
            val steps = maxOf(abs(x1 - x0), abs(y1 - y0)).coerceAtLeast(1)
            val half = thickness / 2
            for (i in 0..steps) {
                val x = (x0 + (x1 - x0) * i.toFloat() / steps).roundToInt()
                val y = (y0 + (y1 - y0) * i.toFloat() / steps).roundToInt()
                rect(x - half, y - half, x + half, y + half, c)
            }
        }

        fun hash(x: Int, y: Int, salt: Long = 0L): Float = TileNoise.hash(x, y, seed + salt)
    }

    private fun drawScaled(dst: TileImage, dstW: Int, dstH: Int, src: TileImage) {
        val finished = SpriteFinish.finish(src, outline = true)
        for (y in 0 until dstH) {
            val sy = (y * finished.height) / dstH
            for (x in 0 until dstW) {
                val sx = (x * finished.width) / dstW
                val p = finished.getPixel(sx, sy)
                if ((p and 0xFF) > 0) dst.drawPixel(x, y, p)
            }
        }
    }

    private fun drawGroundShadow(c: Cv, x0: Int, x1: Int, yBase: Int, ry: Float = 6f) {
        c.ellipse((x0 + x1) * 0.5f, yBase.toFloat(), (x1 - x0) * 0.52f, ry, shadowColor, blendAlpha = true)
    }

    private fun drawShingleRoof(c: Cv, x0: Int, x1: Int, eaveY: Int, roofH: Int, rp: PaletteRamp) {
        val ridgeY = eaveY - roofH
        val over = 6
        val inset = ((x1 - x0) * 0.14f).toInt()
        for (y in ridgeY..eaveY) {
            val tY = (eaveY - y).toFloat() / roofH.coerceAtLeast(1)
            val xl = ((x0 - over) + (inset + over) * tY).toInt()
            val xr = ((x1 + over) - (inset + over) * tY).toInt()
            val row = (eaveY - y) / 6
            val ly = (eaveY - y) % 6
            for (x in xl..xr) {
                val tX = (x - xl).toFloat() / (xr - xl).coerceAtLeast(1)
                val off = if (row % 2 == 0) 0 else 4
                val lx = (x - xl + off) % 8
                val sIdx = (x - xl + off) / 8
                val j = c.hash(row, sIdx, 11L)
                var ti = if (tX < 0.55f) 3 else 2
                if (j > 0.86f && tX < 0.6f) ti++ else if (j < 0.12f) ti--
                if (ly == 0 || lx == 0) ti--
                if (y <= ridgeY + 2) ti = if (tX < 0.5f) 4 else 3
                if (y == eaveY) ti = 0
                c.px(x, y, tone(rp, ti))
            }
        }
        // Ridge beam cap
        c.rect(x0 + inset - 1, ridgeY - 1, x1 - inset + 1, ridgeY + 2, tone(rp, 4))
        c.rect(x0 + inset - 1, ridgeY + 2, x1 - inset + 1, ridgeY + 3, tone(rp, 1))
    }

    private fun drawWindow(c: Cv, x: Int, y: Int, w: Int, h: Int, shutter: PaletteRamp = roofGreen) {
        c.rect(x - 3, y, x - 1, y + h - 1, tone(shutter, 2))
        c.rect(x + w, y, x + w + 2, y + h - 1, tone(shutter, 1))
        c.rect(x - 1, y - 1, x + w, y + h, tone(timber, 1))
        for (wy in y until y + h) {
            for (wx in x until x + w) {
                val ti = if (wy < y + h / 2 && wx < x + w / 2) 4 else if (wy < y + h - 2) 3 else 2
                c.px(wx, wy, tone(glassGlow, ti))
            }
        }
        // Mullion cross
        c.rect(x + w / 2, y, x + w / 2, y + h - 1, tone(timber, 1))
        c.rect(x, y + h / 2, x + w - 1, y + h / 2, tone(timber, 1))
        // Sill
        c.rect(x - 2, y + h, x + w + 1, y + h + 2, tone(stone, 3))
    }

    private fun drawDoor(c: Cv, x: Int, y: Int, w: Int, h: Int, doubleDoor: Boolean = false) {
        c.rect(x - 2, y - 2, x + w + 1, y + h, tone(timber, 1))
        for (dy in y until y + h) {
            for (dx in x until x + w) {
                val seam = if (doubleDoor && dx == x + w / 2) true else (dx - x) % 4 == 0
                c.px(dx, dy, tone(woodLight, if (seam) 0 else if (dx < x + w / 2) 2 else 1))
            }
        }
        // Cross braces or handle
        if (doubleDoor) {
            c.rect(x + 1, y + 1, x + w - 2, y + 2, tone(sailCream, 3))
            c.rect(x + 1, y + h - 3, x + w - 2, y + h - 2, tone(sailCream, 2))
            c.line(x + 2, y + 3, x + w / 2 - 2, y + h - 4, 2, tone(sailCream, 3))
            c.line(x + w - 3, y + 3, x + w / 2 + 2, y + h - 4, 2, tone(sailCream, 3))
        } else {
            c.rect(x + w - 4, y + h / 2, x + w - 3, y + h / 2 + 1, tone(glassGlow, 3))
        }
    }

    private fun drawChimney(c: Cv, x: Int, yTop: Int, yBot: Int) {
        c.rect(x, yTop, x + 10, yBot, tone(brick, 2))
        c.rect(x + 7, yTop, x + 10, yBot, tone(brick, 1))
        c.rect(x - 1, yTop - 2, x + 11, yTop + 1, tone(stone, 3))
        c.rect(x + 1, yTop - 3, x + 9, yTop - 2, tone(stone, 0))
    }

    /** 4x3 (128x96) cozy starter farmhouse with thatch/green roof, stone hearth chimney, porch & flowerbox. */
    fun farmhouseSmall(dst: TileImage, dstW: Int, dstH: Int, seed: Long) {
        val src = TileImage(128, 96)
        val c = Cv(src, seed)
        drawGroundShadow(c, 12, 116, 89, 6f)
        drawChimney(c, 92, 6, 36)
        // Walls
        c.rect(16, 44, 111, 86, tone(plaster, 2))
        c.rect(16, 44, 72, 86, tone(plaster, 3))
        // Timber frame
        c.rect(16, 44, 19, 86, tone(timber, 1))
        c.rect(108, 44, 111, 86, tone(timber, 1))
        c.rect(16, 44, 111, 47, tone(timber, 1))
        // Stone foundation
        c.rect(15, 80, 112, 87, tone(stone, 2))
        for (sx in 18..108 step 12) c.rect(sx, 80, sx + 1, 87, tone(stone, 1))
        drawShingleRoof(c, 14, 113, 46, 30, roofGreen)
        drawDoor(c, 56, 62, 16, 25)
        drawWindow(c, 26, 57, 14, 13, roofGreen)
        drawWindow(c, 86, 57, 14, 13, roofGreen)
        // Small porch step
        c.rect(52, 87, 75, 91, tone(woodLight, 2))
        c.rect(52, 91, 75, 92, tone(woodLight, 0))
        // Flower box under left window
        c.rect(24, 71, 42, 74, tone(woodLight, 1))
        c.px(27, 70, tone(roofRed, 3)); c.px(32, 69, tone(glassGlow, 3)); c.px(38, 70, tone(roofRed, 4))
        drawScaled(dst, dstW, dstH, src)
    }

    /** 5x4 (160x128) upgraded two-storey farmhouse with wrap porch, dormer windows & warm red shingle roof. */
    fun farmhouseLarge(dst: TileImage, dstW: Int, dstH: Int, seed: Long) {
        val src = TileImage(160, 128)
        val c = Cv(src, seed)
        drawGroundShadow(c, 10, 150, 120, 7f)
        drawChimney(c, 122, 6, 44)
        // Main body
        c.rect(14, 52, 145, 116, tone(plaster, 2))
        c.rect(14, 52, 92, 116, tone(plaster, 3))
        // Timber beams
        for (bx in listOf(14, 52, 104, 142)) c.rect(bx, 52, bx + 3, 116, tone(timber, 1))
        c.rect(14, 78, 145, 81, tone(timber, 1))
        // Stone base
        c.rect(13, 108, 146, 117, tone(stone, 2))
        for (sx in 16..140 step 14) c.rect(sx, 108, sx + 1, 117, tone(stone, 0))
        // Porch roof overhang & posts
        drawShingleRoof(c, 12, 147, 54, 34, roofRed)
        // Twin dormers
        for (dx in listOf(42, 106)) {
            c.rect(dx - 8, 28, dx + 12, 46, tone(plaster, 3))
            drawShingleRoof(c, dx - 10, dx + 14, 30, 12, roofRed)
            drawWindow(c, dx - 2, 33, 8, 9, roofSlate)
        }
        // Upper windows
        drawWindow(c, 26, 60, 16, 13, roofSlate)
        drawWindow(c, 71, 60, 16, 13, roofSlate)
        drawWindow(c, 116, 60, 16, 13, roofSlate)
        // Lower porch awning
        c.rect(12, 84, 147, 90, tone(woodLight, 2))
        c.rect(12, 90, 147, 92, tone(woodLight, 0))
        for (px in listOf(18, 56, 100, 138)) c.rect(px, 92, px + 3, 118, tone(woodLight, 2))
        // Deck + stairs
        c.rect(14, 115, 145, 120, tone(woodLight, 3))
        c.rect(68, 119, 91, 124, tone(woodLight, 2))
        // Door and lower windows
        drawDoor(c, 71, 93, 17, 23)
        drawWindow(c, 30, 94, 16, 12, roofSlate)
        drawWindow(c, 114, 94, 16, 12, roofSlate)
        drawScaled(dst, dstW, dstH, src)
    }

    /** 5x4 (160x128) classic red timber barn with gambrel roof, hayloft window & white X-braced double doors. */
    fun barn(dst: TileImage, dstW: Int, dstH: Int, seed: Long) {
        val src = TileImage(160, 128)
        val c = Cv(src, seed)
        drawGroundShadow(c, 10, 150, 120, 7f)
        // Vertical red barn siding
        for (y in 48..116) {
            for (x in 16..143) {
                val plank = (x - 16) % 7 == 0
                val ti = if (plank) 1 else if (x < 92) 3 else 2
                c.px(x, y, tone(barnRed, ti))
            }
        }
        // White corner trim
        c.rect(15, 48, 18, 116, tone(sailCream, 3))
        c.rect(141, 48, 144, 116, tone(sailCream, 2))
        // Stone base
        c.rect(14, 111, 145, 118, tone(stone, 2))
        // Gambrel roof (two slopes)
        for (y in 10..50) {
            val t = (50 - y) / 40f
            val inset = if (t < 0.55f) (t * 28f).toInt() else (15f + (t - 0.55f) * 84f).toInt()
            val xl = (8 + inset).coerceAtMost(75)
            val xr = (151 - inset).coerceAtLeast(85)
            for (x in xl..xr) {
                val sideLit = x < 80
                val rib = (y % 5 == 0)
                val ti = when {
                    x == xl || x == xr || y == 50 -> 0
                    rib -> if (sideLit) 2 else 1
                    else -> if (sideLit) 3 else 2
                }
                c.px(x, y, tone(roofSlate, ti))
            }
        }
        // Roof cupola
        c.rect(68, 4, 91, 14, tone(barnRed, 3))
        c.rect(65, 2, 94, 5, tone(roofSlate, 3))
        // Hayloft window
        c.rect(68, 54, 91, 70, tone(sailCream, 3))
        c.rect(71, 57, 88, 67, tone(timber, 0))
        c.rect(71, 61, 88, 67, tone(hayRamp, 2))
        // Large double barn doors
        drawDoor(c, 58, 78, 44, 39, doubleDoor = true)
        drawScaled(dst, dstW, dstH, src)
    }

    /** 2x4 (64x128) cylindrical galvanized grain silo with domed cap and horizontal hoop bands. */
    fun silo(dst: TileImage, dstW: Int, dstH: Int, seed: Long) {
        val src = TileImage(64, 128)
        val c = Cv(src, seed)
        drawGroundShadow(c, 10, 56, 120, 6f)
        // Cylinder body
        for (y in 32..118) {
            for (x in 12..51) {
                val u = (x - 12) / 39f
                val ti = when {
                    u < 0.22f -> 2
                    u < 0.45f -> 4
                    u < 0.72f -> 3
                    u < 0.88f -> 1
                    else -> 0
                }
                val band = (y - 32) % 14 in 0..1
                c.px(x, y, tone(siloMetal, if (band) ti - 1 else ti))
            }
        }
        // Stone plinth
        c.rect(10, 114, 53, 120, tone(stone, 2))
        // Domed metal roof
        for (y in 8..33) {
            val dy = (33 - y) / 25f
            val rx = (21f * sin(Math.acos(dy.toDouble()).toFloat())).toInt().coerceAtLeast(1)
            for (x in 32 - rx..32 + rx) {
                val u = (x - (32 - rx)).toFloat() / (rx * 2).coerceAtLeast(1)
                val ti = if (u < 0.42f) 4 else if (u < 0.75f) 3 else 1
                c.px(x, y, tone(roofRed, ti))
            }
        }
        // Access chute door + ladder rungs
        c.rect(28, 86, 36, 113, tone(timber, 1))
        for (ly in 38..112 step 6) c.rect(42, ly, 47, ly + 1, tone(stone, 4))
        c.rect(41, 36, 42, 113, tone(stone, 3))
        c.rect(47, 36, 48, 113, tone(stone, 2))
        drawScaled(dst, dstW, dstH, src)
    }

    /** 3x5 (96x160) stone-and-timber windmill; `sailPhase` (0..3) rotates the 4 wooden canvas sails. */
    fun windmill(dst: TileImage, dstW: Int, dstH: Int, seed: Long, sailPhase: Int = 0) {
        val src = TileImage(96, 160)
        val c = Cv(src, seed)
        drawGroundShadow(c, 16, 80, 151, 6f)
        // Tapering tower
        for (y in 44..150) {
            val t = (y - 44) / 106f
            val halfW = (18 + t * 14).toInt()
            for (x in 48 - halfW..48 + halfW) {
                val u = (x - (48 - halfW)).toFloat() / (halfW * 2).coerceAtLeast(1)
                val ti = when {
                    y > 122 -> if (u < 0.5f) 3 else 2 // stone base
                    u < 0.5f -> 3
                    else -> 2
                }
                val ramp = if (y > 122) stone else plaster
                c.px(x, y, tone(ramp, ti))
            }
        }
        // Conical wood cap
        for (y in 20..48) {
            val t = (y - 20) / 28f
            val halfW = (3 + t * 21).toInt()
            for (x in 48 - halfW..48 + halfW) {
                val u = (x - (48 - halfW)).toFloat() / (halfW * 2).coerceAtLeast(1)
                c.px(x, y, tone(roofGreen, if (u < 0.5f) 3 else 1))
            }
        }
        drawDoor(c, 40, 128, 16, 22)
        drawWindow(c, 43, 86, 10, 10, roofGreen)

        // Four spinning sails centered on hub (48, 48)
        val hubX = 48f
        val hubY = 48f
        val baseAngle = (sailPhase % 4) * (Math.PI / 8.0) + Math.PI / 4.0
        for (arm in 0 until 4) {
            val ang = baseAngle + arm * (Math.PI / 2.0)
            val dx = cos(ang).toFloat()
            val dy = sin(ang).toFloat()
            val px = -dy
            val py = dx
            // Spar
            c.line(hubX.toInt(), hubY.toInt(), (hubX + dx * 42f).toInt(), (hubY + dy * 42f).toInt(), 3, tone(timber, 2))
            // Canvas lattice blade
            for (s in 12..40) {
                val bx = hubX + dx * s
                val by = hubY + dy * s
                for (w in 2..11) {
                    val sx = (bx + px * w).roundToInt()
                    val sy = (by + py * w).roundToInt()
                    val grid = (s % 6 == 0) || w == 11
                    c.px(sx, sy, if (grid) tone(timber, 2) else tone(sailCream, if (w < 7) 4 else 3))
                }
            }
        }
        c.ellipse(hubX, hubY, 5f, 5f, tone(timber, 1))
        c.ellipse(hubX - 1f, hubY - 1f, 2f, 2f, tone(glassGlow, 3))
        drawScaled(dst, dstW, dstH, src)
    }

    /** 2x2 (64x64) domed outdoor brick bakery oven with glowing firebox and firewood shelf. */
    fun bakeryOven(dst: TileImage, dstW: Int, dstH: Int, seed: Long) {
        val src = TileImage(64, 64)
        val c = Cv(src, seed)
        drawGroundShadow(c, 8, 56, 58, 5f)
        // Chimney pipe
        drawChimney(c, 36, 4, 24)
        // Stone hearth base with firewood cubby
        c.rect(10, 36, 53, 58, tone(stone, 2))
        c.rect(10, 36, 36, 58, tone(stone, 3))
        c.rect(18, 44, 45, 55, tone(stone, 0))
        // Stacked logs
        for (lx in 21..41 step 5) c.ellipse(lx.toFloat(), 52f, 2.5f, 2.2f, tone(woodLight, 2))
        // Brick dome
        c.ellipse(31f, 34f, 22f, 16f, tone(brick, 2))
        c.ellipse(27f, 30f, 15f, 10f, tone(brick, 3))
        c.rect(10, 34, 52, 38, tone(stone, 3))
        // Glowing arched mouth
        c.ellipse(31f, 34f, 9f, 7f, tone(stone, 0))
        c.ellipse(31f, 35f, 6f, 4.5f, tone(fireGlow, 3))
        c.ellipse(30f, 36f, 3.5f, 2.2f, tone(fireGlow, 4))
        drawScaled(dst, dstW, dstH, src)
    }

    /** 4x3 (128x96) fenced wooden livestock pen with open hay bales, water trough, and feeding shelter. */
    fun livestockPen(dst: TileImage, dstW: Int, dstH: Int, seed: Long) {
        val src = TileImage(128, 96)
        val c = Cv(src, seed)
        // Subtle packed earth pad inside pen
        c.ellipse(64f, 54f, 54f, 30f, PaletteRamp.rgba(148, 118, 78, 190))
        // Back fence rail
        c.rect(12, 22, 116, 25, tone(woodLight, 2))
        c.rect(12, 30, 116, 33, tone(woodLight, 1))
        for (px in 12..116 step 20) c.rect(px, 16, px + 4, 38, tone(woodLight, 3))
        // Side rails
        for (sx in listOf(12, 113)) {
            c.rect(sx, 22, sx + 3, 82, tone(woodLight, 2))
            for (py in 32..80 step 20) c.rect(sx - 1, py, sx + 4, py + 5, tone(woodLight, 3))
        }
        // Small hay pile
        c.ellipse(36f, 44f, 15f, 9f, tone(hayRamp, 2))
        c.ellipse(34f, 41f, 11f, 6f, tone(hayRamp, 3))
        // Water trough
        c.rect(72, 38, 102, 50, tone(woodLight, 1))
        c.rect(75, 41, 99, 47, tone(waterTrough, 3))
        c.rect(77, 42, 91, 44, tone(waterTrough, 4))
        // Front fence with gate opening in center
        c.rect(12, 72, 46, 75, tone(woodLight, 2))
        c.rect(12, 80, 46, 83, tone(woodLight, 1))
        c.rect(82, 72, 116, 75, tone(woodLight, 2))
        c.rect(82, 80, 116, 83, tone(woodLight, 1))
        for (px in listOf(12, 29, 44, 82, 98, 113)) c.rect(px, 66, px + 4, 88, tone(woodLight, 3))
        drawScaled(dst, dstW, dstH, src)
    }

    /** 3x3 (96x96) sturdy lake fishing pier with plank walkway, mooring bollards, rope, and lantern post. */
    fun fishingPier(dst: TileImage, dstW: Int, dstH: Int, seed: Long) {
        val src = TileImage(96, 96)
        val c = Cv(src, seed)
        // Underwater drop shadow under pilings
        c.rect(18, 72, 78, 90, shadowColor)
        // Support pilings
        for (px in listOf(22, 66)) {
            c.rect(px, 48, px + 8, 86, tone(timber, 1))
            c.rect(px + 2, 48, px + 5, 86, tone(timber, 2))
        }
        // Main weathered plank deck
        for (py in 12..72 step 6) {
            val shade = if ((py / 6) % 2 == 0) 3 else 2
            c.rect(16, py, 79, py + 4, tone(woodLight, shade))
            c.rect(16, py + 5, 79, py + 5, tone(timber, 0))
            // Nail accents
            c.px(20, py + 2, tone(stone, 0))
            c.px(75, py + 2, tone(stone, 0))
        }
        // Deck side rails / edge beams
        c.rect(14, 12, 17, 74, tone(timber, 2))
        c.rect(78, 12, 81, 74, tone(timber, 1))
        // Corner bollards + coiled rope
        for ((bx, by) in listOf(14 to 66, 76 to 66, 14 to 14, 76 to 14)) {
            c.rect(bx, by, bx + 6, by + 10, tone(timber, 2))
            c.ellipse(bx + 3f, by.toFloat(), 3.5f, 2f, tone(woodLight, 4))
        }
        c.ellipse(26f, 58f, 5f, 3f, tone(hayRamp, 2))
        c.ellipse(26f, 57f, 3f, 1.5f, tone(hayRamp, 3))
        // Warm brass lantern on front-right post
        c.rect(77, 4, 80, 16, tone(stone, 1))
        c.rect(74, 4, 78, 6, tone(stone, 1))
        c.rect(71, 6, 76, 12, tone(glassGlow, 3))
        c.rect(72, 7, 75, 10, tone(glassGlow, 4))
        drawScaled(dst, dstW, dstH, src)
    }
}
