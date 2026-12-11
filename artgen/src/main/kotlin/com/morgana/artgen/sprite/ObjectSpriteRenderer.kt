package com.morgana.artgen.sprite

import com.morgana.artgen.TileImage
import com.morgana.artgen.material.PaletteRamp
import com.morgana.artgen.material.RmxpFinish
import com.morgana.artgen.sprite.hero.HeroFacing
import com.morgana.artgen.sprite.hero.HeroSheetSpec
import com.morgana.artgen.sprite.hero.HeroState
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.roundToInt
import kotlin.math.sin

/**
 * Renders 23x4 engine-layout world-object sprite sheets (shrines, portals, crates, barrels, chests, dummies, invisible anchors).
 */
object ObjectSpriteRenderer {

    fun renderSheet(
        entry: ObjectSpriteEntry,
        frames: Map<HeroState, Int> = HeroSheetSpec.DEFAULT_FRAMES,
        cellWidth: Int = 64,
        cellHeight: Int = 64
    ): TileImage {
        val total = HeroState.entries.sumOf { frames[it] ?: 0 }
        val out = TileImage(cellWidth * total, cellHeight * 4)
        if (entry.kind == ObjectSpriteKind.INVISIBLE_ANCHOR) return out

        val p = PaletteRamp.fromBaseColor(entry.primary, 5)
        val s = PaletteRamp.fromBaseColor(entry.secondary, 5)
        val g = PaletteRamp.fromBaseColor(entry.glow, 5)
        val animated = entry.kind == ObjectSpriteKind.SHRINE || entry.kind == ObjectSpriteKind.PORTAL
        val cache = HashMap<Triple<HeroFacing, Int, Int>, TileImage>()

        for (facing in HeroFacing.entries) {
            var col = 0
            for (state in HeroState.entries) {
                val n = frames[state] ?: 0
                for (f in 0 until n) {
                    val wobbleX = if (state == HeroState.HURT) (if (f % 2 == 0) -2 else 2) else 0
                    val pulseKey = if (animated) f else 0
                    val key = Triple(facing, wobbleX, pulseKey)
                    val cell = cache.getOrPut(key) {
                        renderCell(entry.kind, facing, state, f, n, cellWidth, cellHeight, p, s, g)
                    }
                    out.drawImage(cell, 0, 0, cellWidth, cellHeight, col * cellWidth, facing.ordinal * cellHeight)
                    col++
                }
            }
        }
        return out
    }

    private fun renderCell(
        kind: ObjectSpriteKind,
        facing: HeroFacing,
        state: HeroState,
        frame: Int,
        total: Int,
        w: Int,
        h: Int,
        p: PaletteRamp,
        s: PaletteRamp,
        g: PaletteRamp
    ): TileImage {
        val img = TileImage(w, h)
        val cx = w / 2f
        val base = h - 4
        val phase = if (total <= 1) 0f else frame.toFloat() / total
        val wobbleX = if (state == HeroState.HURT) (if (frame % 2 == 0) -2 else 2) else 0
        val pulse = 0.7f + 0.3f * sin(phase * Math.PI * 2.0).toFloat()

        drawShadow(img, cx + wobbleX, base.toFloat(), w * 0.25f, h * 0.08f)

        when (kind) {
            ObjectSpriteKind.SHRINE -> drawShrine(img, (cx + wobbleX).roundToInt(), base, p, s, g, pulse)
            ObjectSpriteKind.PORTAL -> drawPortal(img, (cx + wobbleX).roundToInt(), base, p, s, g, phase)
            ObjectSpriteKind.CRATE -> drawCrate(img, (cx + wobbleX).roundToInt(), base, p, s)
            ObjectSpriteKind.BARREL -> drawBarrel(img, (cx + wobbleX).roundToInt(), base, p, s)
            ObjectSpriteKind.CHEST -> drawChest(img, (cx + wobbleX).roundToInt(), base, p, s, g, facing)
            ObjectSpriteKind.TRAINING_DUMMY -> drawDummy(img, (cx + wobbleX).roundToInt(), base, p, s, wobbleX)
            ObjectSpriteKind.INVISIBLE_ANCHOR -> Unit
        }
        return RmxpFinish.finishSprite(img)
    }

    private fun drawShadow(img: TileImage, cx: Float, cy: Float, rx: Float, ry: Float) {
        val col = PaletteRamp.rgba(14, 12, 28, 110)
        for (y in (cy - ry).roundToInt()..(cy + ry).roundToInt()) {
            for (x in (cx - rx).roundToInt()..(cx + rx).roundToInt()) {
                val dx = (x - cx) / rx
                val dy = (y - cy) / ry
                if (dx * dx + dy * dy <= 1f && x in 0 until img.width && y in 0 until img.height) {
                    img.drawPixel(x, y, col)
                }
            }
        }
    }

    private fun rect(img: TileImage, x0: Int, y0: Int, w: Int, h: Int, col: Int) {
        for (y in y0 until y0 + h) for (x in x0 until x0 + w) {
            if (x in 0 until img.width && y in 0 until img.height) img.setPixel(x, y, col)
        }
    }

    private fun drawShrine(img: TileImage, cx: Int, base: Int, p: PaletteRamp, s: PaletteRamp, g: PaletteRamp, pulse: Float) {
        rect(img, cx - 14, base - 8, 28, 8, s.colors[1])
        rect(img, cx - 12, base - 10, 24, 3, p.colors[2])
        rect(img, cx - 8, base - 34, 16, 24, p.colors[2])
        rect(img, cx - 6, base - 32, 12, 20, p.colors[3])
        rect(img, cx - 10, base - 38, 20, 5, p.colors[4])
        val glowCol = if (pulse > 0.8f) g.colors[4] else g.colors[3]
        rect(img, cx - 3, base - 50, 6, 10, glowCol)
        rect(img, cx - 1, base - 52, 2, 14, g.colors[4])
        rect(img, cx - 3, base - 25, 6, 6, glowCol)
    }

    private fun drawPortal(img: TileImage, cx: Int, base: Int, p: PaletteRamp, s: PaletteRamp, g: PaletteRamp, phase: Float) {
        val cy = base - 26f
        for (y in (cy - 22).roundToInt()..(cy + 22).roundToInt()) {
            for (x in (cx - 18)..(cx + 18)) {
                val dx = (x - cx) / 15f
                val dy = (y - cy) / 21f
                val d = hypot(dx, dy)
                if (d <= 1.0f && x in 0 until img.width && y in 0 until img.height) {
                    val col = when {
                        d > 0.82f -> g.colors[4]
                        d > 0.62f -> g.colors[2]
                        d > 0.35f -> p.colors[2]
                        else -> s.colors[0]
                    }
                    img.setPixel(x, y, col)
                }
            }
        }
        for (i in 0 until 6) {
            val ang = (phase * Math.PI * 2.0 + i * Math.PI / 3.0).toFloat()
            val mx = (cx + cos(ang) * 14f).roundToInt()
            val my = (cy + sin(ang) * 19f).roundToInt()
            rect(img, mx - 1, my - 1, 3, 3, g.colors[4])
        }
    }

    private fun drawCrate(img: TileImage, cx: Int, base: Int, p: PaletteRamp, s: PaletteRamp) {
        rect(img, cx - 13, base - 26, 26, 24, s.colors[2])
        rect(img, cx - 11, base - 24, 22, 20, p.colors[3])
        rect(img, cx - 13, base - 26, 26, 3, p.colors[4])
        rect(img, cx - 13, base - 5, 26, 3, s.colors[1])
        for (i in 0 until 18) {
            rect(img, cx - 9 + i, base - 23 + i, 2, 2, s.colors[2])
        }
    }

    private fun drawBarrel(img: TileImage, cx: Int, base: Int, p: PaletteRamp, s: PaletteRamp) {
        for (y in base - 28 until base - 2) {
            val norm = abs(y - (base - 15)) / 14f
            val halfW = (12f - norm * norm * 3.5f).roundToInt()
            val rowCol = if (y == base - 22 || y == base - 9) s.colors[4] else p.colors[3]
            rect(img, cx - halfW, y, halfW * 2, 1, rowCol)
            rect(img, cx - halfW, y, 2, 1, p.colors[4])
        }
        rect(img, cx - 8, base - 29, 16, 3, p.colors[2])
    }

    private fun drawChest(img: TileImage, cx: Int, base: Int, p: PaletteRamp, s: PaletteRamp, g: PaletteRamp, facing: HeroFacing) {
        rect(img, cx - 14, base - 22, 28, 20, s.colors[2])
        rect(img, cx - 12, base - 20, 24, 16, p.colors[3])
        rect(img, cx - 14, base - 25, 28, 6, p.colors[4])
        rect(img, cx - 14, base - 15, 28, 2, s.colors[4])
        if (facing != HeroFacing.N) {
            rect(img, cx - 2, base - 16, 4, 5, g.colors[4])
        }
    }

    private fun drawDummy(img: TileImage, cx: Int, base: Int, p: PaletteRamp, s: PaletteRamp, tilt: Int) {
        rect(img, cx - 2, base - 42, 4, 40, s.colors[2])
        rect(img, cx - 10, base - 6, 20, 4, s.colors[1])
        rect(img, cx - 14 + tilt, base - 30, 28, 4, s.colors[3])
        rect(img, cx - 7 + tilt, base - 34, 14, 18, p.colors[3])
        rect(img, cx - 5 + tilt, base - 46, 10, 10, p.colors[4])
        rect(img, cx - 7 + tilt, base - 25, 14, 2, s.colors[1])
    }
}
