package com.morgana.domain.sim

import com.morgana.domain.entity.MapProjectile
import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.spatial.Direction
import kotlin.math.PI
import kotlin.math.atan2
import kotlin.math.cos
import kotlin.math.floor
import kotlin.math.sin

internal const val MAX_MAP_PROJECTILES = 512

private fun directionFromAngle(rad: Double): Direction {
    val deg = ((Math.toDegrees(rad) % 360.0) + 360.0) % 360.0
    return when {
        deg < 45.0 || deg >= 315.0 -> Direction.RIGHT
        deg < 135.0 -> Direction.DOWN
        deg < 225.0 -> Direction.LEFT
        else -> Direction.UP
    }
}

private fun WorldSimulation.resolveAutoAimTargetCenter(
    mapId: Int,
    originX: Float,
    originY: Float,
    isFromPlayer: Boolean,
    tileSize: Int
): Pair<Float, Float>? {
    var bestId: String? = null
    var bestDist2 = Float.MAX_VALUE
    var bestPos: Pair<Float, Float>? = null
    if (!isFromPlayer) {
        for (p in players.values) {
            if (!p.isAlive(game.lifeVitalId) || p.position.mapId != mapId) continue
            val cx = p.position.pixelX + tileSize / 2f
            val cy = p.position.pixelY + tileSize / 2f
            val dx = cx - originX
            val dy = cy - originY
            val d2 = dx * dx + dy * dy
            if (d2 < bestDist2 || (d2 == bestDist2 && (bestId == null || p.id < bestId))) {
                bestDist2 = d2
                bestId = p.id
                bestPos = cx to cy
            }
        }
    } else {
        for (npc in mapNpcs[mapId].orEmpty()) {
            if (!npc.isAlive || !isHostileNpc(npc)) continue
            val (cx, cy) = npcBodyCenterPixels(npc, tileSize)
            val dx = cx - originX
            val dy = cy - originY
            val d2 = dx * dx + dy * dy
            if (d2 < bestDist2 || (d2 == bestDist2 && (bestId == null || npc.instanceId < bestId))) {
                bestDist2 = d2
                bestId = npc.instanceId
                bestPos = cx to cy
            }
        }
    }
    return bestPos
}

/** The damage of each shot of [effect], toughened with the monster firing it when the effect asks for that. */
private fun WorldSimulation.scaledPatternDamage(effect: ScriptEffect.SpawnBulletPattern): Int {
    val base = effect.damage.coerceAtLeast(1)
    if (!effect.scaleWithSource) return base
    val source = mapNpcs[effect.mapId]?.firstOrNull { it.instanceId == effect.sourceEntityId } ?: return base
    val percent = adjustedVariant(source, npcVariant(source))?.attackPercent ?: 100
    return (base.toLong() * percent / 100).coerceIn(1L, Int.MAX_VALUE.toLong()).toInt()
}

/**
 * Deterministically emits a bullet-hell / shmup volley (`radial`, `ring`, `spread`, `fan`, `spiral`, `aimed`, `line`, `burst`)
 * as free-flight [MapProjectile] entries capped at [MAX_MAP_PROJECTILES] per map.
 */
internal fun WorldSimulation.spawnBulletPattern(
    effect: ScriptEffect.SpawnBulletPattern,
    out: MutableList<WorldSimulationEvent>
) {
    val map = maps[effect.mapId] ?: return
    val ts = map.tileSize
    val list = mapProjectiles.getOrPut(effect.mapId) { mutableListOf() }
    val room = MAX_MAP_PROJECTILES - list.size
    if (room <= 0) return

    val originX = if (effect.originPx >= 0f && effect.originPy >= 0f) effect.originPx else (effect.tileX + 0.5f) * ts
    val originY = if (effect.originPx >= 0f && effect.originPy >= 0f) effect.originPy else (effect.tileY + 0.5f) * ts
    val tileX = floor(originX / ts).toInt()
    val tileY = floor(originY / ts).toInt()

    val count = effect.count.coerceIn(1, 64).coerceAtMost(room)
    val baseSpeed = effect.speedPxPerTick.coerceIn(0.5f, 32f)
    val rangePx = effect.rangePx.coerceIn(16f, 4096f)
    val damage = scaledPatternDamage(effect)
    val spriteId = effect.spriteId.coerceAtLeast(1)
    val arms = effect.arms.coerceIn(1, 16)
    val homingTurnRad = Math.toRadians(effect.homingTurnDegPerTick.toDouble().coerceIn(0.0, 45.0)).toFloat()
    val turnRateRad = Math.toRadians(effect.turnRateDegPerTick.toDouble().coerceIn(-45.0, 45.0)).toFloat()
    val accel = effect.accel.coerceIn(-4f, 4f)
    val waveAmp = effect.waveAmp.coerceIn(-32f, 32f)
    val waveFreq = effect.waveFreqRad.coerceIn(-PI.toFloat(), PI.toFloat())
    val hitRadiusPx = effect.hitRadiusPx.coerceIn(0f, 128f)
    val remainingTiles = ((rangePx / ts).toInt()).coerceAtLeast(1)

    val specs = ArrayList<Pair<Double, Float>>(count)
    when (effect.pattern.lowercase()) {
        "spread", "fan" -> {
            if (count == 1) {
                specs.add(Math.toRadians(effect.angleDeg.toDouble()) to baseSpeed)
            } else {
                val startDeg = effect.angleDeg - effect.spreadDeg / 2f
                val stepDeg = effect.spreadDeg / (count - 1)
                for (i in 0 until count) {
                    specs.add(Math.toRadians((startDeg + i * stepDeg).toDouble()) to baseSpeed)
                }
            }
        }
        "spiral" -> {
            for (i in 0 until count) {
                val arm = i % arms
                val stepIdx = i / arms
                val angleDeg = effect.angleDeg + arm * (360f / arms) + stepIdx * effect.spiralStepDeg
                val speed = (baseSpeed + stepIdx * effect.speedStep).coerceIn(0.5f, 32f)
                specs.add(Math.toRadians(angleDeg.toDouble()) to speed)
            }
        }
        "aimed" -> {
            val targetPos = resolveProjectileTargetCenter(effect.mapId, effect.targetId, ts)
                ?: resolveAutoAimTargetCenter(effect.mapId, originX, originY, effect.isFromPlayer, ts)
            val baseAngleDeg = if (targetPos != null) {
                Math.toDegrees(atan2((targetPos.second - originY).toDouble(), (targetPos.first - originX).toDouble())).toFloat()
            } else {
                effect.angleDeg
            }
            if (count == 1) {
                specs.add(Math.toRadians(baseAngleDeg.toDouble()) to baseSpeed)
            } else {
                val startDeg = baseAngleDeg - effect.spreadDeg / 2f
                val stepDeg = effect.spreadDeg / (count - 1)
                for (i in 0 until count) {
                    specs.add(Math.toRadians((startDeg + i * stepDeg).toDouble()) to baseSpeed)
                }
            }
        }
        "line", "burst" -> {
            val rad = Math.toRadians(effect.angleDeg.toDouble())
            for (i in 0 until count) {
                val speed = (baseSpeed + i * effect.speedStep).coerceIn(0.5f, 32f)
                specs.add(rad to speed)
            }
        }
        else -> { // "radial", "ring", or fallback
            for (i in 0 until count) {
                val angleDeg = effect.angleDeg + i * (360f / count)
                specs.add(Math.toRadians(angleDeg.toDouble()) to baseSpeed)
            }
        }
    }

    for ((rad, speed) in specs) {
        list.add(
            MapProjectile(
                projectileId = nextId("proj"),
                sourceEntityId = effect.sourceEntityId,
                isFromPlayer = effect.isFromPlayer,
                mapId = effect.mapId,
                currentTileX = tileX,
                currentTileY = tileY,
                direction = directionFromAngle(rad),
                remainingTiles = remainingTiles,
                spriteId = spriteId,
                damage = damage,
                ticksPerTile = 1,
                nextStepTick = currentTick + 1L,
                pierce = effect.pierce,
                free = true,
                px = originX,
                py = originY,
                vx = (cos(rad) * speed).toFloat(),
                vy = (sin(rad) * speed).toFloat(),
                remainingPixels = rangePx,
                accel = accel,
                turnRateRad = turnRateRad,
                waveAmp = waveAmp,
                waveFreq = waveFreq,
                ageTicks = 0,
                homingTargetId = effect.homingTargetId,
                homingTurnRad = homingTurnRad,
                hitRadiusPx = hitRadiusPx
            )
        )
    }
    out.add(WorldSimulationEvent.ProjectilesChanged(effect.mapId, list.toList()))
}
