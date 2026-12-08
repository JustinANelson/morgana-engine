package com.morgana.artgen.sprite.hero

import kotlin.math.PI
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sin
import kotlin.math.sqrt

/** A point or direction in the character's own space: x to its right, y up from the ground, z forward. Pixels. */
internal data class V3(val x: Float, val y: Float, val z: Float) {
    operator fun plus(o: V3) = V3(x + o.x, y + o.y, z + o.z)
    operator fun minus(o: V3) = V3(x - o.x, y - o.y, z - o.z)
    operator fun times(s: Float) = V3(x * s, y * s, z * s)
    fun dot(o: V3) = x * o.x + y * o.y + z * o.z
    fun len() = sqrt(dot(this))
    fun norm(): V3 = len().let { if (it < 1e-5f) V3(0f, 1f, 0f) else this * (1f / it) }
    fun lerp(o: V3, t: Float) = V3(x + (o.x - x) * t, y + (o.y - y) * t, z + (o.z - z) * t)

    companion object {
        val ZERO = V3(0f, 0f, 0f)
    }
}

/** Body measurements for a [HeroLook]: where the joints sit standing, and how thick the parts are. */
internal class Skeleton(look: HeroLook) {
    val s = look.height
    val hipY = 15.5f * s
    val shoulderY = 28.5f * s
    val headY = shoulderY + 5.6f
    val headR = 4.6f * (0.88f + 0.12f * s)
    val shoulderHalf = when (look.build) { HeroBuild.SLIM -> 5.4f; HeroBuild.AVERAGE -> 6.0f; HeroBuild.BROAD -> 6.8f }
    val hipHalf = when (look.build) { HeroBuild.SLIM -> 2.7f; HeroBuild.AVERAGE -> 3.0f; HeroBuild.BROAD -> 3.4f }
    val armR = when (look.build) { HeroBuild.SLIM -> 1.35f; HeroBuild.AVERAGE -> 1.55f; HeroBuild.BROAD -> 1.85f }
    val thighR = when (look.build) { HeroBuild.SLIM -> 2.0f; HeroBuild.AVERAGE -> 2.2f; HeroBuild.BROAD -> 2.6f }
    val shinR = thighR - 0.3f
    val torsoD = when (look.build) { HeroBuild.SLIM -> 3.0f; HeroBuild.AVERAGE -> 3.3f; HeroBuild.BROAD -> 3.8f }
    val ankleY = 1.3f
    val thigh = (hipY - 0.5f - ankleY) * 0.5f + 0.05f
    val shin = thigh
    val upperArm = 5.4f * s
    val foreArm = 5.0f * s

    /** Torso half width at local height [y] (from the hips to the shoulders). */
    fun torsoHalfWidth(y: Float): Float {
        val t = ((y - (hipY - 1.5f)) / (shoulderY + 1.2f - (hipY - 1.5f))).coerceIn(0f, 1f)
        val hip = hipHalf + 1.3f
        val waist = shoulderHalf - 1.4f
        val chest = shoulderHalf + 0.25f
        return when {
            t < 0.35f -> hip + (waist - hip) * (t / 0.35f)
            t < 0.8f -> waist + (chest - waist) * ((t - 0.35f) / 0.45f)
            else -> chest - (chest - (shoulderHalf - 1.2f)) * ((t - 0.8f) / 0.2f).let { it * it }
        }
    }
}

/** Where every joint is in one frame. Index 0 of the paired arrays is the right (main) side, 1 the left (off) side. */
internal class Pose(
    val hip: V3,
    val chest: V3,
    val head: V3,
    val shoulder: Array<V3>,
    val elbow: Array<V3>,
    val hand: Array<V3>,
    val hipJoint: Array<V3>,
    val knee: Array<V3>,
    val ankle: Array<V3>,
    /** Which way a held blade points from each hand (unit). */
    val grip: Array<V3>,
    /** Average forward step of the feet, so long skirts swing with the stride. */
    val stride: Float,
    val state: HeroState
)

/** Poses a [Skeleton] for one frame of one state. */
internal object HeroPoser {
    fun pose(sk: Skeleton, style: AttackStyle, state: HeroState, frame: Int, frames: Int): Pose {
        val n = max(1, frames)
        val k = frame.toFloat() / n
        val key = (frame * 4) / n // 0..3 for four-key motions
        val side = floatArrayOf(1f, -1f)
        var root = V3.ZERO
        var lean = 0f
        var twist = 0f
        var headTilt = 0f
        val feet = arrayOf(V3(sk.hipHalf + 0.7f, sk.ankleY, 1.0f), V3(-(sk.hipHalf + 0.7f), sk.ankleY, -0.8f))
        val restHand = { i: Int ->
            val xOff = if (style == AttackStyle.THRUST && i == 0) sk.shoulderHalf + 2.0f else sk.shoulderHalf + 1.7f
            V3(side[i] * xOff, sk.hipY + 1.4f, 1.6f)
        }
        val hands = arrayOf(restHand(0), restHand(1))
        val grips = when (style) {
            AttackStyle.TWIN -> arrayOf(V3(0.55f, -0.68f, 0.50f).norm(), V3(-0.55f, -0.68f, 0.50f).norm())
            AttackStyle.CHOP -> arrayOf(V3(0.65f, 0.65f, 0.40f).norm(), V3(-0.3f, -1f, 0.5f).norm())
            AttackStyle.THRUST -> arrayOf(V3(0.22f, 0.95f, 0.28f).norm(), V3(-0.3f, -1f, 0.5f).norm())
        }
        var breath = 0f
        when (state) {
            HeroState.IDLE -> {
                if (style == AttackStyle.TWIN) {
                    hands[0] = V3(side[0] * (sk.shoulderHalf + 1.9f), sk.hipY + 2.0f, 2.0f)
                    hands[1] = V3(side[1] * (sk.shoulderHalf + 1.9f), sk.hipY + 2.0f, 2.0f)
                }
                if (frame % 2 == 1) {
                    breath = -0.8f
                    hands[0] = hands[0] + V3(0f, -0.4f, 0.2f)
                    hands[1] = hands[1] + V3(0f, -0.4f, 0.2f)
                }
            }
            HeroState.WALK -> {
                val sw = cos(2f * PI.toFloat() * k)
                val sn = sin(2f * PI.toFloat() * k)
                val handOut = if (style == AttackStyle.TWIN) sk.shoulderHalf + 2.1f else sk.shoulderHalf + 1.5f
                feet[0] = V3(sk.hipHalf + 0.55f, sk.ankleY + max(0f, -sn) * 1.6f, 3.4f * sw)
                feet[1] = V3(-(sk.hipHalf + 0.55f), sk.ankleY + max(0f, sn) * 1.6f, -3.4f * sw)
                hands[0] = V3(handOut, sk.hipY + 0.9f + abs(sw) * 0.4f, -2.8f * sw + 0.5f)
                hands[1] = V3(-handOut, sk.hipY + 0.9f + abs(sw) * 0.4f, 2.8f * sw + 0.5f)
                if (abs(sw) > 0.5f) root = V3(0f, -0.8f, 0f)
                lean = 0.7f
            }
            HeroState.ATTACK -> {
                lean = when (style) {
                    AttackStyle.TWIN -> floatArrayOf(-0.8f, 2.0f, 2.0f, 0.6f)[key]
                    AttackStyle.CHOP -> floatArrayOf(-0.9f, 2.2f, 1.8f, 0.5f)[key]
                    AttackStyle.THRUST -> floatArrayOf(-0.6f, 1.6f, 2.0f, 0.4f)[key]
                }
                twist = when (style) {
                    AttackStyle.TWIN -> floatArrayOf(-1.2f, 1.8f, -1.8f, 0f)[key]
                    AttackStyle.CHOP -> floatArrayOf(-1.5f, 1.6f, 1.0f, 0.2f)[key]
                    AttackStyle.THRUST -> floatArrayOf(-1.0f, 1.4f, 1.6f, 0f)[key]
                }
                root = when (style) {
                    AttackStyle.TWIN -> V3(0f, floatArrayOf(-0.8f, -1.4f, -1.4f, -0.5f)[key], floatArrayOf(-0.6f, 1.4f, 1.4f, 0.4f)[key])
                    AttackStyle.CHOP -> V3(0f, floatArrayOf(-0.4f, -1.3f, -1.7f, -0.5f)[key], floatArrayOf(-0.5f, 1.4f, 1.2f, 0.3f)[key])
                    AttackStyle.THRUST -> V3(0f, floatArrayOf(-0.3f, -0.9f, -1.1f, -0.2f)[key], floatArrayOf(-0.6f, 1.2f, 1.5f, 0.3f)[key])
                }
                feet[0] = V3(sk.hipHalf + 0.5f, sk.ankleY, floatArrayOf(-0.2f, 3.2f, 3.2f, 1.2f)[key])
                feet[1] = V3(-(sk.hipHalf + 0.5f), sk.ankleY, floatArrayOf(-0.6f, -2.2f, -2.2f, -1.0f)[key])
                attackArms(sk, style, key, hands, grips)
            }
            HeroState.CAST -> {
                val sh = sk.shoulderY
                for (i in 0..1) {
                    hands[i] = when (key) {
                        0 -> V3(side[i] * 1.6f, sh - 3.5f, 3.2f)
                        1 -> V3(side[i] * 2.6f, sh + 2.5f, 4.2f)
                        2 -> V3(side[i] * 3.8f, sh + 5.5f, 2.6f)
                        else -> V3(side[i] * (sk.shoulderHalf + 1.2f), sk.hipY + 3f, 2f)
                    }
                    grips[i] = V3(side[i] * 0.15f, 1f, 0.35f).norm()
                }
                lean = floatArrayOf(0.3f, 0.6f, -0.4f, 0f)[key]
                headTilt = if (key == 2) 0.6f else 0f
            }
            HeroState.HARVEST -> {
                lean = floatArrayOf(0.8f, 2.6f, 2.4f, 1.2f)[key]
                root = V3(0f, floatArrayOf(0f, -1.6f, -1.4f, -0.6f)[key], 0f)
                for (i in 0..1) {
                    hands[i] = when (key) {
                        0 -> V3(side[i] * 1.6f, sk.shoulderY + 1f, 3f)
                        1 -> V3(side[i] * 1.4f, 5.5f, 6f)
                        2 -> V3(side[i] * 1.6f, 7.5f, 5f)
                        else -> V3(side[i] * 2f, sk.hipY + 2f, 3.5f)
                    }
                    grips[i] = V3(side[i] * 0.2f, -0.7f, 0.7f).norm()
                }
                feet[0] = V3(sk.hipHalf + 0.3f, sk.ankleY, 1.6f)
            }
            HeroState.JUMP -> {
                val j = (frame * 3) / n
                when (j) {
                    0 -> { root = V3(0f, -2.2f, 0f); lean = 1.2f }
                    1 -> {
                        root = V3(0f, 5f, 0f)
                        feet[0] = V3(sk.hipHalf, sk.ankleY + 7f, 1.5f)
                        feet[1] = V3(-sk.hipHalf, sk.ankleY + 5.5f, -1.8f)
                        for (i in 0..1) hands[i] = V3(side[i] * (sk.shoulderHalf + 2.2f), sk.shoulderY + 1.5f, 1f)
                    }
                    else -> { root = V3(0f, -1.2f, 0f); lean = 0.6f }
                }
                if (j != 1) for (i in 0..1) hands[i] = V3(side[i] * (sk.shoulderHalf + 1.6f), sk.hipY - 0.5f, -1.5f)
            }
            HeroState.HURT -> {
                val first = frame * 2 / n == 0
                lean = if (first) -2f else -0.9f
                root = V3(0f, if (first) -0.6f else 0f, if (first) -1.2f else -0.5f)
                headTilt = if (first) -1f else -0.4f
                for (i in 0..1) hands[i] = V3(side[i] * (sk.shoulderHalf + (if (first) 2.4f else 1.6f)), sk.hipY + (if (first) 3.5f else 1.5f), 1.6f)
            }
        }
        // Feet stay where they were put (the ground, or the air in a jump); the body above them takes the root offset.
        val airborne = state == HeroState.JUMP && root.y > 0f
        val feetFinal = if (airborne) Array(2) { feet[it] + V3(0f, root.y, 0f) } else feet
        val hip = V3(0f, sk.hipY, 0f) + root
        val chest = V3(0f, sk.shoulderY + breath, lean) + root
        val head = V3(0f, sk.headY + breath, lean * 1.25f + headTilt) + root
        val shoulder = Array(2) {
            V3(side[it] * sk.shoulderHalf, sk.shoulderY - 0.9f + breath, lean * 0.9f + side[it] * twist) + root
        }
        val hand = Array(2) { hands[it] + root + V3(0f, breath * 0.5f, lean * 0.5f) }
        val elbow = Array(2) {
            val pole = if (hand[it].y > shoulder[it].y - 2f) V3(side[it] * 0.9f, -1f, -0.2f) else V3(side[it] * 0.5f, -0.2f, -1f)
            ik(shoulder[it], hand[it], sk.upperArm, sk.foreArm, pole)
        }
        val hipJoint = Array(2) { V3(side[it] * sk.hipHalf, sk.hipY - 0.6f, 0f) + root }
        val knee = Array(2) { ik(hipJoint[it], feetFinal[it], sk.thigh, sk.shin, V3(side[it] * 0.15f, 0f, 1f)) }
        // A foot the leg cannot reach (a long step) is pulled in toward the hip.
        val ankle = Array(2) {
            val d = feetFinal[it] - hipJoint[it]
            val reach = sk.thigh + sk.shin - 0.01f
            if (d.len() > reach) hipJoint[it] + d.norm() * reach else feetFinal[it]
        }
        val stride = (feetFinal[0].z + feetFinal[1].z) * 0.5f
        return Pose(hip, chest, head, shoulder, elbow, hand, hipJoint, knee, ankle, grips, stride, state)
    }

    private fun attackArms(sk: Skeleton, style: AttackStyle, key: Int, hands: Array<V3>, grips: Array<V3>) {
        val sh = sk.shoulderY
        val out = sk.shoulderHalf
        when (style) {
            AttackStyle.CHOP -> {
                hands[0] = arrayOf(
                    V3(out + 0.4f, sh + 7.2f, -2.0f),
                    V3(-4.2f, sh - 3.8f, 5.6f),
                    V3(-3.0f, sk.hipY - 0.5f, 4.8f),
                    V3(out + 1.0f, sk.hipY + 2.5f, 2.2f)
                )[key]
                grips[0] = arrayOf(
                    V3(-0.15f, 0.85f, -0.50f),
                    V3(-0.85f, -0.35f, 0.45f),
                    V3(-0.55f, -0.75f, 0.45f),
                    V3(0.45f, -0.50f, 0.70f)
                )[key].norm()
                hands[1] = arrayOf(
                    V3(-out + 0.4f, sk.hipY + 4f, 2.4f),
                    V3(-out - 1.2f, sk.hipY + 1.5f, -1.6f),
                    V3(-out - 1.2f, sk.hipY + 1f, -1.2f),
                    V3(-out - 1f, sk.hipY + 0.5f, 0.5f)
                )[key]
            }
            AttackStyle.TWIN -> {
                hands[0] = arrayOf(
                    V3(out + 2.4f, sk.hipY + 3.2f, -2.4f),
                    V3(-3.8f, sh - 3.2f, 5.5f),
                    V3(out + 2.0f, sk.hipY + 2.5f, -1.5f),
                    V3(out + 2.2f, sk.hipY + 2.2f, 2.2f)
                )[key]
                hands[1] = arrayOf(
                    V3(-(out + 2.4f), sk.hipY + 3.2f, -2.4f),
                    V3(-(out + 2.0f), sk.hipY + 3.0f, -2.0f),
                    V3(3.8f, sh - 3.2f, 5.5f),
                    V3(-(out + 2.2f), sk.hipY + 2.2f, 2.2f)
                )[key]
                grips[0] = arrayOf(
                    V3(0.75f, -0.30f, -0.55f),
                    V3(-0.85f, -0.35f, 0.45f),
                    V3(0.75f, -0.45f, 0.40f),
                    V3(0.65f, -0.55f, 0.50f)
                )[key].norm()
                grips[1] = arrayOf(
                    V3(-0.75f, -0.30f, -0.55f),
                    V3(-0.75f, -0.45f, 0.40f),
                    V3(0.85f, -0.35f, 0.45f),
                    V3(-0.65f, -0.55f, 0.50f)
                )[key].norm()
            }
            AttackStyle.THRUST -> {
                hands[0] = arrayOf(
                    V3(out + 2.0f, sh + 2.2f, -2.4f),
                    V3(-1.6f, sh - 1.5f, 5.6f),
                    V3(-2.6f, sh - 0.5f, 6.2f),
                    V3(out + 1.5f, sk.hipY + 2.5f, 2.0f)
                )[key]
                hands[1] = arrayOf(
                    V3(-1.6f, sk.hipY + 5.8f, 1.8f),
                    V3(-out - 0.8f, sk.hipY + 2.5f, -1.0f),
                    V3(-out - 0.8f, sk.hipY + 2.0f, -1.2f),
                    V3(-out - 0.8f, sk.hipY + 1.8f, 1.2f)
                )[key]
                grips[0] = arrayOf(
                    V3(0.35f, 0.85f, -0.35f),
                    V3(-0.45f, 0.15f, 0.88f),
                    V3(-0.55f, 0.25f, 0.80f),
                    V3(0.20f, 0.92f, 0.32f)
                )[key].norm()
            }
        }
    }

    /** Two-bone inverse kinematics: the middle joint between [a] and target [t], bending toward [pole]. */
    fun ik(a: V3, t: V3, l1: Float, l2: Float, pole: V3): V3 {
        val dv = t - a
        val d = min(max(dv.len(), 0.01f), l1 + l2 - 0.01f)
        val dir = dv.norm()
        val along = (l1 * l1 - l2 * l2 + d * d) / (2f * d)
        val h = sqrt(max(0f, l1 * l1 - along * along))
        val p = (pole - dir * pole.dot(dir)).norm()
        return a + dir * along + p * h
    }
}
