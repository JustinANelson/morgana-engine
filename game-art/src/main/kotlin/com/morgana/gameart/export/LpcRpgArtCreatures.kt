package com.morgana.gameart.export

import com.morgana.gameart.sprite.RpgEnemyKind
import com.morgana.gameart.sprite.RpgNpcKind
import com.morgana.gameart.sprite.RpgSpriteGenerator
import com.morgana.artgen.TileImage
import com.morgana.artgen.export.PngEncoder
import com.morgana.artgen.material.PalettePresets
import com.morgana.artgen.material.PaletteRamp
import com.morgana.artgen.material.PixelStyle
import com.morgana.artgen.material.RmxpFinish
import com.morgana.artgen.sprite.AttachmentKind
import com.morgana.artgen.sprite.BodyAncestry
import com.morgana.artgen.sprite.Direction8
import com.morgana.artgen.sprite.FeetStyle
import com.morgana.artgen.sprite.GloveStyle
import com.morgana.artgen.sprite.HairStyle
import com.morgana.artgen.sprite.HeadgearKind
import com.morgana.artgen.sprite.LegsStyle
import com.morgana.artgen.sprite.LpcMountRenderer
import com.morgana.artgen.sprite.MountPalette
import com.morgana.artgen.sprite.PaperDollAction
import com.morgana.artgen.sprite.PaperDollJob
import com.morgana.artgen.sprite.PaperDollLoadout
import com.morgana.artgen.sprite.PaperDollProportions
import com.morgana.artgen.sprite.PaperDollSlot
import com.morgana.artgen.sprite.PaperDollTheme
import com.morgana.artgen.sprite.PaperDollThemes
import com.morgana.artgen.sprite.PaperDollSpriteGenerator
import com.morgana.artgen.sprite.ShieldKind
import com.morgana.artgen.sprite.TorsoStyle
import com.morgana.artgen.sprite.WeaponKind
import java.nio.file.Files
import java.nio.file.Path

internal fun LpcRpgArtExporter.drawWolfFrame(
    dir: Direction8,
    action: PaperDollAction,
    frame: Int,
    fur: PaletteRamp = PaletteRamp.fromBaseColor(PaletteRamp.rgba(116, 118, 128), steps = 6),
    belly: PaletteRamp = PaletteRamp.fromBaseColor(PaletteRamp.rgba(182, 184, 192), steps = 5),
    eye: Int = PaletteRamp.rgba(235, 192, 62, 255)
): TileImage {
    val raw = TileImage(LpcRpgArtExporter.CELL_W, LpcRpgArtExporter.CELL_H)
    val outline = PaletteRamp.rgba(28, 28, 36, 255)
    val nose = PaletteRamp.rgba(32, 30, 38, 255)

    val lunge = if (action == PaperDollAction.SLASH && frame in 1..2) -4 else 0
    val bob = if (action == PaperDollAction.WALK && frame % 2 == 1) -1 else if (action == PaperDollAction.IDLE && frame % 2 == 1) 1 else 0
    val stride = if (action == PaperDollAction.WALK) when (frame % 4) { 0 -> 3; 2 -> -3; else -> 0 } else 0

    fun box(x: Int, y: Int, w: Int, h: Int, ramp: PaletteRamp, bias: Float = 0f) {
        for (ry in 0 until h) for (rx in 0 until w) {
            val t = (0.85f - (rx / w.coerceAtLeast(1).toFloat()) * 0.35f - (ry / h.coerceAtLeast(1).toFloat()) * 0.4f - bias).coerceIn(0.1f, 0.95f)
            raw.setPixel(x + rx, y + ry, ramp.sample(t))
        }
    }

    when (dir) {
        Direction8.S -> {
            val cy = 40 + bob
            // Back legs
            box(24, cy + 8, 4, 10, fur, 0.25f)
            box(36, cy + 8, 4, 10, fur, 0.25f)
            // Body
            box(25, cy, 14, 11, fur)
            box(28, cy + 6, 8, 5, belly)
            // Front legs
            box(26, cy + 9 - (if (stride > 0) 2 else 0), 3, 10, fur)
            box(35, cy + 9 - (if (stride < 0) 2 else 0), 3, 10, fur)
            // Head & ears
            box(26, cy - 8, 12, 10, fur)
            box(26, cy - 12, 3, 4, fur)
            box(35, cy - 12, 3, 4, fur)
            // Snout & eyes
            box(29, cy - 2, 6, 4, belly)
            raw.setPixel(31, cy, nose); raw.setPixel(32, cy, nose)
            raw.setPixel(28, cy - 4, eye); raw.setPixel(35, cy - 4, eye)
        }
        Direction8.N -> {
            val cy = 40 + bob
            box(25, cy, 14, 12, fur, 0.1f)
            box(26, cy + 10, 3, 9, fur)
            box(35, cy + 10, 3, 9, fur)
            box(26, cy - 8, 12, 10, fur, 0.1f)
            box(26, cy - 12, 3, 4, fur)
            box(35, cy - 12, 3, 4, fur)
            // Tail
            box(30, cy + 6, 4, 9, fur, 0.2f)
        }
        else -> {
            // Side view facing W (mirror for E)
            val cx = 32 + lunge
            val cy = 42 + bob
            // Far legs
            box(cx - 8 - stride, cy + 7, 3, 10, fur, 0.25f)
            box(cx + 6 + stride, cy + 7, 3, 10, fur, 0.25f)
            // Torso + chest ruff
            box(cx - 10, cy, 20, 9, fur)
            box(cx - 9, cy + 5, 16, 4, belly)
            // Tail
            box(cx + 9, cy - 2, 7, 4, fur, 0.1f)
            // Near legs
            box(cx - 9 + stride, cy + 7, 3, 11, fur)
            box(cx + 5 - stride, cy + 7, 3, 11, fur)
            // Head, ears, snout
            box(cx - 16, cy - 7, 10, 9, fur)
            box(cx - 10, cy - 11, 3, 4, fur)
            box(cx - 21, cy - 3, 6, 4, fur)
            raw.setPixel(cx - 21, cy - 3, nose)
            raw.setPixel(cx - 14, cy - 4, eye)
        }
    }

    val shaped = if (dir == Direction8.E) mirrorHorizontal(raw) else raw
    return outline64(shaped, outline)
}

internal fun LpcRpgArtExporter.drawDummyFrame(dir: Direction8, action: PaperDollAction, frame: Int): TileImage {
    val raw = TileImage(LpcRpgArtExporter.CELL_W, LpcRpgArtExporter.CELL_H)
    val wood = PaletteRamp.fromBaseColor(PaletteRamp.rgba(134, 94, 58), steps = 5)
    val straw = PaletteRamp.fromBaseColor(PaletteRamp.rgba(212, 182, 104), steps = 5)
    val target = PaletteRamp.fromBaseColor(PaletteRamp.rgba(196, 68, 58), steps = 4)
    val outline = PaletteRamp.rgba(34, 24, 18, 255)

    val wobble = if (action == PaperDollAction.HURT) (if (frame % 2 == 0) -2 else 2) else 0
    val cx = 32 + wobble

    fun box(x: Int, y: Int, w: Int, h: Int, ramp: PaletteRamp) {
        for (ry in 0 until h) for (rx in 0 until w) {
            val t = (0.85f - (rx / w.coerceAtLeast(1).toFloat()) * 0.35f - (ry / h.coerceAtLeast(1).toFloat()) * 0.4f).coerceIn(0.12f, 0.95f)
            raw.setPixel(x + rx, y + ry, ramp.sample(t))
        }
    }

    // Wooden base & post
    box(26, 56, 12, 4, wood)
    box(30, 38, 4, 20, wood)
    // Crossbar arms
    box(cx - 11, 31, 22, 3, wood)
    // Straw torso
    box(cx - 6, 28, 12, 14, straw)
    // Painted target on front/side
    if (dir != Direction8.N) {
        box(cx - 3, 32, 6, 6, target)
        raw.setPixel(cx - 1, 34, straw.highlight); raw.setPixel(cx, 34, straw.highlight)
        raw.setPixel(cx - 1, 35, straw.highlight); raw.setPixel(cx, 35, straw.highlight)
    }
    // Straw head
    box(cx - 5, 16, 10, 11, straw)
    box(cx - 2, 26, 4, 3, wood)

    return outline64(raw, outline)
}

internal fun LpcRpgArtExporter.drawScorpidFrame(dir: Direction8, action: PaperDollAction, frame: Int): TileImage {
    val raw = TileImage(LpcRpgArtExporter.CELL_W, LpcRpgArtExporter.CELL_H)
    val shell = PaletteRamp.fromBaseColor(PaletteRamp.rgba(168, 74, 48), steps = 6)
    val belly = PaletteRamp.fromBaseColor(PaletteRamp.rgba(216, 146, 86), steps = 5)
    val sting = PaletteRamp.fromBaseColor(PaletteRamp.rgba(224, 196, 82), steps = 4)
    val outline = PaletteRamp.rgba(32, 18, 16, 255)
    val eye = PaletteRamp.rgba(255, 224, 88, 255)

    val lunge = if (action == PaperDollAction.SLASH && frame in 1..2) -4 else 0
    val bob = if (action == PaperDollAction.WALK && frame % 2 == 1) -1 else 0
    val stride = if (action == PaperDollAction.WALK) when (frame % 4) { 0 -> 2; 2 -> -2; else -> 0 } else 0

    fun box(x: Int, y: Int, w: Int, h: Int, ramp: PaletteRamp, bias: Float = 0f) {
        for (ry in 0 until h) for (rx in 0 until w) {
            val t = (0.85f - (rx / w.coerceAtLeast(1).toFloat()) * 0.35f - (ry / h.coerceAtLeast(1).toFloat()) * 0.4f - bias).coerceIn(0.1f, 0.95f)
            raw.setPixel(x + rx, y + ry, ramp.sample(t))
        }
    }

    when (dir) {
        Direction8.S -> {
            val cy = 42 + bob
            // Legs
            for (i in 0..2) {
                box(20 - i, cy + 2 + i * 3 + (if ((i + stride) % 2 == 0) 0 else -1), 4, 3, shell, 0.2f)
                box(40 + i, cy + 2 + i * 3 + (if ((i - stride) % 2 == 0) 0 else -1), 4, 3, shell, 0.2f)
            }
            // Tail curving up behind
            box(29, cy - 10, 6, 12, shell, 0.1f)
            box(30, cy - 15, 5, 6, belly)
            box(31, cy - 18, 3, 4, sting)
            // Carapace
            box(24, cy, 16, 12, shell)
            box(26, cy + 3, 12, 6, belly)
            // Pincers
            box(16, cy + 4 - lunge / 2, 7, 6, shell)
            box(41, cy + 4 - lunge / 2, 7, 6, shell)
            box(17, cy + 9 - lunge / 2, 4, 4, belly)
            box(43, cy + 9 - lunge / 2, 4, 4, belly)
            raw.setPixel(28, cy + 8, eye); raw.setPixel(35, cy + 8, eye)
        }
        Direction8.N -> {
            val cy = 42 + bob
            for (i in 0..2) {
                box(20 - i, cy + 2 + i * 3, 4, 3, shell, 0.2f)
                box(40 + i, cy + 2 + i * 3, 4, 3, shell, 0.2f)
            }
            box(24, cy, 16, 12, shell, 0.1f)
            box(28, cy - 12, 8, 14, shell)
            box(30, cy - 16, 4, 5, sting)
            box(17, cy + 1, 6, 5, shell, 0.15f)
            box(41, cy + 1, 6, 5, shell, 0.15f)
        }
        else -> {
            val cx = 32 + lunge
            val cy = 43 + bob
            // Far & near legs
            box(cx - 8 - stride, cy + 7, 3, 6, shell, 0.25f)
            box(cx - 1 + stride, cy + 7, 3, 6, shell, 0.25f)
            box(cx + 6 - stride, cy + 7, 3, 6, shell, 0.25f)
            // Segmented body
            box(cx - 10, cy, 20, 9, shell)
            box(cx - 8, cy + 3, 14, 5, belly)
            // Curved stinger tail
            box(cx + 7, cy - 8, 5, 10, shell)
            box(cx + 3, cy - 13, 6, 5, belly)
            box(cx - 1, cy - 14, 4, 4, sting)
            // Forward pincer
            box(cx - 18, cy + 1, 8, 6, shell)
            box(cx - 21, cy + 3, 4, 4, belly)
            raw.setPixel(cx - 9, cy + 3, eye)
        }
    }

    val shaped = if (dir == Direction8.E) mirrorHorizontal(raw) else raw
    return outline64(shaped, outline)
}

internal fun LpcRpgArtExporter.drawGolemFrame(dir: Direction8, action: PaperDollAction, frame: Int): TileImage {
    val raw = TileImage(LpcRpgArtExporter.CELL_W, LpcRpgArtExporter.CELL_H)
    val rock = PaletteRamp.fromBaseColor(PaletteRamp.rgba(88, 84, 92), steps = 6)
    val slate = PaletteRamp.fromBaseColor(PaletteRamp.rgba(128, 122, 134), steps = 5)
    val ember = PaletteRamp.fromBaseColor(PaletteRamp.rgba(246, 128, 42), steps = 4)
    val outline = PaletteRamp.rgba(24, 20, 26, 255)
    val glow = PaletteRamp.rgba(255, 198, 72, 255)

    val punch = if (action == PaperDollAction.SLASH && frame in 1..2) -4 else 0
    val bob = if (action == PaperDollAction.WALK && frame % 2 == 1) -1 else 0
    val stride = if (action == PaperDollAction.WALK) when (frame % 4) { 0 -> 2; 2 -> -2; else -> 0 } else 0

    fun box(x: Int, y: Int, w: Int, h: Int, ramp: PaletteRamp, bias: Float = 0f) {
        for (ry in 0 until h) for (rx in 0 until w) {
            val t = (0.85f - (rx / w.coerceAtLeast(1).toFloat()) * 0.35f - (ry / h.coerceAtLeast(1).toFloat()) * 0.4f - bias).coerceIn(0.1f, 0.95f)
            raw.setPixel(x + rx, y + ry, ramp.sample(t))
        }
    }

    when (dir) {
        Direction8.S, Direction8.N -> {
            val cy = 22 + bob
            // Heavy legs
            box(22, cy + 24 + (if (stride > 0) -1 else 0), 7, 12, rock, 0.15f)
            box(35, cy + 24 + (if (stride < 0) -1 else 0), 7, 12, rock, 0.15f)
            // Broad torso & shoulders
            box(18, cy + 6, 28, 19, rock)
            box(14, cy + 4, 10, 10, slate)
            box(40, cy + 4, 10, 10, slate)
            // Arms & fists
            box(12, cy + 13 + punch, 7, 15, rock)
            box(45, cy + 13 + punch, 7, 15, rock)
            // Head
            box(25, cy - 2, 14, 10, slate)
            if (dir == Direction8.S) {
                box(28, cy + 12, 8, 7, ember)
                raw.setPixel(28, cy + 3, glow); raw.setPixel(29, cy + 3, glow)
                raw.setPixel(34, cy + 3, glow); raw.setPixel(35, cy + 3, glow)
            }
        }
        else -> {
            val cx = 32 + punch
            val cy = 22 + bob
            box(cx - 5 - stride, cy + 24, 7, 12, rock, 0.2f)
            box(cx - 2 + stride, cy + 24, 7, 12, rock)
            box(cx - 10, cy + 5, 20, 20, rock)
            box(cx - 8, cy - 2, 13, 10, slate)
            box(cx - 14, cy + 10 + punch, 8, 16, slate)
            box(cx - 11, cy + 12, 4, 6, ember)
            raw.setPixel(cx - 6, cy + 3, glow); raw.setPixel(cx - 5, cy + 3, glow)
        }
    }

    val shaped = if (dir == Direction8.E) mirrorHorizontal(raw) else raw
    return outline64(shaped, outline)
}

internal fun LpcRpgArtExporter.drawBehemothFrame(dir: Direction8, action: PaperDollAction, frame: Int): TileImage {
    val raw = TileImage(LpcRpgArtExporter.CELL_W, LpcRpgArtExporter.CELL_H)
    val frost = PaletteRamp.fromBaseColor(PaletteRamp.rgba(128, 178, 214), steps = 6)
    val ice = PaletteRamp.fromBaseColor(PaletteRamp.rgba(198, 234, 250), steps = 5)
    val core = PaletteRamp.fromBaseColor(PaletteRamp.rgba(72, 212, 246), steps = 4)
    val outline = PaletteRamp.rgba(22, 34, 52, 255)
    val eye = PaletteRamp.rgba(164, 248, 255, 255)

    val slam = if (action == PaperDollAction.SLASH && frame in 1..2) -4 else 0
    val bob = if (action == PaperDollAction.WALK && frame % 2 == 1) -1 else 0
    val stride = if (action == PaperDollAction.WALK) when (frame % 4) { 0 -> 2; 2 -> -2; else -> 0 } else 0

    fun box(x: Int, y: Int, w: Int, h: Int, ramp: PaletteRamp, bias: Float = 0f) {
        for (ry in 0 until h) for (rx in 0 until w) {
            val t = (0.85f - (rx / w.coerceAtLeast(1).toFloat()) * 0.35f - (ry / h.coerceAtLeast(1).toFloat()) * 0.4f - bias).coerceIn(0.1f, 0.95f)
            raw.setPixel(x + rx, y + ry, ramp.sample(t))
        }
    }

    when (dir) {
        Direction8.S, Direction8.N -> {
            val cy = 18 + bob
            // Legs
            box(21, cy + 28 + (if (stride > 0) -1 else 0), 8, 12, frost, 0.15f)
            box(35, cy + 28 + (if (stride < 0) -1 else 0), 8, 12, frost, 0.15f)
            // Massive chest & ice crystal shoulders
            box(16, cy + 8, 32, 21, frost)
            box(12, cy + 3, 10, 12, ice)
            box(42, cy + 3, 10, 12, ice)
            box(15, cy - 2, 5, 6, ice)
            box(44, cy - 2, 5, 6, ice)
            // Heavy arms
            box(10, cy + 14 + slam, 8, 17, frost)
            box(46, cy + 14 + slam, 8, 17, frost)
            // Head & horns
            box(24, cy, 16, 10, ice)
            if (dir == Direction8.S) {
                box(27, cy + 14, 10, 8, core)
                raw.setPixel(27, cy + 4, eye); raw.setPixel(28, cy + 4, eye)
                raw.setPixel(35, cy + 4, eye); raw.setPixel(36, cy + 4, eye)
            }
        }
        else -> {
            val cx = 32 + slam
            val cy = 18 + bob
            box(cx - 6 - stride, cy + 28, 8, 12, frost, 0.2f)
            box(cx - 2 + stride, cy + 28, 8, 12, frost)
            box(cx - 11, cy + 7, 22, 22, frost)
            box(cx + 4, cy + 1, 7, 10, ice)
            box(cx - 9, cy, 14, 10, ice)
            box(cx - 15, cy + 12 + slam, 8, 18, ice)
            box(cx - 12, cy + 14, 4, 7, core)
            raw.setPixel(cx - 7, cy + 4, eye); raw.setPixel(cx - 6, cy + 4, eye)
        }
    }

    val shaped = if (dir == Direction8.E) mirrorHorizontal(raw) else raw
    return outline64(shaped, outline)
}

internal fun LpcRpgArtExporter.mirrorHorizontal(src: TileImage): TileImage {
    val out = TileImage(LpcRpgArtExporter.CELL_W, LpcRpgArtExporter.CELL_H)
    for (y in 0 until LpcRpgArtExporter.CELL_H) for (x in 0 until LpcRpgArtExporter.CELL_W) {
        out.setPixel(LpcRpgArtExporter.CELL_W - 1 - x, y, src.getPixel(x, y))
    }
    return out
}

internal fun LpcRpgArtExporter.outline64(src: TileImage, outlineRgba: Int): TileImage {
    val dst = TileImage(LpcRpgArtExporter.CELL_W, LpcRpgArtExporter.CELL_H)
    for (y in 0 until LpcRpgArtExporter.CELL_H) for (x in 0 until LpcRpgArtExporter.CELL_W) {
        val c = src.getPixel(x, y)
        if ((c and 0xFF) != 0) {
            dst.setPixel(x, y, c)
        } else {
            val hasNeighbor =
                ((src.getPixel(x - 1, y) and 0xFF) != 0) ||
                    ((src.getPixel(x + 1, y) and 0xFF) != 0) ||
                    ((src.getPixel(x, y - 1) and 0xFF) != 0) ||
                    ((src.getPixel(x, y + 1) and 0xFF) != 0)
            if (hasNeighbor) dst.setPixel(x, y, outlineRgba)
        }
    }
    return dst
}
