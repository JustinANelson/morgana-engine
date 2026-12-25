package com.morgana.domain.sim

import com.morgana.domain.entity.MapProjectile
import kotlin.math.PI
import kotlin.math.atan2
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.sin

internal data class FreeProjectileStep(
    val nx: Float,
    val ny: Float,
    val nvx: Float,
    val nvy: Float,
    val stepDist: Float,
    val nextAgeTicks: Int
)

private fun normalizeAnglePi(rad: Double): Double {
    var a = rad
    while (a > PI) a -= 2.0 * PI
    while (a < -PI) a += 2.0 * PI
    return a
}

/**
 * Pure deterministic kinematics step for a free-flight projectile.
 * Preserves the exact linear fast-path (including `ageTicks`) when all curve/homing fields are default.
 */
internal fun advanceFreeProjectileKinematics(
    proj: MapProjectile,
    targetPos: Pair<Float, Float>?
): FreeProjectileStep {
    if (proj.accel == 0f && proj.turnRateRad == 0f && proj.waveAmp == 0f && proj.homingTargetId.isEmpty()) {
        return FreeProjectileStep(
            nx = proj.px + proj.vx,
            ny = proj.py + proj.vy,
            nvx = proj.vx,
            nvy = proj.vy,
            stepDist = hypot(proj.vx, proj.vy),
            nextAgeTicks = proj.ageTicks
        )
    }

    var speed = hypot(proj.vx, proj.vy)
    var heading = atan2(proj.vy.toDouble(), proj.vx.toDouble())

    if (proj.accel != 0f) {
        speed = (speed + proj.accel).coerceIn(0.25f, 64f)
    }
    if (proj.turnRateRad != 0f) {
        heading += proj.turnRateRad.toDouble()
    }
    if (proj.homingTargetId.isNotEmpty() && proj.homingTurnRad > 0f && targetPos != null) {
        val maxTurn = proj.homingTurnRad.coerceIn(0f, 0.7854f).toDouble()
        val desired = atan2((targetPos.second - proj.py).toDouble(), (targetPos.first - proj.px).toDouble())
        val delta = normalizeAnglePi(desired - heading)
        heading += delta.coerceIn(-maxTurn, maxTurn)
    }

    val nvx = (cos(heading) * speed).toFloat()
    val nvy = (sin(heading) * speed).toFloat()
    val nextAge = proj.ageTicks + 1
    val stepDx: Float
    val stepDy: Float
    if (proj.waveAmp != 0f && proj.waveFreq != 0f) {
        val waveVel = cos(nextAge * proj.waveFreq.toDouble()) * proj.waveAmp.toDouble()
        stepDx = (nvx + (-sin(heading)) * waveVel).toFloat()
        stepDy = (nvy + cos(heading) * waveVel).toFloat()
    } else {
        stepDx = nvx
        stepDy = nvy
    }
    return FreeProjectileStep(
        nx = proj.px + stepDx,
        ny = proj.py + stepDy,
        nvx = nvx,
        nvy = nvy,
        stepDist = hypot(stepDx, stepDy),
        nextAgeTicks = nextAge
    )
}

/**
 * Resolves the world-pixel center of a projectile's target (alive player or NPC on [mapId]), or null.
 */
internal fun WorldSimulation.resolveProjectileTargetCenter(
    mapId: Int,
    targetId: String,
    tileSize: Int
): Pair<Float, Float>? {
    if (targetId.isBlank()) return null
    val p = players[targetId]
    if (p != null && p.isAlive(game.lifeVitalId) && p.position.mapId == mapId) {
        return (p.position.pixelX + tileSize / 2f) to (p.position.pixelY + tileSize / 2f)
    }
    val npc = mapNpcs[mapId]?.firstOrNull { it.instanceId == targetId && it.isAlive } ?: return null
    return npcBodyCenterPixels(npc, tileSize)
}
