package com.morgana.artgen.sprite.hero

import com.morgana.artgen.TileImage
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.floor
import kotlin.math.max

/**
 * Draws characters from a posed 3-D skeleton instead of hand-placed rectangles: limbs are tapered capsules, the torso
 * and skirts elliptic bodies, the head a ball with hair and face, each shaded in five flat tones lit from the upper left.
 * Parts are depth-tested, so arms pass in front of or behind the body by facing, and the finish adds contour lines where a
 * nearer part crosses a farther one, a dark outline and a cool rim light, so the figure reads on any ground.
 *
 * A body sheet holds the figure in its own clothes; a gear sheet (a paperdoll overlay) holds only the visible pixels of
 * one worn piece drawn on a body with the same pose, so it sits exactly on any body of the same build and height.
 */
/** Isolated neutral-tintable paperdoll layer kinds exported for `CharacterAppearanceCatalog`. */
enum class HeroAppearancePart { BASE_BODY, EYES, HAIR, TOP, BOTTOM }

object HeroRenderer {
    private const val CELL_W = 32
    private const val CELL_H = 48
    private const val GROUND_Y = 46f
    private const val BODY_LAYER = 0
    private const val GEAR_LAYER = 1
    private const val BASE_LAYER = 2
    private const val EYES_LAYER = 3
    private const val HAIR_LAYER = 4
    private const val TOP_LAYER = 5
    private const val BOTTOM_LAYER = 6

    private val NEUTRAL_TINT = 0xE8E8E8FF.toInt()
    private val NEUTRAL_TRIM = 0xC8C8C8FF.toInt()

    /** One finished cell of [look] (and only [gear] when given, cut out of the dressed figure). */
    fun frame(
        look: HeroLook, facing: HeroFacing, state: HeroState, frame: Int, frames: Int,
        gear: HeroGear? = null, cellW: Int = CELL_W, cellH: Int = CELL_H
    ): TileImage {
        val sk = Skeleton(look)
        val pose = HeroPoser.pose(sk, look.attack, state, frame, frames)
        val scale = cellH / 48f
        val groundY = cellH - 2f * scale
        val c = HeroCanvas(cellW, cellH, View(facing, cellW / 2f, groundY, scale))
        c.currentLayer = BODY_LAYER
        drawBody(c, sk, look, pose)
        if (gear != null) {
            c.currentLayer = GEAR_LAYER
            drawGear(c, sk, pose, gear)
            return c.finish(setOf(GEAR_LAYER))
        }
        return c.finish(setOf(BODY_LAYER))
    }

    /** One depth-occluded, neutral-gray tintable appearance layer cell for [part]. */
    fun appearanceFrame(
        look: HeroLook, part: HeroAppearancePart, facing: HeroFacing, state: HeroState, frame: Int, frames: Int,
        cellW: Int = CELL_W, cellH: Int = CELL_H
    ): TileImage {
        val sk = Skeleton(look)
        val pose = HeroPoser.pose(sk, look.attack, state, frame, frames)
        val scale = cellH / 48f
        val groundY = cellH - 2f * scale
        val c = HeroCanvas(cellW, cellH, View(facing, cellW / 2f, groundY, scale))
        val targetLayer = when (part) {
            HeroAppearancePart.BASE_BODY -> BASE_LAYER
            HeroAppearancePart.EYES -> EYES_LAYER
            HeroAppearancePart.HAIR -> HAIR_LAYER
            HeroAppearancePart.TOP -> TOP_LAYER
            HeroAppearancePart.BOTTOM -> BOTTOM_LAYER
        }
        drawAppearanceScene(c, sk, look, pose, part)
        return c.finish(setOf(targetLayer))
    }

    /** A full 23x4-style tintable appearance layer sheet for [part]. */
    fun appearanceSheet(
        look: HeroLook, part: HeroAppearancePart, frames: Map<HeroState, Int>,
        cellW: Int = CELL_W, cellH: Int = CELL_H
    ): TileImage {
        val total = HeroState.entries.sumOf { frames[it] ?: 0 }
        val out = TileImage(cellW * total, cellH * 4)
        for (facing in HeroFacing.entries) {
            var col = 0
            for (state in HeroState.entries) {
                val n = frames[state] ?: 0
                for (f in 0 until n) {
                    val cell = appearanceFrame(look, part, facing, state, f, n, cellW, cellH)
                    out.drawImage(cell, 0, 0, cellW, cellH, col * cellW, facing.ordinal * cellH)
                    col++
                }
            }
        }
        return out
    }

    private fun drawAppearanceScene(c: HeroCanvas, sk: Skeleton, look: HeroLook, pose: Pose, part: HeroAppearancePart) {
        val neutralSkin = Mat.of(NEUTRAL_TINT, spread = 0.20f)
        val neutralGarment = Mat.of(NEUTRAL_TINT, spread = 0.26f)
        val neutralTrim = Mat.of(NEUTRAL_TRIM, spread = 0.20f)
        val neutralShoes = Mat.of(0x52463EFF, spread = 0.18f)

        // Base body occluder (visible only when exporting BASE_BODY).
        c.currentLayer = BASE_LAYER
        for (i in 0..1) {
            c.capsule(pose.hipJoint[i], pose.knee[i], sk.thighR, sk.shinR + 0.15f, neutralSkin)
            c.capsule(pose.knee[i], pose.ankle[i], sk.shinR, sk.shinR - 0.25f, neutralSkin)
            foot(c, pose, i, sk.shinR - 0.2f, if (part == HeroAppearancePart.BASE_BODY) neutralShoes else neutralSkin)
        }
        c.trunk(hips(sk, pose, 0f), neutralSkin)
        for (i in 0..1) arm(c, sk, pose, i, neutralSkin, neutralSkin, neutralSkin, neutralSkin, false, false)
        c.trunk(torso(sk, pose, 0f), neutralSkin)
        c.capsule(pose.chest + V3(0f, -1f, 0f), pose.head + V3(0f, -sk.headR + 0.5f, -0.3f), 1.5f, 1.4f, neutralSkin)
        val hp = c.newPart()
        c.ellipsoid(pose.head, sk.headR * 0.92f, sk.headR * 1.06f, sk.headR * 0.94f, neutralSkin, hp, chinTaper = 0.22f)

        // Eyes layer.
        if (part == HeroAppearancePart.EYES) {
            c.currentLayer = EYES_LAYER
            drawEyes(c, pose.head, neutralSkin, NEUTRAL_TINT, hp, eyeLayer = EYES_LAYER)
            return
        }

        // Bottom layer.
        if (part == HeroAppearancePart.BOTTOM) {
            c.currentLayer = BOTTOM_LAYER
            val grow = 0.28f
            for (i in 0..1) {
                when (look.bottom) {
                    BottomStyle.TROUSERS -> {
                        c.capsule(pose.hipJoint[i], pose.knee[i], sk.thighR + grow, sk.shinR + 0.15f + grow, neutralGarment)
                        c.capsule(pose.knee[i], pose.ankle[i], sk.shinR + grow, sk.shinR - 0.2f + grow, neutralGarment)
                    }
                    BottomStyle.SHORTS -> {
                        c.capsule(pose.hipJoint[i], pose.knee[i], sk.thighR + grow, sk.shinR + 0.15f + grow, neutralGarment)
                    }
                    BottomStyle.SKIRT -> {}
                }
            }
            c.trunk(hips(sk, pose, grow), neutralGarment)
            if (look.bottom == BottomStyle.SKIRT) {
                c.trunk(skirt(sk, pose, sk.hipY + 0.5f, 6.5f, 1.2f, 2.4f), neutralGarment, depthBias = 2f)
            }
            return
        }

        // Top layer.
        if (part == HeroAppearancePart.TOP) {
            c.currentLayer = TOP_LAYER
            drawTopStyle(c, sk, look, pose, neutralGarment, neutralTrim, neutralSkin, drawUnderArms = false)
            return
        }

        // Hair layer.
        if (part == HeroAppearancePart.HAIR) {
            c.currentLayer = HAIR_LAYER
            hair(c, sk, look.copy(hairColor = NEUTRAL_TINT), pose)
        }
    }

    /** A whole sheet: rows down, left, right, up; columns the states in engine order with [frames] each. */
    fun sheet(
        look: HeroLook, frames: Map<HeroState, Int>, gear: HeroGear? = null,
        cellW: Int = CELL_W, cellH: Int = CELL_H
    ): TileImage {
        val total = HeroState.entries.sumOf { frames[it] ?: 0 }
        val out = TileImage(cellW * total, cellH * 4)
        for (facing in HeroFacing.entries) {
            var col = 0
            for (state in HeroState.entries) {
                val n = frames[state] ?: 0
                for (f in 0 until n) {
                    val cell = frame(look, facing, state, f, n, gear, cellW, cellH)
                    out.drawImage(cell, 0, 0, cellW, cellH, col * cellW, facing.ordinal * cellH)
                    col++
                }
            }
        }
        return out
    }

    // ---- the body ------------------------------------------------------------------------------------------------

    private fun drawBody(c: HeroCanvas, sk: Skeleton, look: HeroLook, pose: Pose) {
        val skin = Mat.of(look.skin, spread = 0.26f)
        val top = Mat.of(look.topColor)
        val trim = Mat.of(look.trim)
        val bottom = Mat.of(look.bottomColor)
        val shoes = Mat.of(look.shoes)
        val belt = Mat.of(look.belt)
        val acc = Mat.of(look.accessoryColor)

        if (look.accessory == AccessoryStyle.CAPE) cape(c, sk, pose, acc, trim)
        // Legs and feet.
        for (i in 0..1) {
            val upperLeg = if (look.bottom == BottomStyle.SKIRT) bottom else bottom
            val lowerLeg = if (look.bottom == BottomStyle.SKIRT || look.bottom == BottomStyle.SHORTS) skin else bottom
            c.capsule(pose.hipJoint[i], pose.knee[i], sk.thighR, sk.shinR + 0.15f, upperLeg)
            c.capsule(pose.knee[i], pose.ankle[i], sk.shinR, sk.shinR - 0.25f, lowerLeg)
            foot(c, pose, i, sk.shinR - 0.2f, shoes)
        }
        // Hips.
        c.trunk(hips(sk, pose, 0f), bottom)
        if (look.bottom == BottomStyle.SKIRT) c.trunk(skirt(sk, pose, sk.hipY + 0.5f, 6.5f, 1.2f, 2.4f), bottom, depthBias = 2f)
        // Arms (drawn before and after the torso is decided by depth, not order).
        val sleeve = if (look.top == TopStyle.VEST || look.top == TopStyle.SUNDRESS) skin else top
        val cuff = if (look.top == TopStyle.VEST || look.top == TopStyle.SUNDRESS) skin else trim
        for (i in 0..1) arm(c, sk, pose, i, sleeve, if (look.top == TopStyle.ROBE || look.top == TopStyle.SWEATER) top else skin, cuff, skin, look.top == TopStyle.ROBE, look.top != TopStyle.VEST && look.top != TopStyle.SUNDRESS)
        // Torso with belt, buckle, and collar.
        val beltY = sk.hipY + 0.9f
        if (look.top in setOf(TopStyle.SWEATER, TopStyle.OVERALLS, TopStyle.SUNDRESS)) {
            drawTopStyle(c, sk, look, pose, top, trim, skin, drawUnderArms = true)
        } else {
            c.trunk(torso(sk, pose, 0f), top) { x, y, z ->
                when {
                    y in beltY - 0.6f..beltY + 0.7f && look.top != TopStyle.ROBE -> if (z > 0.82f && abs(x) < 0.16f) trim else belt
                    look.top == TopStyle.VEST && y > sk.shoulderY - 3.5f && z > 0.3f && abs(x) < 0.45f -> skin
                    (look.top == TopStyle.SHIRT || look.top == TopStyle.TUNIC) && y > sk.shoulderY - 1.6f && z > 0.4f && abs(x) < 0.32f -> skin
                    look.top == TopStyle.ROBE && z > 0.75f && abs(x) < 0.16f -> trim
                    else -> top
                }
            }
            if (look.top == TopStyle.TUNIC) c.trunk(skirt(sk, pose, sk.hipY + 0.2f, sk.hipY - 5f, 1.3f, 2.2f), top) { _, y, _ -> if (y < sk.hipY - 4.2f) trim else top }
            if (look.top == TopStyle.ROBE) c.trunk(skirt(sk, pose, sk.hipY + 0.6f, 1.0f, 1.4f, 3.6f), top, depthBias = 3f) { x, y, z -> if (y < 2.2f || (z > 0.8f && abs(x) < 0.16f)) trim else top }
        }
        when (look.accessory) {
            AccessoryStyle.SCARF -> scarf(c, sk, pose, acc)
            AccessoryStyle.SATCHEL -> satchel(c, sk, pose, acc, belt)
            AccessoryStyle.APRON -> c.trunk(skirt(sk, pose, sk.hipY + 3.5f, sk.hipY - 6f, 0.9f, 1.4f, front = 0.6f), acc) { _, _, z -> if (z > 0.05f) acc else null }
            else -> {}
        }
        // Neck and head.
        c.capsule(pose.chest + V3(0f, -1f, 0f), pose.head + V3(0f, -sk.headR + 0.5f, -0.3f), 1.5f, 1.4f, skin)
        head(c, sk, look, pose, skin)
    }

    private fun foot(c: HeroCanvas, pose: Pose, i: Int, r: Float, m: Mat) {
        val a = pose.ankle[i]
        c.capsule(a + V3(0f, 0.2f, -0.4f), a + V3(0f, -0.35f, 2.1f), r + 0.1f, r - 0.1f, m)
    }

    private fun arm(c: HeroCanvas, sk: Skeleton, pose: Pose, i: Int, upper: Mat, fore: Mat, cuff: Mat, skin: Mat, wide: Boolean, cuffed: Boolean) {
        c.capsule(pose.shoulder[i], pose.elbow[i], sk.armR + 0.2f, sk.armR, upper)
        val wrist = pose.hand[i] - (pose.hand[i] - pose.elbow[i]).norm() * 0.5f
        c.capsule(pose.elbow[i], wrist, sk.armR, if (wide) sk.armR + 1.1f else sk.armR - 0.1f, fore)
        if (cuffed && !wide) {
            c.capsule(pose.elbow[i].lerp(wrist, 0.75f), wrist, sk.armR + 0.08f, sk.armR + 0.12f, cuff)
        }
        c.sphere(pose.hand[i] + (pose.hand[i] - pose.elbow[i]).norm() * 0.5f, sk.armR - 0.05f, skin)
    }

    internal fun hips(sk: Skeleton, pose: Pose, grow: Float): List<TrunkRow> {
        val a = pose.hip + V3(0f, -2.6f, 0f)
        return listOf(
            TrunkRow(a.y, a, sk.hipHalf + 1.5f + grow, sk.torsoD - 0.3f + grow),
            TrunkRow(pose.hip.y + 1.5f, pose.hip + V3(0f, 1.5f, 0f), sk.hipHalf + 1.8f + grow, sk.torsoD + grow)
        )
    }

    internal fun torso(sk: Skeleton, pose: Pose, grow: Float, from: Float = -1.5f): List<TrunkRow> {
        val rows = ArrayList<TrunkRow>()
        val y0 = sk.hipY + from
        val y1 = sk.shoulderY + 1.2f
        val steps = 6
        for (s in 0..steps) {
            val t = s.toFloat() / steps
            val ly = y0 + (y1 - y0) * t
            val tc = ((ly - sk.hipY) / (sk.shoulderY - sk.hipY)).coerceIn(0f, 1f)
            // Rows are keyed by the posed height, so a lowered body (a crouch) or a breath moves the torso with it.
            val posedY = ly + (pose.hip.y - sk.hipY) + ((pose.chest.y - pose.hip.y) - (sk.shoulderY - sk.hipY)) * tc
            val center = pose.hip.lerp(pose.chest, tc).copy(y = posedY)
            val d = sk.torsoD * (if (t > 0.5f) 1.05f else 0.95f)
            rows += TrunkRow(posedY, center, sk.torsoHalfWidth(ly) + grow, d + grow)
        }
        return rows
    }

    /** A cone hanging from [topY] to [bottomY], [flareTop] / [flareBottom] wider than the hips, swinging with the stride. */
    internal fun skirt(sk: Skeleton, pose: Pose, topY: Float, bottomY: Float, flareTop: Float, flareBottom: Float, front: Float = 1f): List<TrunkRow> {
        val dy = pose.hip.y - sk.hipY
        val topC = pose.hip.copy(y = topY + dy)
        val botC = V3(pose.hip.x, bottomY + max(0f, dy * 0.4f), pose.hip.z + pose.stride * 0.35f)
        return listOf(
            TrunkRow(botC.y, botC, sk.hipHalf + 1.6f + flareBottom, (sk.torsoD + flareBottom * 0.8f) * front),
            TrunkRow(topC.y, topC, sk.hipHalf + 1.6f + flareTop, (sk.torsoD + flareTop * 0.5f) * front)
        )
    }

    private fun drawTopStyle(
        c: HeroCanvas, sk: Skeleton, look: HeroLook, pose: Pose,
        top: Mat, trim: Mat, skin: Mat, drawUnderArms: Boolean
    ) {
        val grow = if (drawUnderArms) 0f else 0.32f
        val p = c.newPart()
        when (look.top) {
            TopStyle.SWEATER -> {
                for (i in 0..1) {
                    val wrist = pose.hand[i] - (pose.hand[i] - pose.elbow[i]).norm() * 0.45f
                    c.capsule(pose.shoulder[i], pose.elbow[i], sk.armR + 0.45f + grow * 0.5f, sk.armR + 0.4f + grow * 0.5f, top, p)
                    c.capsule(pose.elbow[i], wrist, sk.armR + 0.4f + grow * 0.5f, sk.armR + 0.45f + grow * 0.5f, top, p)
                    c.capsule(pose.elbow[i].lerp(wrist, 0.72f), wrist, sk.armR + 0.55f + grow * 0.5f, sk.armR + 0.55f + grow * 0.5f, trim, p)
                }
                c.trunk(torso(sk, pose, 0.3f + grow), top, p) { x, y, _ ->
                    when {
                        y < sk.hipY + 1.1f || y > sk.shoulderY - 0.8f -> trim
                        (abs(x) < 0.25f || kotlin.math.abs((y * 0.7f).toInt() % 3) == 0) && y < sk.shoulderY - 1.5f -> top
                        else -> top
                    }
                }
            }
            TopStyle.OVERALLS -> {
                c.trunk(torso(sk, pose, 0.28f + grow), top, p) { x, y, z ->
                    when {
                        y < sk.hipY + 3.2f -> top
                        z > 0.25f && abs(x) < 0.58f && y < sk.shoulderY - 2.0f -> if (y in sk.hipY + 4.4f..sk.hipY + 5.6f && abs(x) < 0.34f) trim else top
                        z > 0.1f && abs(x) in 0.42f..0.64f -> top
                        else -> null
                    }
                }
                c.trunk(hips(sk, pose, 0.28f + grow), top, p)
                for (i in 0..1) {
                    c.capsule(pose.hipJoint[i], pose.knee[i], sk.thighR + 0.32f + grow * 0.5f, sk.shinR + 0.3f + grow * 0.5f, top, p)
                }
            }
            TopStyle.SUNDRESS -> {
                c.trunk(torso(sk, pose, 0.25f + grow), top, p) { x, y, z ->
                    when {
                        y > sk.shoulderY - 2.2f && z > 0.2f && abs(x) < 0.42f -> null
                        y in sk.hipY + 0.2f..sk.hipY + 1.2f -> trim
                        else -> top
                    }
                }
                c.trunk(skirt(sk, pose, sk.hipY + 0.6f, 5.2f, 1.4f, 3.3f), top, p, depthBias = 2.5f) { _, y, _ ->
                    if (y < 6.4f) trim else top
                }
            }
            else -> {
                val sleeve = if (look.top == TopStyle.VEST) null else top
                if (sleeve != null) {
                    for (i in 0..1) {
                        val wrist = pose.hand[i] - (pose.hand[i] - pose.elbow[i]).norm() * 0.45f
                        c.capsule(pose.shoulder[i], pose.elbow[i], sk.armR + 0.35f + grow * 0.5f, sk.armR + 0.3f + grow * 0.5f, sleeve, p)
                        if (look.top == TopStyle.ROBE) {
                            c.capsule(pose.elbow[i], wrist, sk.armR + 0.35f + grow * 0.5f, sk.armR + 1.1f + grow * 0.5f, sleeve, p)
                        }
                    }
                }
                c.trunk(torso(sk, pose, grow), top, p) { x, y, z ->
                    when {
                        look.top == TopStyle.VEST && y > sk.shoulderY - 3.5f && z > 0.3f && abs(x) < 0.45f -> null
                        (look.top == TopStyle.SHIRT || look.top == TopStyle.TUNIC) && y > sk.shoulderY - 1.6f && z > 0.4f && abs(x) < 0.32f -> null
                        look.top == TopStyle.ROBE && z > 0.75f && abs(x) < 0.16f -> trim
                        else -> top
                    }
                }
                if (look.top == TopStyle.TUNIC) {
                    c.trunk(skirt(sk, pose, sk.hipY + 0.2f, sk.hipY - 5f, 1.3f, 2.2f), top, p) { _, y, _ -> if (y < sk.hipY - 4.2f) trim else top }
                }
                if (look.top == TopStyle.ROBE) {
                    c.trunk(skirt(sk, pose, sk.hipY + 0.6f, 1.0f, 1.4f, 3.6f), top, p, depthBias = 3f) { x, y, z -> if (y < 2.2f || (z > 0.8f && abs(x) < 0.16f)) trim else top }
                }
            }
        }
        if (drawUnderArms) {
            // Re-keep signature consistent; skin is already drawn under body.
            @Suppress("UNUSED_EXPRESSION") skin
        }
    }

    private fun head(c: HeroCanvas, sk: Skeleton, look: HeroLook, pose: Pose, skin: Mat) {
        val hp = c.newPart()
        val h = pose.head
        val r = sk.headR
        c.ellipsoid(h, r * 0.92f, r * 1.06f, r * 0.94f, skin, hp, chinTaper = 0.22f)
        drawEyes(c, h, skin, look.eyes, hp)
        hair(c, sk, look, pose)
    }

    private fun drawEyes(c: HeroCanvas, h: V3, skin: Mat, eyeColor: Int, hp: Int, eyeLayer: Int = -1) {
        val view = c.view
        val sc = view.scale
        val eye = Mat(intArrayOf(eyeColor, eyeColor, eyeColor, eyeColor, eyeColor))
        val dark = Mat(intArrayOf(0x1E1A26FF, 0x1E1A26FF, 0x1E1A26FF, 0x1E1A26FF, 0x1E1A26FF))
        val catch = Mat(intArrayOf(0xF4F8FFFF.toInt(), 0xF4F8FFFF.toInt(), 0xF4F8FFFF.toInt(), 0xF4F8FFFF.toInt(), 0xF4F8FFFF.toInt()))
        val hx = view.sx(h); val hy = view.sy(h)
        val ey = floor(hy + 0.4f * sc).toInt()
        when (view.facing) {
            HeroFacing.S -> {
                val lx = floor(hx - 2.3f * sc).toInt()
                val rx = floor(hx + 0.9f * sc).toInt()
                if (sc >= 1.25f) {
                    for (ex in listOf(lx, rx)) {
                        if (eyeLayer < 0) { c.detail(ex, ey - 1, skin, 0, hp); c.detail(ex + 1, ey - 1, skin, 0, hp) }
                        c.detail(ex, ey, dark, 0, hp, eyeLayer); c.detail(ex + 1, ey, dark, 0, hp, eyeLayer)
                        c.detail(ex, ey + 1, catch, 0, hp, eyeLayer); c.detail(ex + 1, ey + 1, dark, 0, hp, eyeLayer)
                        c.detail(ex, ey + 2, eye, 0, hp, eyeLayer); c.detail(ex + 1, ey + 2, eye, 0, hp, eyeLayer)
                    }
                } else {
                    for (ex in listOf(lx, rx)) {
                        if (eyeLayer < 0) { c.detail(ex, ey - 1, skin, 0, hp); c.detail(ex + 1, ey - 1, skin, 0, hp) }
                        c.detail(ex, ey, catch, 0, hp, eyeLayer); c.detail(ex + 1, ey, dark, 0, hp, eyeLayer)
                        c.detail(ex, ey + 1, eye, 0, hp, eyeLayer); c.detail(ex + 1, ey + 1, eye, 0, hp, eyeLayer)
                    }
                }
            }
            HeroFacing.E, HeroFacing.W -> {
                val dir = if (view.facing == HeroFacing.E) 1 else -1
                val ex = floor(hx + dir * 2.3f * sc).toInt()
                if (sc >= 1.25f) {
                    if (eyeLayer < 0) { c.detail(ex, ey - 1, skin, 0, hp); c.detail(ex - dir, ey - 1, skin, 0, hp) }
                    c.detail(ex, ey, dark, 0, hp, eyeLayer); c.detail(ex - dir, ey, dark, 0, hp, eyeLayer)
                    c.detail(ex, ey + 1, catch, 0, hp, eyeLayer); c.detail(ex - dir, ey + 1, dark, 0, hp, eyeLayer)
                    c.detail(ex, ey + 2, eye, 0, hp, eyeLayer); c.detail(ex - dir, ey + 2, eye, 0, hp, eyeLayer)
                } else {
                    if (eyeLayer < 0) { c.detail(ex, ey - 1, skin, 0, hp) }
                    c.detail(ex, ey, catch, 0, hp, eyeLayer); c.detail(ex - dir, ey, dark, 0, hp, eyeLayer)
                    c.detail(ex, ey + 1, eye, 0, hp, eyeLayer)
                }
            }
            HeroFacing.N -> {}
        }
    }

    private fun hair(c: HeroCanvas, sk: Skeleton, look: HeroLook, pose: Pose) {
        if (look.hair == HairStyle.BALD) return
        val m = Mat.of(look.hairColor, spread = 0.38f)
        val h = pose.head
        val r = sk.headR + 0.65f
        val p = c.newPart()
        val fringe: (V3) -> Float = when (look.hair) {
            HairStyle.BOB -> { n ->
                when {
                    n.z > 0.25f -> 0.18f + kotlin.math.sin(n.x * 9f) * 0.14f
                    abs(n.x) > 0.60f && n.y > -0.45f -> -0.45f
                    else -> -0.60f
                }
            }
            HairStyle.SWEPT -> { n ->
                when {
                    n.z > 0.25f -> 0.18f + n.x * 0.28f + kotlin.math.sin(n.x * 10f) * 0.14f
                    abs(n.x) > 0.60f && n.y > -0.45f -> -0.42f
                    else -> -0.46f
                }
            }
            HairStyle.LONG -> { n ->
                when {
                    n.z > 0.25f -> 0.20f + kotlin.math.sin(n.x * 9f) * 0.14f
                    abs(n.x) > 0.60f && n.y > -0.45f -> -0.45f
                    else -> -0.68f
                }
            }
            else -> { n -> if (n.z > 0.25f) 0.22f + kotlin.math.sin(n.x * 10f) * 0.15f else -0.40f + n.z * 0.3f }
        }
        c.ellipsoid(h + V3(0f, 0.35f, -0.15f), r * 0.96f, r * 1.04f, r * 0.98f, m, p) { n ->
            if (n.y > fringe(n) || (n.z < -0.25f && n.y > fringe(n) - 0.2f)) m else null
        }
        when (look.hair) {
            HairStyle.SWEPT -> {
                // Cheek-framing side locks + asymmetric side/back swept tufts (staying below helm crown).
                c.capsule(h + V3(-r * 0.78f, 0.5f, 1.4f), h + V3(-r * 0.92f, -3.2f, 2.0f), 1.15f, 0.35f, m, p)
                c.capsule(h + V3(r * 0.78f, 0.5f, 1.4f), h + V3(r * 0.92f, -2.8f, 2.0f), 1.1f, 0.35f, m, p)
                c.capsule(h + V3(1.2f, r * 0.45f, -0.8f), h + V3(r + 1.4f, r * 0.2f, -2.4f), 1.35f, 0.35f, m, p)
                c.capsule(h + V3(-1.4f, r * 0.35f, -1.0f), h + V3(-r - 1.2f, -0.4f, -2.6f), 1.30f, 0.35f, m, p)
                c.capsule(h + V3(1.4f, 1.4f, -r * 0.6f), h + V3(3.2f, -1.4f, -r - 1.5f), 1.25f, 0.35f, m, p)
            }
            HairStyle.SPIKY -> {
                val spikes = listOf(
                    V3(0f, r + 2.5f, -0.3f),
                    V3(-2.8f, r + 1.8f, -0.6f),
                    V3(2.8f, r + 1.8f, -0.6f),
                    V3(-4.2f, 2.0f, -1.2f),
                    V3(4.2f, 2.0f, -1.2f)
                )
                for (tip in spikes) c.capsule(h + V3(tip.x * 0.25f, r * 0.5f, -0.4f), h + tip, 1.45f, 0.3f, m, p)
            }
            HairStyle.LONG -> {
                c.capsule(h + V3(-r * 0.8f, 0.4f, 1.5f), h + V3(-r * 0.95f, -4.5f, 1.8f), 1.15f, 0.45f, m, p)
                c.capsule(h + V3(r * 0.8f, 0.4f, 1.5f), h + V3(r * 0.95f, -4.5f, 1.8f), 1.15f, 0.45f, m, p)
                c.capsule(h + V3(0f, 0f, -2.2f), h + V3(0f, -sk.headR - 5.2f, -2.5f), r - 0.6f, r - 1.3f, m, p)
            }
            HairStyle.PONYTAIL -> c.capsule(h + V3(0f, 2.4f, -r + 0.6f), h + V3(0f, -5.8f, -r - 2.2f), 1.8f, 0.95f, m, p)
            HairStyle.BUN -> c.sphere(h + V3(0f, r - 0.5f, -2.3f), 2.3f, m, p)
            HairStyle.BOB -> c.capsule(h + V3(0f, -1f, -1.5f), h + V3(0f, -sk.headR + 1.4f, -1.7f), r - 0.4f, r - 0.6f, m, p)
            HairStyle.BRAIDS -> {
                for (side in listOf(-1f, 1f)) {
                    c.capsule(h + V3(side * (r - 0.4f), 0.2f, -0.6f), h + V3(side * (r + 0.5f), -sk.headR - 3.6f, 0.4f), 1.35f, 0.85f, m, p)
                    c.sphere(h + V3(side * (r + 0.55f), -sk.headR - 4.0f, 0.5f), 0.95f, m, p)
                }
            }
            HairStyle.CURLY -> {
                val puffs = listOf(
                    V3(-r * 0.72f, 2.2f, -0.2f), V3(r * 0.72f, 2.2f, -0.2f),
                    V3(-r * 0.45f, r * 0.85f, 0.1f), V3(r * 0.45f, r * 0.85f, 0.1f),
                    V3(0f, r * 0.95f, -0.6f), V3(-r * 0.78f, -0.4f, -1.2f),
                    V3(r * 0.78f, -0.4f, -1.2f), V3(0f, 0.8f, -r * 0.75f)
                )
                for (off in puffs) c.sphere(h + off, 2.35f, m, p)
            }
            HairStyle.PIGTAILS -> {
                for (side in listOf(-1f, 1f)) {
                    c.sphere(h + V3(side * (r + 0.2f), 2.1f, -1.0f), 1.65f, m, p)
                    c.capsule(h + V3(side * (r + 0.7f), 1.6f, -1.1f), h + V3(side * (r + 1.4f), -3.2f, -0.9f), 1.45f, 0.75f, m, p)
                }
            }
            else -> {}
        }
    }

    private fun scarf(c: HeroCanvas, sk: Skeleton, pose: Pose, m: Mat) {
        val p = c.newPart()
        val neck = pose.chest + V3(0f, 0.7f, 0.3f)
        c.trunk(
            listOf(
                TrunkRow(neck.y - 1.2f, neck.copy(y = neck.y - 1.2f), 3.6f, 3.2f),
                TrunkRow(neck.y + 2.2f, neck.copy(y = neck.y + 2.2f), 2.9f, 2.7f)
            ), m, p
        )
        // Fluttering tail streaming behind the left shoulder.
        val swing = if (pose.state == HeroState.WALK || pose.state == HeroState.ATTACK) 1.9f else 0.4f
        c.capsule(neck + V3(-1.4f, 0.2f, -2.2f), neck + V3(-2.6f, -7.0f + swing, -4.2f - swing * 1.5f), 1.45f, 0.95f, m, p)
    }

    private fun cape(c: HeroCanvas, sk: Skeleton, pose: Pose, m: Mat, trim: Mat) {
        val top = pose.chest + V3(0f, 0f, -sk.torsoD - 0.4f)
        val bottom = V3(pose.hip.x, 6f, pose.hip.z - sk.torsoD - 2.2f - (if (pose.state == HeroState.WALK) 1.2f else 0f))
        c.trunk(
            listOf(TrunkRow(bottom.y, bottom, sk.shoulderHalf + 2.2f, 1.2f), TrunkRow(top.y, top, sk.shoulderHalf + 0.8f, 1.0f)), m, roundTop = false
        ) { _, y, _ -> if (y < bottom.y + 1f) trim else m }
    }

    private fun satchel(c: HeroCanvas, sk: Skeleton, pose: Pose, m: Mat, strap: Mat) {
        val side = V3(-(sk.hipHalf + 2.4f), sk.hipY + 0.5f, 0.6f) + (pose.hip - V3(0f, sk.hipY, 0f))
        c.sphere(side, 2.2f, m)
        c.capsule(pose.shoulder[0] + V3(-0.5f, 0.6f, 0.9f), side + V3(0f, 1.5f, 0.5f), 0.55f, 0.55f, strap)
    }

    // ---- gear ----------------------------------------------------------------------------------------------------

    private fun drawGear(c: HeroCanvas, sk: Skeleton, pose: Pose, g: HeroGear) {
        val shiny = g.kind in setOf(HeroGearKind.HELM, HeroGearKind.PLATE, HeroGearKind.SABATONS, HeroGearKind.CIRCLET)
        val m = Mat.of(g.color, shiny = shiny)
        val acc = Mat.of(g.accent, shiny = g.kind in setOf(HeroGearKind.HARNESS, HeroGearKind.COAT))
        val steel = Mat.of(g.color, shiny = true)
        when (g.kind) {
            HeroGearKind.DAGGER -> blade(c, pose, 0, 10.5f, 1.3f, steel, acc, g.variant)
            HeroGearKind.TWIN_DAGGERS -> {
                val dataEdge = Mat.of(0x6AF8F2FF, shiny = true)
                blade(c, pose, 0, 11.0f, 1.35f, steel, acc, g.variant, dataEdge)
                blade(c, pose, 1, 11.0f, 1.35f, steel, acc, g.variant, dataEdge)
            }
            HeroGearKind.SWORD -> blade(c, pose, 0, 12.5f, 1.25f, steel, acc, g.variant)
            HeroGearKind.GREATSWORD -> blade(c, pose, 0, 17.5f, 2.0f, steel, acc, g.variant)
            HeroGearKind.AXE -> axe(c, pose, 0, 16.5f, steel, acc, g.variant)
            HeroGearKind.STAFF -> staff(c, pose, m, acc, g.variant)
            HeroGearKind.BUCKLER -> shield(c, sk, pose, m, acc, round = true)
            HeroGearKind.TOWER_SHIELD -> shield(c, sk, pose, m, acc, round = false)
            HeroGearKind.CAP -> {
                val p = c.newPart()
                c.ellipsoid(pose.head + V3(0f, 0.35f, -0.1f), sk.headR + 0.9f, sk.headR + 0.7f, sk.headR + 0.9f, m, p) { n ->
                    if (n.y in 0.14f..0.44f && n.z > -0.85f) (if (n.z > 0.75f && n.y in 0.22f..0.36f) acc else m) else null
                }
                c.capsule(pose.head + V3(-0.6f, 0.8f, -sk.headR - 0.4f), pose.head + V3(-2.4f, -2.6f, -sk.headR - 2.4f), 0.9f, 0.35f, acc, p)
            }
            HeroGearKind.HELM -> {
                val visor = Mat.of(0x52F0EAFF, shiny = true)
                c.ellipsoid(pose.head + V3(0f, 0.25f, -0.1f), sk.headR + 1.1f, sk.headR + 1.15f, sk.headR + 1.1f, m) { n ->
                    when {
                        n.z > 0.22f && n.y < 0.28f && n.y > -0.78f && abs(n.x) < 0.76f -> null
                        n.y < -0.58f -> null
                        n.y in 0.20f..0.32f && n.z > 0.55f && abs(n.x) < 0.34f -> visor
                        abs(n.x) < 0.15f && n.y > 0.26f -> acc
                        n.y in 0.20f..0.34f && n.z > 0.35f -> acc
                        else -> m
                    }
                }
            }
            HeroGearKind.CIRCLET -> c.sphere(pose.head + V3(0f, 0.2f, 0f), sk.headR + 1.0f, m) { n ->
                if (abs(n.y - 0.36f) < 0.12f && n.z > -0.6f) (if (n.z > 0.92f && n.y > 0.3f) acc else m) else null
            }
            HeroGearKind.HOOD -> c.sphere(pose.head + V3(0f, 0.5f, -0.4f), sk.headR + 1.6f, m) { n ->
                if (n.z > 0.35f && n.y < 0.4f && abs(n.x) < 0.7f) null else if (n.z > 0.2f && n.y < 0.48f && abs(n.x) < 0.8f) acc else m
            }
            HeroGearKind.STRAW_HAT -> {
                val p = c.newPart()
                val crownY = pose.head.y + sk.headR * 0.35f
                val brimC = pose.head.copy(y = crownY)
                // Wide sunhat brim
                c.ellipsoid(brimC, sk.headR + 5.0f, 1.05f, sk.headR + 4.8f, m, p)
                // Tapered straw crown with ribbon band
                c.ellipsoid(brimC + V3(0f, 2.2f, -0.1f), sk.headR + 0.6f, 3.0f, sk.headR + 0.5f, m, p) { n ->
                    when {
                        n.y < -0.5f -> null
                        n.y in -0.35f..0.05f -> acc
                        else -> m
                    }
                }
            }
            HeroGearKind.COAT -> coat(c, sk, pose, m, acc)
            HeroGearKind.HARNESS -> harness(c, sk, pose, m, acc)
            HeroGearKind.ROBE -> robe(c, sk, pose, m, acc)
            HeroGearKind.PLATE -> plateArmour(c, sk, pose, m, acc)
            HeroGearKind.OVERALLS -> drawTopStyle(c, sk, HeroLook("gear", top = TopStyle.OVERALLS), pose, m, acc, m, drawUnderArms = false)
            HeroGearKind.SUNDRESS -> drawTopStyle(c, sk, HeroLook("gear", top = TopStyle.SUNDRESS), pose, m, acc, m, drawUnderArms = false)
            HeroGearKind.SWEATER -> drawTopStyle(c, sk, HeroLook("gear", top = TopStyle.SWEATER), pose, m, acc, m, drawUnderArms = false)
            HeroGearKind.APRON -> {
                val p = c.newPart()
                c.trunk(skirt(sk, pose, sk.hipY + 3.6f, sk.hipY - 6.0f, 0.95f, 1.55f, front = 0.7f), m, p) { x, y, z ->
                    when {
                        z <= 0.08f -> null
                        y in sk.hipY + 0.6f..sk.hipY + 1.5f -> acc
                        y < sk.hipY - 4.8f -> acc
                        abs(x) < 0.14f && y > sk.hipY + 2.0f -> acc
                        else -> m
                    }
                }
            }
            HeroGearKind.BOOTS, HeroGearKind.SABATONS -> for (i in 0..1) {
                val p = c.newPart()
                val knee = pose.knee[i]; val ankle = pose.ankle[i]
                val cuff = knee.lerp(ankle, if (g.kind == HeroGearKind.BOOTS) 0.4f else 0.15f)
                c.capsule(cuff, ankle, sk.shinR + 0.45f, sk.shinR + 0.25f, m, p)
                c.capsule(ankle + V3(0f, 0.25f, -0.5f), ankle + V3(0f, -0.35f, 2.3f), sk.shinR + 0.35f, sk.shinR + 0.05f, m, p)
                c.capsule(cuff + V3(0f, 0.3f, 0f), cuff + V3(0f, -0.4f, 0f), sk.shinR + 0.75f, sk.shinR + 0.7f, acc, p)
            }
        }
    }

    private fun blade(c: HeroCanvas, pose: Pose, i: Int, length: Float, width: Float, steel: Mat, hilt: Mat, variant: Int, edgeMat: Mat? = null) {
        val p = c.newPart()
        val hand = pose.hand[i] + (pose.hand[i] - pose.elbow[i]).norm() * 0.55f
        val d = pose.grip[i]
        val across = V3(d.z, 0f, -d.x).let { if (it.len() < 0.2f) V3(1f, 0f, 0f) else it.norm() }
        c.capsule(hand - d * 2.4f, hand + d * 0.7f, 0.8f, 0.8f, hilt, p)
        val guard = hand + d * 1.2f
        c.capsule(guard - across * (2.0f + width), guard + across * (2.0f + width), 0.85f, 0.85f, hilt, p)
        c.capsule(guard + d * 0.6f, hand + d * (1.2f + length), width, 0.35f, steel, p, bias = 0.45f)
        if (edgeMat != null) {
            val edgeOff = across * (width * 0.45f)
            c.capsule(guard + d * 1.1f + edgeOff, hand + d * (0.6f + length) + edgeOff * 0.35f, 0.35f, 0.18f, edgeMat, p, bias = 0.55f)
        }
        if (variant == 1) c.capsule(hand + d * (length * 0.45f) + across * width, hand + d * (length * 0.75f) + across * (width + 1.2f), 0.6f, 0.3f, steel, p, bias = 0.35f)
        if (pose.state == HeroState.ATTACK && (d.z > 0.35f || abs(d.x) > 0.75f)) {
            val tip = hand + d * (1.2f + length)
            val sweepDir = if (d.x < 0f) 1f else -1f
            val sweep = across * sweepDir
            val p1 = tip - d * (length * 0.12f) + sweep * (width * 1.4f) + V3(0f, 1.4f, -0.4f)
            val p2 = tip - d * (length * 0.42f) + sweep * (width * 2.8f) + V3(0f, 2.5f, -1.2f)
            val p3 = guard + d * (length * 0.25f) + sweep * (width * 3.0f) + V3(0f, 2.8f, -2.0f)
            val arcMat = Mat.of(0xE8F6FFFF.toInt(), shiny = true)
            val arcPart = c.newPart()
            c.capsule(tip - d * 0.5f, p1, 0.95f, 0.75f, arcMat, arcPart, bias = 0.65f)
            c.capsule(p1, p2, 0.75f, 0.45f, arcMat, arcPart, bias = 0.45f)
            c.capsule(p2, p3, 0.45f, 0.20f, arcMat, arcPart, bias = 0.25f)
        }
    }

    private fun axe(c: HeroCanvas, pose: Pose, i: Int, length: Float, steel: Mat, haft: Mat, variant: Int) {
        val p = c.newPart()
        val hand = pose.hand[i] + (pose.hand[i] - pose.elbow[i]).norm() * 0.55f
        val d = pose.grip[i]
        val across = V3(d.z, 0f, -d.x).let { if (it.len() < 0.2f) V3(1f, 0f, 0f) else it.norm() }
        // Long haft + pommel cap
        c.capsule(hand - d * 3.2f, hand + d * (length + 0.5f), 0.85f, 0.85f, haft, p)
        c.sphere(hand - d * 3.4f, 1.15f, steel, p)
        // Heavy crescent axe head near the tip
        val headBase = hand + d * (length - 2.6f)
        val headTip = hand + d * (length + 0.6f)
        c.capsule(headBase, headTip, 1.35f, 1.25f, steel, p, bias = 0.35f)
        c.capsule(headBase + across * 0.8f, headBase + across * 4.4f - d * 0.8f, 1.6f, 2.1f, steel, p, bias = 0.45f)
        c.capsule(headTip + across * 0.8f, headTip + across * 4.8f + d * 1.1f, 1.5f, 1.9f, steel, p, bias = 0.45f)
        c.capsule(headBase + across * 4.4f - d * 0.8f, headTip + across * 4.8f + d * 1.1f, 1.45f, 1.45f, steel, p, bias = 0.5f)
        if (variant == 1) {
            // Double-bit / spiked back edge
            c.capsule(headBase - across * 0.8f, headBase - across * 3.6f - d * 0.6f, 1.25f, 1.55f, steel, p, bias = 0.35f)
            c.capsule(headTip - across * 0.8f, headTip - across * 3.9f + d * 0.8f, 1.25f, 1.55f, steel, p, bias = 0.35f)
        }
        if (pose.state == HeroState.ATTACK && (d.z > 0.35f || abs(d.x) > 0.75f)) {
            val edge = headTip + across * 4.8f
            val sweepDir = if (d.x < 0f) 1f else -1f
            val sweep = across * sweepDir
            val p1 = edge + sweep * 2.4f + V3(0f, 1.4f, -0.4f)
            val p2 = edge - d * 4.5f + sweep * 4.4f + V3(0f, 2.5f, -1.2f)
            val arcMat = Mat.of(0xFFE6C8FF.toInt(), shiny = true)
            val arcPart = c.newPart()
            c.capsule(edge, p1, 1.1f, 0.75f, arcMat, arcPart, bias = 0.65f)
            c.capsule(p1, p2, 0.75f, 0.3f, arcMat, arcPart, bias = 0.35f)
        }
    }

    private fun staff(c: HeroCanvas, pose: Pose, wood: Mat, accent: Mat, variant: Int) {
        val p = c.newPart()
        val hand = pose.hand[0]
        val g = pose.grip[0]
        // A staff stands with its head up whatever way a blade would point; it only levels out in a thrust.
        val d = if (g.y < 0.2f && pose.state != HeroState.ATTACK) V3(0.12f, 1f, 0.18f).norm() else if (g.y < 0f) g * -1f else g
        val butt = hand - d * 8f
        val tip = hand + d * 13.5f
        c.capsule(butt, tip, 0.85f, 0.85f, wood, p)
        if (variant == 1) {
            c.capsule(tip - d * 1.6f, tip + d * 1.3f, 1.8f, 1.8f, accent, p)
            c.sphere(tip + d * 2.9f, 2.1f, Mat.of(0xF0F4FFFF.toInt(), shiny = true), p, bias = 0.35f)
        } else {
            c.sphere(tip + d * 1.4f, 2.3f, accent, p, bias = 0.2f)
            c.capsule(tip - d * 0.9f, tip + d * 0.5f, 1.45f, 1.45f, wood, p)
        }
        if (pose.state == HeroState.ATTACK && d.z > 0.5f) {
            val burstCenter = tip + d * (if (variant == 1) 3.4f else 2.2f)
            val fullExt = hand.z > 5.8f
            val flashMat = Mat.of(0xEAF8FFFF.toInt(), shiny = true)
            val bp = c.newPart()
            c.sphere(burstCenter, if (fullExt) 2.5f else 1.8f, flashMat, bp, bias = 0.7f)
            val r = if (fullExt) 3.8f else 2.7f
            c.capsule(burstCenter - V3(r, 0f, 0f), burstCenter + V3(r, 0f, 0f), 0.55f, 0.55f, accent, bp, bias = 0.5f)
            c.capsule(burstCenter - V3(0f, r, 0f), burstCenter + V3(0f, r, 0f), 0.55f, 0.55f, accent, bp, bias = 0.5f)
        }
    }

    private fun shield(c: HeroCanvas, sk: Skeleton, pose: Pose, m: Mat, rim: Mat, round: Boolean) {
        val fore = pose.elbow[1].lerp(pose.hand[1], 0.6f)
        val out = V3(-1f, 0f, 0.55f).norm()
        val center = fore + out * 1.6f
        if (round) c.plate(center, out, m, rim, radius = 3.6f) else c.plate(center + V3(0f, 0.5f, 0f), out, m, rim, halfW = 3.4f, halfH = 5.6f)
        c.sphere(center + out * 0.8f, 0.9f, rim)
    }

    private fun coat(c: HeroCanvas, sk: Skeleton, pose: Pose, m: Mat, acc: Mat) {
        val p = c.newPart()
        for (i in 0..1) {
            c.capsule(pose.shoulder[i], pose.elbow[i], sk.armR + 0.75f, sk.armR + 0.5f, m, p)
            val wrist = pose.hand[i] - (pose.hand[i] - pose.elbow[i]).norm() * 0.5f
            c.capsule(pose.elbow[i], wrist, sk.armR + 0.5f, sk.armR + 0.6f, m, p)
            // Flared fingerless gauntlet cuffs.
            c.capsule(pose.elbow[i].lerp(wrist, 0.65f), wrist, sk.armR + 0.85f, sk.armR + 0.95f, acc, c.newPart())
        }
        // Asymmetric left-shoulder guard/mantle cap.
        c.sphere(pose.shoulder[1] + V3(-0.7f, 0.65f, 0f), 2.35f, acc, c.newPart()) { n -> if (n.y > -0.2f) acc else null }
        // Cropped jacket with open V-front showing dark under-shirt, belt, and scarf.
        c.trunk(torso(sk, pose, 0.55f), m, p) { x, y, z ->
            when {
                z > 0.38f && abs(x) < 0.36f && y > sk.hipY + 1.2f -> null
                z > 0.32f && abs(x) in 0.36f..0.54f && y > sk.hipY + 1.2f -> acc
                y < sk.hipY + 0.8f -> acc
                else -> m
            }
        }
        // High upturned collar around the neck/chin.
        val collar = pose.chest
        c.trunk(
            listOf(
                TrunkRow(sk.shoulderY - 0.5f, collar.copy(y = sk.shoulderY - 0.5f), sk.shoulderHalf - 0.4f, sk.torsoD + 0.4f),
                TrunkRow(sk.shoulderY + 2.6f, collar.copy(y = sk.shoulderY + 2.6f), sk.shoulderHalf - 0.2f, sk.torsoD + 0.7f)
            ), m, c.newPart(), roundTop = false
        ) { x, y, z ->
            when {
                z > 0.4f && abs(x) < 0.48f -> null
                y > sk.shoulderY + 1.8f -> acc
                else -> m
            }
        }
        // Short, split, asymmetric coat tails so legs and boots stay distinct.
        c.trunk(skirt(sk, pose, sk.hipY + 0.8f, sk.hipY - 5.5f, 1.5f, 2.8f), m, p, roundTop = false) { x, y, z ->
            when {
                z > 0.05f && abs(x) < 0.78f -> null
                x < -0.15f && y < sk.hipY - 3.6f -> null
                y < sk.hipY - 4.2f -> acc
                else -> m
            }
        }
    }

    private fun harness(c: HeroCanvas, sk: Skeleton, pose: Pose, leather: Mat, metal: Mat) {
        val p = c.newPart()
        // Crossed straps and a broad belt over the body's own shirt.
        c.trunk(torso(sk, pose, 0.35f), leather, p) { x, y, z ->
            val v = (y - sk.hipY) / (sk.shoulderY - sk.hipY)
            when {
                y in sk.hipY - 0.2f..sk.hipY + 2.2f -> if (z > 0.82f && abs(x) < 0.22f) metal else leather
                abs(x - (v * 1.6f - 0.8f)) < 0.24f || abs(x + (v * 1.6f - 0.8f)) < 0.24f -> leather
                else -> null
            }
        }
        // Heavy pauldrons give the wide silhouette.
        for (i in 0..1) {
            c.sphere(pose.shoulder[i] + V3(if (i == 0) 0.9f else -0.9f, 0.8f, 0f), 3.1f, metal, c.newPart()) { n ->
                if (n.y > -0.25f) (if (n.y < 0.0f) leather else metal) else null
            }
            c.capsule(pose.elbow[i].lerp(pose.hand[i], 0.25f), pose.elbow[i].lerp(pose.hand[i], 0.85f), sk.armR + 0.55f, sk.armR + 0.5f, leather, c.newPart())
        }
    }

    private fun robe(c: HeroCanvas, sk: Skeleton, pose: Pose, m: Mat, acc: Mat) {
        val p = c.newPart()
        for (i in 0..1) {
            c.capsule(pose.shoulder[i], pose.elbow[i], sk.armR + 0.7f, sk.armR + 0.7f, m, p)
            val wrist = pose.hand[i] - (pose.hand[i] - pose.elbow[i]).norm() * 0.4f
            c.capsule(pose.elbow[i], wrist, sk.armR + 0.7f, sk.armR + 1.9f, m, p)
            c.capsule(pose.elbow[i].lerp(wrist, 0.78f), wrist, sk.armR + 1.6f, sk.armR + 1.95f, acc, p)
        }
        c.trunk(torso(sk, pose, 0.5f), m, p) { x, y, z ->
            when {
                y > sk.shoulderY - 1.2f && z > 0.55f && abs(x) < 0.24f -> null
                y in sk.hipY - 0.4f..sk.hipY + 1.2f -> acc
                z > 0.7f && abs(x) < 0.17f -> acc
                else -> m
            }
        }
        c.trunk(skirt(sk, pose, sk.hipY + 1f, 0.6f, 1.7f, 4.2f), m, p, roundTop = false, depthBias = 3f) { x, y, z -> if (y < 1.8f || (z > 0.8f && abs(x) < 0.17f)) acc else m }
        // A short mantle over the shoulders.
        val mantle = pose.chest
        c.trunk(
            listOf(
                TrunkRow(mantle.y - 4f, mantle.copy(y = mantle.y - 4f), sk.shoulderHalf + 2.1f, sk.torsoD + 1.4f),
                TrunkRow(mantle.y + 1.6f, mantle.copy(y = mantle.y + 1.6f), sk.shoulderHalf - 0.3f, sk.torsoD + 0.6f)
            ), acc, c.newPart()
        ) { _, y, _ -> if (y < mantle.y - 3.2f) m else acc }
    }

    private fun plateArmour(c: HeroCanvas, sk: Skeleton, pose: Pose, m: Mat, acc: Mat) {
        val p = c.newPart()
        c.trunk(torso(sk, pose, 0.7f), m, p) { x, y, z ->
            if (y in sk.hipY + 0.4f..sk.hipY + 1.6f) acc else if (z > 0.9f && abs(x) < 0.14f && y > sk.hipY + 3f) acc else m
        }
        c.trunk(skirt(sk, pose, sk.hipY + 0.6f, sk.hipY - 4.5f, 1.2f, 1.9f), m, c.newPart(), roundTop = false) { x, y, _ ->
            if (y < sk.hipY - 3.6f) acc else if (abs(x) < 0.08f) null else m
        }
        for (i in 0..1) c.sphere(pose.shoulder[i] + V3(if (i == 0) 0.8f else -0.8f, 0.9f, 0f), 3.3f, m, c.newPart()) { n -> if (n.y > -0.2f) (if (n.y < 0.05f) acc else m) else null }
    }
}
