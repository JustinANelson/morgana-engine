package com.morgana.artgen.sprite

import com.morgana.artgen.TileImage
import com.morgana.artgen.material.PaletteRamp
import com.morgana.artgen.material.RmxpFinish
import com.morgana.artgen.sprite.hero.HeroFacing
import com.morgana.artgen.sprite.hero.HeroSheetSpec
import com.morgana.artgen.sprite.hero.HeroState
import kotlin.math.PI
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt
import kotlin.math.sin

/**
 * Renders 23x4 engine-layout monster and boss sprite sheets from [MonsterArchetype] + HSV palette tinting.
 */
object MonsterSheetRenderer {

    fun renderSheet(
        entry: MonsterEntry,
        frames: Map<HeroState, Int> = HeroSheetSpec.DEFAULT_FRAMES,
        cellWidth: Int = 64,
        cellHeight: Int = 64
    ): TileImage {
        val total = HeroState.entries.sumOf { frames[it] ?: 0 }
        val out = TileImage(cellWidth * total, cellHeight * 4)
        val baseColor = hsvToRgba(entry.hue, (entry.saturation * entry.strength).coerceIn(0.08f, 0.92f), (0.62f + entry.valueShift).coerceIn(0.28f, 0.92f))
        val accentColor = hsvToRgba((entry.hue + 38f) % 360f, (entry.saturation * 0.95f).coerceIn(0.15f, 0.95f), 0.85f)
        val bodyRamp = PaletteRamp.fromBaseColor(baseColor, 5)
        val accentRamp = PaletteRamp.fromBaseColor(accentColor, 5)
        val cache = HashMap<String, TileImage>()

        for (facing in HeroFacing.entries) {
            var col = 0
            for (state in HeroState.entries) {
                val n = frames[state] ?: 0
                for (f in 0 until n) {
                    val phaseKey = if (n <= 1) 0 else (f * 100) / n
                    val isIdleOdd = state == HeroState.IDLE && f % 2 == 1
                    val isWalk = state == HeroState.WALK
                    val isJump = state == HeroState.JUMP
                    val isAtk = state == HeroState.ATTACK && f in 1..2
                    val isHurt = state == HeroState.HURT
                    val key = buildString {
                        append(facing.ordinal).append('|')
                        append(if (isIdleOdd) 1 else 0).append('|')
                        append(if (isWalk) phaseKey else -1).append('|')
                        append(if (isJump) 1 else 0).append('|')
                        append(if (isAtk) 1 else 0).append('|')
                        append(if (isHurt) (f % 2) else -1)
                    }
                    val cell = cache.getOrPut(key) {
                        renderCell(entry, facing, state, f, n, cellWidth, cellHeight, bodyRamp, accentRamp)
                    }
                    out.drawImage(cell, 0, 0, cellWidth, cellHeight, col * cellWidth, facing.ordinal * cellHeight)
                    col++
                }
            }
        }
        return out
    }

    private fun renderCell(
        entry: MonsterEntry,
        facing: HeroFacing,
        state: HeroState,
        frame: Int,
        total: Int,
        w: Int,
        h: Int,
        body: PaletteRamp,
        accent: PaletteRamp
    ): TileImage {
        val img = TileImage(w, h)
        val sc = entry.scale * (h / 64f)
        val phase = if (total <= 1) 0f else frame.toFloat() / total
        val bob = when (state) {
            HeroState.IDLE -> if (frame % 2 == 1) -1 else 0
            HeroState.WALK -> (sin(phase * 2.0 * PI) * 2.2 * sc).roundToInt()
            HeroState.JUMP -> -4
            else -> 0
        }
        val lungeX = if (state == HeroState.ATTACK && frame in 1..2) {
            when (facing) {
                HeroFacing.E -> (4 * sc).roundToInt()
                HeroFacing.W -> (-4 * sc).roundToInt()
                else -> 0
            }
        } else 0
        val lungeY = if (state == HeroState.ATTACK && frame in 1..2) {
            when (facing) {
                HeroFacing.S -> (4 * sc).roundToInt()
                HeroFacing.N -> (-4 * sc).roundToInt()
                else -> 0
            }
        } else if (state == HeroState.HURT) (if (frame % 2 == 0) -2 else 2) else 0

        val cx = w / 2f + lungeX
        val base = h - 5f + lungeY
        val isFloating = entry.kind in setOf(
            MonsterArchetype.WISP, MonsterArchetype.LANTERN, MonsterArchetype.IMP,
            MonsterArchetype.REAPER, MonsterArchetype.BANSHEE_BOSS
        )
        val floatOff = if (isFloating) (-6f * sc + sin(phase * 2.0 * PI).toFloat() * 2f * sc) else 0f

        drawShadow(img, cx, base, 14f * sc, 4.5f * sc)

        val bodyCy = base - 16f * sc + bob + floatOff
        when (entry.kind) {
            MonsterArchetype.SCORPION, MonsterArchetype.RATLING, MonsterArchetype.BURROWER, MonsterArchetype.SCRAMBLER -> {
                // Low, wide quadruped/arachnid silhouette
                dome(img, cx, bodyCy + 5f * sc, 13f * sc, 8.5f * sc, body)
                dome(img, cx + facingX(facing) * 6f * sc, bodyCy + 3f * sc, 7f * sc, 6f * sc, body)
                if (entry.kind == MonsterArchetype.SCORPION) {
                    dome(img, cx - facingX(facing) * 9f * sc, bodyCy - 7f * sc, 4.5f * sc, 5.5f * sc, accent)
                }
                legs(img, cx, base + bob, 10f * sc, 6f * sc, body.colors[1], phase)
                eyes(img, cx + facingX(facing) * 7f * sc, bodyCy + 2f * sc, facing, accent.colors[4])
            }
            MonsterArchetype.WISP, MonsterArchetype.LANTERN, MonsterArchetype.IMP -> {
                // Floating spirit / orb with trailing aura
                dome(img, cx, bodyCy - 2f * sc, 10f * sc, 11f * sc, body)
                dome(img, cx, bodyCy - 3f * sc, 5.5f * sc, 6f * sc, accent)
                if (entry.kind == MonsterArchetype.IMP) {
                    dome(img, cx - 7f * sc, bodyCy - 9f * sc, 3f * sc, 4f * sc, body)
                    dome(img, cx + 7f * sc, bodyCy - 9f * sc, 3f * sc, 4f * sc, body)
                }
                eyes(img, cx, bodyCy - 2f * sc, facing, accent.colors[4])
            }
            MonsterArchetype.SERPENT, MonsterArchetype.HARPY, MonsterArchetype.RAPTOR, MonsterArchetype.FOWL, MonsterArchetype.FINCH -> {
                // Winged / sinuous silhouette
                val wingSpan = (14f + sin(phase * 2.0 * PI).toFloat() * 3f) * sc
                dome(img, cx - wingSpan * 0.6f, bodyCy - 2f * sc, 6f * sc, 4.5f * sc, accent)
                dome(img, cx + wingSpan * 0.6f, bodyCy - 2f * sc, 6f * sc, 4.5f * sc, accent)
                dome(img, cx, bodyCy, 9f * sc, 11f * sc, body)
                dome(img, cx, bodyCy - 10f * sc, 6f * sc, 6f * sc, body)
                eyes(img, cx, bodyCy - 10f * sc, facing, accent.colors[4])
            }
            MonsterArchetype.BRUTE, MonsterArchetype.APE, MonsterArchetype.HULK, MonsterArchetype.STALKER, MonsterArchetype.BEHEMOTH_BOSS -> {
                // Heavy broad-shouldered bruiser
                dome(img, cx, bodyCy - 2f * sc, 15f * sc, 15f * sc, body)
                dome(img, cx - 12f * sc, bodyCy - 6f * sc, 6.5f * sc, 7f * sc, accent)
                dome(img, cx + 12f * sc, bodyCy - 6f * sc, 6.5f * sc, 7f * sc, accent)
                dome(img, cx, bodyCy - 14f * sc, 7.5f * sc, 7f * sc, body)
                legs(img, cx, base + bob, 9f * sc, 8f * sc, body.colors[1], phase)
                eyes(img, cx, bodyCy - 14f * sc, facing, accent.colors[4])
            }
            MonsterArchetype.REAPER, MonsterArchetype.RAIDER, MonsterArchetype.KNIGHT_BOSS, MonsterArchetype.BANSHEE_BOSS -> {
                // Tall humanoid/cloaked/armored combatant
                dome(img, cx, bodyCy - 2f * sc, 10f * sc, 14f * sc, body)
                dome(img, cx, bodyCy - 15f * sc, 7f * sc, 7f * sc, accent)
                if (!isFloating) legs(img, cx, base + bob, 6f * sc, 8f * sc, body.colors[1], phase)
                if (state == HeroState.ATTACK && frame in 1..2) {
                    dome(img, cx + facingX(facing) * 14f * sc, bodyCy - 4f * sc, 8f * sc, 3f * sc, accent)
                }
                eyes(img, cx, bodyCy - 15f * sc, facing, accent.colors[4])
            }
            MonsterArchetype.DRAKE_BOSS -> {
                // Large horned drake boss
                dome(img, cx - 15f * sc, bodyCy - 8f * sc, 8f * sc, 10f * sc, accent)
                dome(img, cx + 15f * sc, bodyCy - 8f * sc, 8f * sc, 10f * sc, accent)
                dome(img, cx, bodyCy, 14f * sc, 15f * sc, body)
                dome(img, cx, bodyCy - 15f * sc, 9f * sc, 8f * sc, body)
                legs(img, cx, base + bob, 10f * sc, 8f * sc, body.colors[1], phase)
                eyes(img, cx, bodyCy - 15f * sc, facing, accent.colors[4])
            }
        }

        return RmxpFinish.finishSprite(img)
    }

    private fun facingX(facing: HeroFacing): Float = when (facing) {
        HeroFacing.W -> -1f
        HeroFacing.E -> 1f
        else -> 0f
    }

    private fun dome(img: TileImage, cx: Float, cy: Float, rx: Float, ry: Float, ramp: PaletteRamp) {
        if (rx < 0.5f || ry < 0.5f) return
        val x0 = (cx - rx).roundToInt().coerceAtLeast(1)
        val x1 = (cx + rx).roundToInt().coerceAtMost(img.width - 2)
        val y0 = (cy - ry).roundToInt().coerceAtLeast(1)
        val y1 = (cy + ry).roundToInt().coerceAtMost(img.height - 2)
        for (y in y0..y1) {
            for (x in x0..x1) {
                val nx = (x - cx) / rx
                val ny = (y - cy) / ry
                val d = nx * nx + ny * ny
                if (d <= 1f) {
                    val lit = (-nx * 0.6f - ny * 0.7f)
                    val tone = when {
                        lit > 0.45f -> ramp.colors[4]
                        lit > 0.05f -> ramp.colors[3]
                        lit > -0.35f -> ramp.colors[2]
                        else -> ramp.colors[1]
                    }
                    img.setPixel(x, y, tone)
                }
            }
        }
    }

    private fun legs(img: TileImage, cx: Float, base: Float, spread: Float, height: Float, col: Int, phase: Float) {
        val step = (sin(phase * 2.0 * PI) * 2.5).roundToInt()
        for (side in listOf(-1, 1)) {
            val lx = (cx + side * spread * 0.55f).roundToInt()
            val ly0 = (base - height).roundToInt()
            val ly1 = (base - (if (side < 0) max(0, step) else max(0, -step))).roundToInt()
            for (y in ly0..ly1) for (x in lx - 2..lx + 2) {
                if (x in 1 until img.width - 1 && y in 1 until img.height - 1) img.setPixel(x, y, col)
            }
        }
    }

    private fun eyes(img: TileImage, cx: Float, cy: Float, facing: HeroFacing, col: Int) {
        if (facing == HeroFacing.N) return
        val ey = cy.roundToInt()
        when (facing) {
            HeroFacing.S -> {
                px(img, (cx - 2).roundToInt(), ey, col)
                px(img, (cx + 2).roundToInt(), ey, col)
            }
            HeroFacing.W -> px(img, (cx - 3).roundToInt(), ey, col)
            HeroFacing.E -> px(img, (cx + 3).roundToInt(), ey, col)
            HeroFacing.N -> Unit
        }
    }

    private fun px(img: TileImage, x: Int, y: Int, col: Int) {
        if (x in 0 until img.width && y in 0 until img.height) img.setPixel(x, y, col)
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

    private fun hsvToRgba(hDeg: Float, s: Float, v: Float): Int {
        val h = ((hDeg % 360f) + 360f) % 360f / 60f
        val i = h.toInt()
        val f = h - i
        val p = v * (1f - s)
        val q = v * (1f - s * f)
        val t = v * (1f - s * (1f - f))
        val (r, g, b) = when (i) {
            0 -> Triple(v, t, p)
            1 -> Triple(q, v, p)
            2 -> Triple(p, v, t)
            3 -> Triple(p, q, v)
            4 -> Triple(t, p, v)
            else -> Triple(v, p, q)
        }
        return PaletteRamp.rgba((r * 255).roundToInt(), (g * 255).roundToInt(), (b * 255).roundToInt(), 255)
    }
}
