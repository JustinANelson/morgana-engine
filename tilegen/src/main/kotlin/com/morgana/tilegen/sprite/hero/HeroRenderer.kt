package com.morgana.tilegen.sprite.hero

import com.morgana.tilegen.TileImage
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
object HeroRenderer {
    private const val CELL_W = 32
    private const val CELL_H = 48
    private const val GROUND_Y = 46f
    private const val BODY_LAYER = 0
    private const val GEAR_LAYER = 1

    /** One finished cell of [look] (and only [gear] when given, cut out of the dressed figure). */
    fun frame(look: HeroLook, facing: HeroFacing, state: HeroState, frame: Int, frames: Int, gear: HeroGear? = null): TileImage {
        val sk = Skeleton(look)
        val pose = HeroPoser.pose(sk, look.attack, state, frame, frames)
        val c = HeroCanvas(CELL_W, CELL_H, View(facing, CELL_W / 2f, GROUND_Y))
        c.currentLayer = BODY_LAYER
        drawBody(c, sk, look, pose)
        if (gear != null) {
            c.currentLayer = GEAR_LAYER
            drawGear(c, sk, pose, gear)
            return c.finish(setOf(GEAR_LAYER))
        }
        return c.finish(setOf(BODY_LAYER))
    }

    /** A whole sheet: rows down, left, right, up; columns the states in engine order with [frames] each. */
    fun sheet(look: HeroLook, frames: Map<HeroState, Int>, gear: HeroGear? = null): TileImage {
        val total = HeroState.entries.sumOf { frames[it] ?: 0 }
        val out = TileImage(CELL_W * total, CELL_H * 4)
        for (facing in HeroFacing.entries) {
            var col = 0
            for (state in HeroState.entries) {
                val n = frames[state] ?: 0
                for (f in 0 until n) {
                    val cell = frame(look, facing, state, f, n, gear)
                    out.drawImage(cell, 0, 0, CELL_W, CELL_H, col * CELL_W, facing.ordinal * CELL_H)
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
            c.capsule(pose.hipJoint[i], pose.knee[i], sk.thighR, sk.shinR + 0.15f, bottom)
            c.capsule(pose.knee[i], pose.ankle[i], sk.shinR, sk.shinR - 0.25f, if (look.bottom == BottomStyle.SKIRT) skin else bottom)
            foot(c, pose, i, sk.shinR - 0.2f, shoes)
        }
        // Hips.
        c.trunk(hips(sk, pose, 0f), bottom)
        if (look.bottom == BottomStyle.SKIRT) c.trunk(skirt(sk, pose, sk.hipY + 0.5f, 6.5f, 1.2f, 2.4f), bottom, depthBias = 2f)
        // Arms (drawn before and after the torso is decided by depth, not order).
        val sleeve = if (look.top == TopStyle.VEST) skin else top
        for (i in 0..1) arm(c, sk, pose, i, sleeve, if (look.top == TopStyle.ROBE) top else skin, skin, look.top == TopStyle.ROBE)
        // Torso with belt and collar.
        val beltY = sk.hipY + 0.9f
        c.trunk(torso(sk, pose, 0f), top) { x, y, z ->
            when {
                y in beltY - 0.6f..beltY + 0.7f && look.top != TopStyle.ROBE -> belt
                look.top == TopStyle.VEST && y > sk.shoulderY - 3.5f && z > 0.3f && abs(x) < 0.45f -> skin
                (look.top == TopStyle.SHIRT || look.top == TopStyle.TUNIC) && y > sk.shoulderY - 1.6f && z > 0.4f && abs(x) < 0.32f -> skin
                look.top == TopStyle.ROBE && z > 0.75f && abs(x) < 0.16f -> trim
                else -> top
            }
        }
        if (look.top == TopStyle.TUNIC) c.trunk(skirt(sk, pose, sk.hipY + 0.2f, sk.hipY - 5f, 1.3f, 2.2f), top) { _, y, _ -> if (y < sk.hipY - 4.2f) trim else top }
        if (look.top == TopStyle.ROBE) c.trunk(skirt(sk, pose, sk.hipY + 0.6f, 1.0f, 1.4f, 3.6f), top, depthBias = 3f) { x, y, z -> if (y < 2.2f || (z > 0.8f && abs(x) < 0.16f)) trim else top }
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

    private fun arm(c: HeroCanvas, sk: Skeleton, pose: Pose, i: Int, upper: Mat, fore: Mat, skin: Mat, wide: Boolean) {
        c.capsule(pose.shoulder[i], pose.elbow[i], sk.armR + 0.2f, sk.armR, upper)
        c.capsule(pose.elbow[i], pose.hand[i], sk.armR, if (wide) sk.armR + 1.1f else sk.armR - 0.15f, fore)
        c.sphere(pose.hand[i] + (pose.hand[i] - pose.elbow[i]).norm() * 0.6f, sk.armR - 0.05f, skin)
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

    private fun head(c: HeroCanvas, sk: Skeleton, look: HeroLook, pose: Pose, skin: Mat) {
        val hp = c.newPart()
        val h = pose.head
        val r = sk.headR
        c.sphere(h, r, skin, hp)
        // Ears on the sides.
        val view = c.view
        // Face.
        val eye = Mat(intArrayOf(look.eyes, look.eyes, look.eyes, look.eyes, look.eyes))
        val dark = Mat(intArrayOf(0x1E1A26FF, 0x1E1A26FF, 0x1E1A26FF, 0x1E1A26FF, 0x1E1A26FF))
        val catch = Mat(intArrayOf(0xF4F8FFFF.toInt(), 0xF4F8FFFF.toInt(), 0xF4F8FFFF.toInt(), 0xF4F8FFFF.toInt(), 0xF4F8FFFF.toInt()))
        val hx = view.sx(h); val hy = view.sy(h)
        val ey = floor(hy + 0.8f).toInt()
        when (view.facing) {
            HeroFacing.S -> {
                val lx = floor(hx - 2.6f).toInt()
                val rx = floor(hx + 1.2f).toInt()
                for (ex in listOf(lx, rx)) {
                    c.detail(ex, ey, catch, 0, hp); c.detail(ex + 1, ey, dark, 0, hp)
                    c.detail(ex, ey + 1, eye, 0, hp); c.detail(ex + 1, ey + 1, eye, 0, hp)
                }
            }
            HeroFacing.E, HeroFacing.W -> {
                val dir = if (view.facing == HeroFacing.E) 1 else -1
                val ex = floor(hx + dir * 2.8f).toInt()
                c.detail(ex, ey, catch, 0, hp); c.detail(ex - dir, ey, dark, 0, hp)
                c.detail(ex, ey + 1, eye, 0, hp)
            }
            HeroFacing.N -> {}
        }
        hair(c, sk, look, pose)
    }

    private fun hair(c: HeroCanvas, sk: Skeleton, look: HeroLook, pose: Pose) {
        if (look.hair == HairStyle.BALD) return
        val m = Mat.of(look.hairColor, spread = 0.32f)
        val h = pose.head
        val r = sk.headR + 0.9f
        val p = c.newPart()
        // Sculpted bangs and cheek-framing side locks.
        val fringe: (V3) -> Float = when (look.hair) {
            HairStyle.BOB -> { n ->
                when {
                    n.z > 0.25f -> 0.20f + kotlin.math.sin(n.x * 9f) * 0.14f
                    abs(n.x) > 0.62f && n.y > -0.45f -> -0.45f
                    else -> -0.62f
                }
            }
            HairStyle.SWEPT -> { n ->
                when {
                    n.z > 0.25f -> 0.14f + n.x * 0.28f + kotlin.math.sin(n.x * 9f) * 0.14f
                    abs(n.x) > 0.62f && n.y > -0.45f -> -0.45f
                    else -> -0.48f
                }
            }
            HairStyle.LONG -> { n ->
                when {
                    n.z > 0.25f -> 0.22f + kotlin.math.sin(n.x * 9f) * 0.14f
                    abs(n.x) > 0.62f && n.y > -0.45f -> -0.45f
                    else -> -0.7f
                }
            }
            else -> { n -> if (n.z > 0.25f) 0.26f + kotlin.math.sin(n.x * 9f) * 0.14f else -0.42f + n.z * 0.3f }
        }
        val radial: ((Float) -> Float)? = when (look.hair) {
            HairStyle.SPIKY -> { a -> if (abs(a) < 2.0f) 1.7f * max(0f, cos(a * 3.4f)) else 0f }
            HairStyle.SWEPT -> { a -> if (a in 0.2f..1.9f) 1.0f * max(0f, cos((a - 0.9f) * 2.2f)) else 0f }
            else -> null
        }
        c.sphere(h + V3(0f, 0.4f, -0.2f), r, m, p, radial = radial) { n -> if (n.y > fringe(n) || (n.z < -0.25f && n.y > fringe(n) - 0.2f)) m else null }
        when (look.hair) {
            HairStyle.LONG -> c.capsule(h + V3(0f, 0f, -2.6f), h + V3(0f, -sk.headR - 5f, -2.8f), r - 0.8f, r - 1.6f, m, p)
            HairStyle.PONYTAIL -> c.capsule(h + V3(0f, 2.5f, -r + 0.6f), h + V3(0f, -6f, -r - 2.2f), 1.9f, 1.1f, m, p)
            HairStyle.BUN -> c.sphere(h + V3(0f, r - 0.6f, -2.4f), 2.4f, m, p)
            HairStyle.BOB -> c.capsule(h + V3(0f, -1f, -1.6f), h + V3(0f, -sk.headR + 1.4f, -1.8f), r - 0.4f, r - 0.6f, m, p)
            else -> {}
        }
    }

    private fun scarf(c: HeroCanvas, sk: Skeleton, pose: Pose, m: Mat) {
        val p = c.newPart()
        val neck = pose.chest + V3(0f, 0.2f, 0f)
        c.trunk(listOf(TrunkRow(neck.y - 1.2f, neck.copy(y = neck.y - 1.2f), 3.4f, 2.9f), TrunkRow(neck.y + 1.4f, neck.copy(y = neck.y + 1.4f), 2.7f, 2.4f)), m, p)
        // The tail streams behind, longer when moving.
        val swing = if (pose.state == HeroState.WALK || pose.state == HeroState.ATTACK) 1.6f else 0f
        c.capsule(neck + V3(-1.2f, 0f, -2.2f), neck + V3(-2f, -6.5f + swing, -3.8f - swing * 1.5f), 1.3f, 1f, m, p)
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
            HeroGearKind.DAGGER -> blade(c, pose, 0, 8.5f, 1.15f, steel, acc, g.variant)
            HeroGearKind.TWIN_DAGGERS -> { blade(c, pose, 0, 8.5f, 1.15f, steel, acc, g.variant); blade(c, pose, 1, 8.5f, 1.15f, steel, acc, g.variant) }
            HeroGearKind.SWORD -> blade(c, pose, 0, 11f, 1.1f, steel, acc, g.variant)
            HeroGearKind.GREATSWORD -> blade(c, pose, 0, 16.5f, 1.85f, steel, acc, g.variant)
            HeroGearKind.STAFF -> staff(c, pose, m, acc, g.variant)
            HeroGearKind.BUCKLER -> shield(c, sk, pose, m, acc, round = true)
            HeroGearKind.TOWER_SHIELD -> shield(c, sk, pose, m, acc, round = false)
            HeroGearKind.CAP -> c.sphere(pose.head + V3(0f, 0.7f, -0.2f), sk.headR + 1.3f, m) { n ->
                if (n.y > (if (n.z > 0.25f) 0.46f else 0.08f)) (if (n.y < 0.60f && n.z > 0.25f) acc else m) else null
            }
            HeroGearKind.HELM -> {
                c.sphere(pose.head + V3(0f, 0.3f, -0.1f), sk.headR + 1.5f, m) { n ->
                    when {
                        n.z > 0.3f && n.y < 0.3f && n.y > -0.75f && abs(n.x) < 0.72f -> null
                        n.y < -0.55f -> null
                        abs(n.x) < 0.12f && n.y > 0.3f -> acc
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
            HeroGearKind.COAT -> coat(c, sk, pose, m, acc)
            HeroGearKind.HARNESS -> harness(c, sk, pose, m, acc)
            HeroGearKind.ROBE -> robe(c, sk, pose, m, acc)
            HeroGearKind.PLATE -> plateArmour(c, sk, pose, m, acc)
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

    private fun blade(c: HeroCanvas, pose: Pose, i: Int, length: Float, width: Float, steel: Mat, hilt: Mat, variant: Int) {
        val p = c.newPart()
        val hand = pose.hand[i] + (pose.hand[i] - pose.elbow[i]).norm() * 0.6f
        val d = pose.grip[i]
        val across = V3(d.z, 0f, -d.x).let { if (it.len() < 0.2f) V3(1f, 0f, 0f) else it.norm() }
        c.capsule(hand - d * 2.2f, hand + d * 0.6f, 0.75f, 0.75f, hilt, p)
        val guard = hand + d * 1.1f
        c.capsule(guard - across * (1.7f + width), guard + across * (1.7f + width), 0.75f, 0.75f, hilt, p)
        c.capsule(guard + d * 0.6f, hand + d * (1.2f + length), width, 0.4f, steel, p, bias = 0.25f)
        if (variant == 1) c.capsule(hand + d * (length * 0.45f) + across * width, hand + d * (length * 0.75f) + across * (width + 1.2f), 0.6f, 0.3f, steel, p, bias = 0.2f)
        if (pose.state == HeroState.ATTACK && d.z > 0.5f) {
            val tip = hand + d * (1.2f + length)
            val trailMid = tip - d * (length * 0.45f) + across * (width * 1.4f) + V3(0f, 1.8f, -1.2f)
            val trailEnd = guard + d * (length * 0.25f) + across * (width * 1.8f) + V3(0f, 2.6f, -2.0f)
            val arcPart = c.newPart()
            c.capsule(tip - d * 0.8f, trailMid, 0.85f, 0.55f, steel, arcPart, bias = 0.25f)
            c.capsule(trailMid, trailEnd, 0.55f, 0.25f, steel, arcPart, bias = 0.05f)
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
            c.capsule(pose.shoulder[i], pose.elbow[i], sk.armR + 0.8f, sk.armR + 0.55f, m, p)
            val wrist = pose.hand[i] - (pose.hand[i] - pose.elbow[i]).norm() * 0.6f
            c.capsule(pose.elbow[i], wrist, sk.armR + 0.55f, sk.armR + 0.7f, m, p)
            c.capsule(pose.elbow[i].lerp(wrist, 0.72f), wrist, sk.armR + 0.75f, sk.armR + 0.85f, acc, p)
        }
        // Open V-front lapel so shirt, belt, and scarf remain visible.
        c.trunk(torso(sk, pose, 0.6f), m, p) { x, y, z ->
            when {
                z > 0.45f && abs(x) < 0.34f && y > sk.hipY + 2.0f -> null
                z > 0.40f && abs(x) in 0.34f..0.48f && y > sk.hipY + 2.0f -> acc
                y > sk.shoulderY - 0.1f -> acc
                else -> m
            }
        }
        // Flared, split coat tails so legs and boots stay clearly visible.
        c.trunk(skirt(sk, pose, sk.hipY + 1.2f, 6.2f, 1.6f, 3.5f), m, p, roundTop = false) { x, y, z ->
            if (z > 0.1f && abs(x) < 0.75f) null else if (y < 7.4f) acc else m
        }
    }

    private fun harness(c: HeroCanvas, sk: Skeleton, pose: Pose, leather: Mat, metal: Mat) {
        val p = c.newPart()
        // Crossed straps and a broad belt over the body's own shirt.
        c.trunk(torso(sk, pose, 0.35f), leather, p) { x, y, z ->
            val v = (y - sk.hipY) / (sk.shoulderY - sk.hipY)
            when {
                y in sk.hipY - 0.2f..sk.hipY + 2.2f -> if (z > 0.85f && abs(x) < 0.2f) metal else leather
                abs(x - (v * 1.6f - 0.8f)) < 0.24f || abs(x + (v * 1.6f - 0.8f)) < 0.24f -> leather
                else -> null
            }
        }
        // Heavy pauldrons give the wide silhouette.
        for (i in 0..1) {
            c.sphere(pose.shoulder[i] + V3(if (i == 0) 0.9f else -0.9f, 0.8f, 0f), 3.1f, metal, c.newPart()) { n -> if (n.y > -0.25f) metal else null }
            c.capsule(pose.elbow[i].lerp(pose.hand[i], 0.25f), pose.elbow[i].lerp(pose.hand[i], 0.85f), sk.armR + 0.55f, sk.armR + 0.5f, leather, c.newPart())
        }
    }

    private fun robe(c: HeroCanvas, sk: Skeleton, pose: Pose, m: Mat, acc: Mat) {
        val p = c.newPart()
        for (i in 0..1) {
            c.capsule(pose.shoulder[i], pose.elbow[i], sk.armR + 0.7f, sk.armR + 0.7f, m, p)
            c.capsule(pose.elbow[i], pose.hand[i] - (pose.hand[i] - pose.elbow[i]).norm() * 0.4f, sk.armR + 0.7f, sk.armR + 1.9f, m, p)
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
            if (y in sk.hipY + 0.4f..sk.hipY + 1.6f) acc else if (z > 0.9f && abs(x) < 0.1f && y > sk.hipY + 3f) acc else m
        }
        c.trunk(skirt(sk, pose, sk.hipY + 0.6f, sk.hipY - 4.5f, 1.2f, 1.9f), m, c.newPart(), roundTop = false) { x, y, _ ->
            if (y < sk.hipY - 3.6f) acc else if (abs(x) < 0.08f) null else m
        }
        for (i in 0..1) c.sphere(pose.shoulder[i] + V3(if (i == 0) 0.8f else -0.8f, 0.9f, 0f), 3.3f, m, c.newPart()) { n -> if (n.y > -0.2f) (if (n.y < 0.05f) acc else m) else null }
    }
}
