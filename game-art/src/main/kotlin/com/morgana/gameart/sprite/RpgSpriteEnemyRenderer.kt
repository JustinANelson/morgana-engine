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

import com.morgana.artgen.NamedTile
import com.morgana.artgen.TileImage
import com.morgana.artgen.material.PalettePresets
import com.morgana.artgen.material.PaletteRamp
import com.morgana.artgen.material.PixelDither
import com.morgana.artgen.material.PixelStyle
import com.morgana.artgen.material.SpriteFinish
import kotlin.math.abs
import kotlin.math.hypot

internal fun RpgSpriteGenerator.renderEnemy32x48(
    kind: RpgEnemyKind,
    dir: Direction8,
    action: PaperDollAction,
    frameIndex: Int,
    pal: PaletteRamp
): TileImage {
    val img = TileImage(32, 48)
    val phase = frameIndex % action.defaultFrames.coerceAtLeast(1)
    val bobY = when (action) {
        PaperDollAction.IDLE -> if (phase % 2 == 1) 1 else 0
        PaperDollAction.WALK -> if (phase == 1 || phase == 3) -2 else 0
        PaperDollAction.SLASH, PaperDollAction.THRUST, PaperDollAction.SHOOT, PaperDollAction.HARVEST -> 0 // posed by poseTransform
        PaperDollAction.CAST -> if (phase == 1 || phase == 2) -3 else 0
        PaperDollAction.JUMP -> if (phase == 1) -5 else 1
        PaperDollAction.HURT -> 0 // posed by poseTransform
        else -> 0
    }
    val cx = 16
    val eyeCol = if (action == PaperDollAction.HURT) PaletteRamp.rgba(255, 255, 255) else PaletteRamp.rgba(255, 224, 96)

    val view = when {
        dir.isBack -> MonsterArt.View.BACK
        dir == Direction8.W -> MonsterArt.View.SIDE
        else -> MonsterArt.View.FRONT
    }
    val stride = if (action == PaperDollAction.WALK) (when (phase) { 0 -> 2; 2 -> -2; else -> 0 }) else 0
    val flapLift = if (action == PaperDollAction.WALK || action == PaperDollAction.JUMP || action == PaperDollAction.IDLE) phase % 2 * 2 else (if (phase == 1) 3 else 0)
    val pose = MonsterArt.Pose(bobY, phase, stride, flapLift, if (action == PaperDollAction.HURT) 1 else 0)
    val handled = MonsterArt(img).draw(kind, pal, view, cx, pose, eyeCol)

    when (if (handled) null else kind) {
        null -> Unit
        RpgEnemyKind.PHEASANT, RpgEnemyKind.TURTLEDOVE, RpgEnemyKind.ROBIN -> {
            // Plump avian body + beak + crest + flapping wings
            val cy = 36f + bobY
            fillEllipse(img, cx.toFloat(), cy, 6.5f, 5.5f, pal)
            fillEllipse(img, (cx - if (dir == Direction8.W) 3 else 0).toFloat(), cy - 6f, 4.2f, 3.8f, pal)
            val flap = if (action == PaperDollAction.WALK || action == PaperDollAction.JUMP) (phase % 2) * 2 else 0
            fillRect(img, cx - 9, cy.toInt() - 3 - flap, 3, 4, pal, 0.78f)
            fillRect(img, cx + 6, cy.toInt() - 3 - flap, 3, 4, pal, 0.58f)
            // Legs anchored at y=42..45
            fillRect(img, cx - 3, 42, 2, 4, beakRamp, 0.7f)
            fillRect(img, cx + 1, 42, 2, 4, beakRamp, 0.55f)
            if (!dir.isBack) {
                val bx = if (dir == Direction8.W) cx - 7 else cx
                img.setPixel(bx, cy.toInt() - 6, beakRamp.highlight)
                img.setPixel(cx - 2, cy.toInt() - 7, eyeCol)
            }
        }
        RpgEnemyKind.APPARITION, RpgEnemyKind.POLTERGEIST, RpgEnemyKind.FIRE_SPIRIT -> {
            // Floating spectral/elemental body with wisps & glowing eyes
            val cy = 28f + bobY
            fillEllipse(img, cx.toFloat(), cy, 7.5f, 9.0f, pal)
            for (dx in -5..5 step 3) {
                fillRect(img, cx + dx, cy.toInt() + 8, 2, 4 + ((phase + abs(dx)) % 3), pal, 0.45f)
            }
            if (kind == RpgEnemyKind.POLTERGEIST) {
                fillRect(img, cx - 3, cy.toInt() - 11, 6, 3, natural(120, 118, 130), 0.8f)
            }
            if (!dir.isBack) {
                img.setPixel(cx - 3, cy.toInt() - 1, eyeCol)
                if (dir != Direction8.W) img.setPixel(cx + 3, cy.toInt() - 1, eyeCol)
            }
        }
        RpgEnemyKind.WINGED_SNAKE -> {
            val cy = 32f + bobY
            for (i in 0..8) {
                val sx = cx + (if (i % 2 == 0) -1 else 1) * 2
                fillEllipse(img, sx.toFloat(), cy - 6f + i * 1.6f, 4.0f - i * 0.2f, 2.5f, pal)
            }
            val flap = if (phase % 2 == 1) -2 else 0
            fillRect(img, cx - 10, cy.toInt() - 4 + flap, 5, 4, boneRamp, 0.82f)
            fillRect(img, cx + 5, cy.toInt() - 4 + flap, 5, 4, boneRamp, 0.65f)
            if (!dir.isBack) img.setPixel(cx - 2, cy.toInt() - 6, eyeCol)
        }
        RpgEnemyKind.BANDIT -> {
            // Humanoid brigand with bandana, blade, and boots
            val body = dollGen.generateCharacterFrame(
                PaperDollLoadout(
                    job = PaperDollJob.ASSASSIN,
                    headgear = HeadgearKind.BANDANA,
                    weapon = WeaponKind.SINGLE_BLADE,
                    theme = PaperDollTheme(
                        ancestry = BodyAncestry.HUMAN,
                        outfitPalette = pal,
                        accentPalette = PalettePresets.LACQUER_RED,
                        secondaryPalette = PalettePresets.WARM_TIMBER,
                        proportions = PaperDollProportions.RMXP_32X48,
                        style = PixelStyle.MORGANA
                    )
                ),
                dir, action, frameIndex, includeShadow = false
            )
            return body
        }
        RpgEnemyKind.RATLING -> {
            val cy = 34f + bobY
            fillEllipse(img, cx.toFloat(), cy, 6.5f, 7.0f, pal)
            fillEllipse(img, cx.toFloat(), cy - 8f, 4.5f, 4.0f, pal)
            // Big ears & tail
            fillRect(img, cx - 6, cy.toInt() - 13, 3, 3, beakRamp, 0.7f)
            fillRect(img, cx + 3, cy.toInt() - 13, 3, 3, beakRamp, 0.55f)
            fillRect(img, cx + 5, 38, 4, 2, beakRamp, 0.5f)
            fillRect(img, cx - 4, 41, 3, 5, pal, 0.5f)
            fillRect(img, cx + 1, 41, 3, 5, pal, 0.4f)
            if (!dir.isBack) img.setPixel(cx - 2, cy.toInt() - 8, PaletteRamp.rgba(255, 80, 80))
        }
        RpgEnemyKind.MACAQUE, RpgEnemyKind.GIANT_APE, RpgEnemyKind.THUNDER_APE, RpgEnemyKind.ELF_APE -> {
            val isLarge = kind != RpgEnemyKind.MACAQUE
            val rw = if (isLarge) 9.5f else 7.0f
            val rh = if (isLarge) 10.5f else 8.0f
            val cy = (if (isLarge) 30f else 33f) + bobY
            fillEllipse(img, cx.toFloat(), cy, rw, rh, pal)
            fillEllipse(img, cx.toFloat(), cy - rh + 1f, rw * 0.65f, 5.2f, pal)
            val armSwing = if (action == PaperDollAction.WALK) (if (phase % 2 == 0) 2 else -2) else 0
            fillRect(img, cx - rw.toInt() - 2, cy.toInt() - 5 + armSwing, 3, 10, pal, 0.75f)
            fillRect(img, cx + rw.toInt(), cy.toInt() - 5 - armSwing, 3, 10, pal, 0.55f)
            fillRect(img, cx - 5, 40, 4, 6, pal, 0.55f)
            fillRect(img, cx + 2, 40, 4, 6, pal, 0.42f)
            if (!dir.isBack) {
                img.setPixel(cx - 3, (cy - rh).toInt(), eyeCol)
                if (dir != Direction8.W) img.setPixel(cx + 3, (cy - rh).toInt(), eyeCol)
            }
        }
        RpgEnemyKind.SAND_MONSTER, RpgEnemyKind.HILL_MONSTER -> {
            val cy = 32f + bobY
            fillEllipse(img, cx.toFloat(), cy, 10.0f, 11.0f, pal)
            // Rocky crag shoulders
            fillRect(img, cx - 10, cy.toInt() - 9, 5, 6, pal, 0.85f)
            fillRect(img, cx + 5, cy.toInt() - 9, 5, 6, pal, 0.62f)
            fillRect(img, cx - 6, 40, 4, 6, pal, 0.45f)
            fillRect(img, cx + 2, 40, 4, 6, pal, 0.35f)
            if (!dir.isBack) {
                img.setPixel(cx - 3, cy.toInt() - 5, eyeCol)
                if (dir != Direction8.W) img.setPixel(cx + 3, cy.toInt() - 5, eyeCol)
            }
        }
        RpgEnemyKind.SCORPION -> {
            val cy = 36f + bobY
            fillEllipse(img, cx.toFloat(), cy, 8.5f, 5.5f, pal)
            // Claws + curved stinger tail
            fillRect(img, cx - 11, cy.toInt() - 3, 4, 4, pal, 0.82f)
            fillRect(img, cx + 7, cy.toInt() - 3, 4, 4, pal, 0.68f)
            for (i in 0..6) {
                img.setPixel((cx + (if (i > 3) -1 else 1)).coerceIn(2, 29), (cy.toInt() - 5 - i * 2).coerceAtLeast(10), pal.highlight)
            }
            fillRect(img, cx - 7, 42, 3, 4, pal, 0.5f)
            fillRect(img, cx + 4, 42, 3, 4, pal, 0.4f)
        }
        RpgEnemyKind.BLADE_GHOST -> {
            val cy = 29f + bobY
            fillEllipse(img, cx.toFloat(), cy, 6.5f, 10.0f, pal)
            // Twin spectral blades
            fillRect(img, cx - 10, cy.toInt() - 6, 3, 12, boneRamp, 0.92f)
            fillRect(img, cx + 7, cy.toInt() - 6, 3, 12, boneRamp, 0.78f)
            if (!dir.isBack) {
                img.setPixel(cx - 2, cy.toInt() - 4, PaletteRamp.rgba(140, 240, 255))
                if (dir != Direction8.W) img.setPixel(cx + 2, cy.toInt() - 4, PaletteRamp.rgba(140, 240, 255))
            }
        }
        RpgEnemyKind.BIRDMAN, RpgEnemyKind.HAWKING -> {
            val cy = 30f + bobY
            fillEllipse(img, cx.toFloat(), cy, 6.5f, 9.0f, pal)
            fillEllipse(img, cx.toFloat(), cy - 9f, 4.5f, 4.5f, pal)
            val flap = if (phase % 2 == 1) -3 else 0
            fillRect(img, cx - 12, cy.toInt() - 6 + flap, 6, 8, pal, 0.85f)
            fillRect(img, cx + 6, cy.toInt() - 6 + flap, 6, 8, pal, 0.65f)
            fillRect(img, cx - 4, 39, 3, 7, beakRamp, 0.7f)
            fillRect(img, cx + 1, 39, 3, 7, beakRamp, 0.55f)
            if (!dir.isBack) img.setPixel(cx - 2, cy.toInt() - 10, eyeCol)
        }
        RpgEnemyKind.TERATO_DRAGON -> {
            // Towering boss dragon with horns, wide wings, and armored chest
            val cy = 28f + bobY
            fillEllipse(img, cx.toFloat(), cy, 9.5f, 11.5f, pal)
            fillEllipse(img, cx.toFloat(), cy - 12f, 6.0f, 5.5f, pal)
            // Horns
            fillRect(img, cx - 6, cy.toInt() - 20, 2, 4, beakRamp, 0.9f)
            fillRect(img, cx + 4, cy.toInt() - 20, 2, 4, beakRamp, 0.8f)
            // Wings
            val flap = if (phase % 2 == 1) -2 else 0
            fillRect(img, cx - 14, cy.toInt() - 10 + flap, 5, 12, natural(70, 62, 96), 0.75f)
            fillRect(img, cx + 9, cy.toInt() - 10 + flap, 5, 12, natural(70, 62, 96), 0.55f)
            fillRect(img, cx - 6, 39, 4, 7, pal, 0.6f)
            fillRect(img, cx + 2, 39, 4, 7, pal, 0.45f)
            if (!dir.isBack) {
                img.setPixel(cx - 3, cy.toInt() - 13, eyeCol)
                if (dir != Direction8.W) img.setPixel(cx + 3, cy.toInt() - 13, eyeCol)
            }
        }
        RpgEnemyKind.SNOW_BANSHEE -> {
            val cy = 27f + bobY
            fillEllipse(img, cx.toFloat(), cy, 7.0f, 12.0f, pal)
            fillEllipse(img, cx.toFloat(), cy - 12f, 5.0f, 5.0f, pal)
            // Ice crown & flowing frost veil
            fillRect(img, cx - 5, cy.toInt() - 19, 10, 3, boneRamp, 0.95f)
            fillRect(img, cx - 9, cy.toInt() - 4, 3, 14, boneRamp, 0.75f)
            fillRect(img, cx + 6, cy.toInt() - 4, 3, 14, boneRamp, 0.60f)
            if (!dir.isBack) {
                img.setPixel(cx - 2, cy.toInt() - 12, PaletteRamp.rgba(120, 232, 255))
                if (dir != Direction8.W) img.setPixel(cx + 2, cy.toInt() - 12, PaletteRamp.rgba(120, 232, 255))
            }
        }
        RpgEnemyKind.SWORD_MASTER -> {
            // Boss Hollow Knight: dark plate, horned greathelm, crimson cloak, greatsword
            val body = dollGen.generateCharacterFrame(
                PaperDollLoadout(
                    job = PaperDollJob.KNIGHT,
                    headgear = HeadgearKind.SKYRENDER_HELM,
                    weapon = WeaponKind.KNIGHT_SWORD,
                    shield = ShieldKind.DAWNBRAND_SHIELD,
                    torsoStyle = TorsoStyle.SKYRENDER,
                    legsStyle = LegsStyle.GREAVES,
                    feetStyle = FeetStyle.SABATONS,
                    includeCape = true,
                    attachments = listOf(AttachmentKind.CAPE, AttachmentKind.HORNS, AttachmentKind.SPIKED_PAULDRONS, AttachmentKind.SHADOW_MIST),
                    theme = PaperDollTheme(
                        ancestry = BodyAncestry.UNDEAD,
                        outfitPalette = PalettePresets.ABYSSAL_OBSIDIAN,
                        accentPalette = PalettePresets.LACQUER_RED,
                        secondaryPalette = PalettePresets.DARK_IRON,
                        auraPalette = PalettePresets.RIFT_CRIMSON,
                        proportions = PaperDollProportions.RMXP_32X48,
                        style = PixelStyle.MORGANA
                    )
                ),
                dir, action, frameIndex, includeShadow = false
            )
            return body
        }
    }

    return applyActionPose(img, view, action, phase, pal)
}

/**
 * Gives every monster the same readable action poses without redrawing it: an attack winds back and squashes (frame 0),
 * strikes forward with a stretch and a slash arc (frame 1), follows through (2) and recovers (3); a hurt frame recoils
 * and squashes; a cast rises with a ground ring and orbiting sparkles. "Forward" is toward the camera, away from it
 * (back view) or to the left (side view, mirrored for right).
 */
internal fun RpgSpriteGenerator.applyActionPose(src: TileImage, view: MonsterArt.View, action: PaperDollAction, phase: Int, pal: PaletteRamp): TileImage {
    val fx = if (view == MonsterArt.View.SIDE) -1 else 0
    val fy = when (view) { MonsterArt.View.FRONT -> 1; MonsterArt.View.BACK -> -1; else -> 0 }
    var step = 0
    var stretch = 1f
    when (action) {
        PaperDollAction.SLASH, PaperDollAction.THRUST, PaperDollAction.SHOOT, PaperDollAction.HARVEST -> when (phase) {
            0 -> { step = -2; stretch = 0.93f }
            1 -> { step = 4; stretch = 1.07f }
            2 -> { step = 2 }
            else -> Unit
        }
        PaperDollAction.HURT -> if (phase == 0) { step = -3; stretch = 0.92f } else { step = -1 }
        else -> Unit
    }
    val out = if (step == 0 && stretch == 1f) src else poseTransform(src, fx * step, (fy * step) / 2, stretch)
    val striking = action == PaperDollAction.SLASH || action == PaperDollAction.THRUST || action == PaperDollAction.HARVEST
    if (striking && (phase == 1 || phase == 2)) {
        val (a0, a1) = when (view) {
            MonsterArt.View.FRONT -> 20.0 to 160.0
            MonsterArt.View.BACK -> 200.0 to 340.0
            MonsterArt.View.SIDE -> 110.0 to 250.0
        }
        val white = PaletteRamp.rgba(255, 255, 255)
        drawArc(out, 16f, 30f, if (phase == 1) 14f else 12f, a0, a1, if (phase == 1) white else pal.highlight)
        if (phase == 1) drawArc(out, 16f, 30f, 12.5f, a0 + 10, a1 - 10, pal.highlight)
    } else if (action == PaperDollAction.CAST && (phase == 1 || phase == 2)) {
        val glow = pal.highlight
        val ring = (glow and 0xFFFFFF00.toInt()) or 150
        for (i in 0 until 24) {
            val a = Math.PI * 2 * i / 24
            out.drawPixel((16 + kotlin.math.cos(a) * 11).toInt().coerceIn(0, 31), (44 + kotlin.math.sin(a) * 2.6).toInt().coerceIn(0, 47), ring)
        }
        for (i in 0 until 6) {
            val a = Math.PI * 2 * i / 6 + phase * 0.5
            val sx = (16 + kotlin.math.cos(a) * 13).toInt().coerceIn(2, 29)
            val sy = (26 + kotlin.math.sin(a) * 15).toInt().coerceIn(2, 45)
            out.setPixel(sx, sy, PaletteRamp.rgba(255, 255, 255))
            out.drawPixel(sx - 1, sy, ring); out.drawPixel(sx + 1, sy, ring)
            out.drawPixel(sx, sy - 1, ring); out.drawPixel(sx, sy + 1, ring)
        }
    }
    return out
}

/** Moves [src] by ([dx], [dy]) and stretches it vertically by [sy] about the ground line (y = 44). */
internal fun RpgSpriteGenerator.poseTransform(src: TileImage, dx: Int, dy: Int, sy: Float): TileImage {
    val out = TileImage(src.width, src.height)
    for (y in 0 until src.height) {
        val srcY = Math.round(44f + (y - dy - 44f) / sy)
        if (srcY !in 0 until src.height) continue
        for (x in 0 until src.width) {
            val srcX = x - dx
            if (srcX in 0 until src.width) out.setPixel(x, y, src.getPixel(srcX, srcY))
        }
    }
    return out
}

internal fun RpgSpriteGenerator.drawArc(img: TileImage, cx: Float, cy: Float, r: Float, fromDeg: Double, toDeg: Double, color: Int) {
    var d = fromDeg
    while (d <= toDeg) {
        val a = Math.toRadians(d)
        val x = (cx + kotlin.math.cos(a) * r).toInt()
        val y = (cy + kotlin.math.sin(a) * r).toInt()
        if (x in 1..30 && y in 1..46) img.setPixel(x, y, color)
        d += 4.0
    }
}

/** A rounded limb or plate: lit on the left, corners clipped, dithered like the tree canopy. */
internal fun RpgSpriteGenerator.fillRect(img: TileImage, x0: Int, y0: Int, w: Int, h: Int, pal: PaletteRamp, tone: Float) {
    for (y in y0 until y0 + h) {
        for (x in x0 until x0 + w) {
            val cornerX = x == x0 || x == x0 + w - 1
            val cornerY = y == y0 || y == y0 + h - 1
            if (w >= 3 && h >= 3 && cornerX && cornerY) continue
            val nx = if (w <= 1) 0f else ((x - x0).toFloat() / (w - 1)) * 2f - 1f
            val ny = if (h <= 1) 0f else ((y - y0).toFloat() / (h - 1)) * 2f - 1f
            val t = (tone + 0.12f - nx * 0.16f - ny * 0.08f).coerceIn(0.08f, 0.98f)
            img.setPixel(x.coerceIn(1, 30), y.coerceIn(1, 46), PixelDither.sampleDithered(pal, t, x, y, 4, 0.14f))
        }
    }
}

/** A rounded volume lit from the upper left: sphere shading, dithered, so it reads as a body and not a flat disc. */
internal fun RpgSpriteGenerator.fillEllipse(img: TileImage, cx: Float, cy: Float, rx: Float, ry: Float, pal: PaletteRamp) {
    for (y in (cy - ry).toInt().coerceAtLeast(1)..(cy + ry).toInt().coerceAtMost(46)) {
        for (x in (cx - rx).toInt().coerceAtLeast(1)..(cx + rx).toInt().coerceAtMost(30)) {
            val dx = (x + 0.5f - cx) / rx
            val dy = (y + 0.5f - cy) / ry
            val d2 = dx * dx + dy * dy
            if (d2 <= 1f) {
                val z = kotlin.math.sqrt(1f - d2)
                val light = (-dx * 0.42f - dy * 0.52f + z * 0.74f).coerceIn(0f, 1f)
                val t = (0.16f + light * 0.80f).coerceIn(0.08f, 0.98f)
                img.setPixel(x, y, PixelDither.sampleDithered(pal, t, x, y, 4, 0.16f))
            }
        }
    }
}

internal fun RpgSpriteGenerator.drawShadow(img: TileImage, cx: Float, cy: Float, rx: Float, ry: Float) {
    val shadow = PaletteRamp.rgba(16, 14, 28, 110)
    for (y in (cy - ry).toInt().coerceAtLeast(0)..(cy + ry).toInt().coerceAtMost(img.height - 1)) {
        for (x in (cx - rx).toInt().coerceAtLeast(0)..(cx + rx).toInt().coerceAtMost(img.width - 1)) {
            val d = hypot((x + 0.5f - cx) / rx, (y + 0.5f - cy) / ry)
            if (d <= 1f) img.drawPixel(x, y, shadow)
        }
    }
}

internal fun RpgSpriteGenerator.composite(dst: TileImage, src: TileImage) {
    for (y in 0 until dst.height) {
        for (x in 0 until dst.width) {
            val px = src.getPixel(x, y)
            if ((px and 0xFF) != 0) dst.drawPixel(x, y, px)
        }
    }
}

internal fun RpgSpriteGenerator.mirrorX(src: TileImage): TileImage {
    val out = TileImage(src.width, src.height)
    for (y in 0 until src.height) {
        for (x in 0 until src.width) {
            out.setPixel(src.width - 1 - x, y, src.getPixel(x, y))
        }
    }
    return out
}

internal fun RpgSpriteGenerator.scaleNearest(src: TileImage, targetW: Int, targetH: Int): TileImage {
    val out = TileImage(targetW, targetH)
    for (y in 0 until targetH) {
        val sy = (y * src.height) / targetH
        for (x in 0 until targetW) {
            val sx = (x * src.width) / targetW
            out.setPixel(x, y, src.getPixel(sx, sy))
        }
    }
    return out
}
