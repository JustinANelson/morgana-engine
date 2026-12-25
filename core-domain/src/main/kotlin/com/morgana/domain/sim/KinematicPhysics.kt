package com.morgana.domain.sim

import com.morgana.domain.game.PhysicsDefinition
import com.morgana.domain.game.PhysicsMode
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.spatial.Direction
import kotlinx.serialization.Serializable
import kotlin.math.abs
import kotlin.math.floor

/**
 * Deterministic per-entity kinematic state for `SIDE_VIEW` and `BELT_Z` physics modes.
 * Stored in [WorldSimulation.physicsBodies] keyed by `"p:<charId>"` or `"n:<npcInstanceId>"`.
 */
@Serializable
data class KinematicBody(
    val vx: Float = 0f,
    val vy: Float = 0f,
    val altitudePx: Float = 0f,
    val grounded: Boolean = true,
    val onLadder: Boolean = false,
    val coyoteTicksLeft: Int = 0,
    val jumpBufferTicksLeft: Int = 0,
    val airJumpsUsed: Int = 0,
    val dropThroughTicks: Int = 0,
    val inputX: Float = 0f,
    val inputY: Float = 0f,
    val inputHoldTicks: Int = 0
)

private const val BODY_LEFT = 6f
private const val BODY_RIGHT = 26f
private const val BODY_TOP = 4f
private const val BODY_BOTTOM = 32f
private const val ONE_WAY_SNAP_EPS = 1.5f
private const val BOUNCE_MIN_SPEED = 60f

/** Returns active non-top-down physics rules when `OptionalModule.KINEMATIC_PHYSICS` is enabled. */
fun WorldSimulation.activePhysics(): PhysicsDefinition? =
    if (modules.isEnabled(OptionalModule.KINEMATIC_PHYSICS)) {
        game.definition.physics?.takeIf { it.mode != PhysicsMode.TOP_DOWN }
    } else null

private fun WorldSimulation.resolvePhysicsKey(entityKey: String): String? = when {
    entityKey.startsWith("p:") -> entityKey.takeIf { players.containsKey(it.substring(2)) }
    entityKey.startsWith("n:") -> entityKey.takeIf { id ->
        val raw = id.substring(2)
        mapNpcs.values.any { list -> list.any { it.instanceId == raw && it.isAlive } }
    }
    players.containsKey(entityKey) -> "p:$entityKey"
    mapNpcs.values.any { list -> list.any { it.instanceId == entityKey && it.isAlive } } -> "n:$entityKey"
    else -> null
}

/** Updates horizontal/vertical movement intent for [characterId] in `SIDE_VIEW` mode. */
fun WorldSimulation.setKinematicInput(characterId: String, inputX: Float, inputY: Float) {
    if (activePhysics() == null) return
    val key = "p:$characterId"
    val cur = physicsBodies[key] ?: KinematicBody()
    val hold = maxOf(2, game.definition.tickRateHz / 10)
    physicsBodies[key] = cur.copy(
        inputX = inputX.coerceIn(-1f, 1f),
        inputY = inputY.coerceIn(-1f, 1f),
        inputHoldTicks = hold
    )
}

/** Buffers a jump or one-way platform drop-through for [characterId]. */
fun WorldSimulation.requestKinematicJump(characterId: String, dropThrough: Boolean = false) {
    val phys = activePhysics() ?: return
    val player = players[characterId] ?: return
    val key = "p:$characterId"
    val cur = physicsBodies[key] ?: KinematicBody(altitudePx = player.position.altitudePx)
    if (dropThrough && phys.mode == PhysicsMode.SIDE_VIEW && cur.grounded) {
        val map = maps[player.position.mapId]
        val ts = map?.tileSize ?: 32
        val feetY = floor((player.position.pixelY + BODY_BOTTOM + 1f) / ts).toInt()
        val lx = floor((player.position.pixelX + BODY_LEFT) / ts).toInt()
        val rx = floor((player.position.pixelX + BODY_RIGHT - 0.01f) / ts).toInt()
        val onOneWay = map != null && (lx..rx).any { tx -> map.getCell(tx, feetY)?.isOneWayPlatform == true }
        if (onOneWay) {
            physicsBodies[key] = cur.copy(
                dropThroughTicks = maxOf(3, game.definition.tickRateHz / 3),
                grounded = false,
                vy = 40f,
                coyoteTicksLeft = 0
            )
            return
        }
    }
    physicsBodies[key] = cur.copy(jumpBufferTicksLeft = maxOf(1, phys.jumpBufferTicks))
}

/** Applies a velocity impulse to a player or live NPC body (normalized `"p:<id>"` / `"n:<id>"` key). */
fun WorldSimulation.applyKinematicImpulse(entityKey: String, vx: Float, vy: Float): Boolean {
    val phys = activePhysics() ?: return false
    if (!vx.isFinite() || !vy.isFinite()) return false
    val key = resolvePhysicsKey(entityKey) ?: return false
    val cur = physicsBodies[key] ?: KinematicBody()
    val launched = if (phys.mode == PhysicsMode.SIDE_VIEW) vy < 0f else vy > 0f
    physicsBodies[key] = cur.copy(
        vx = cur.vx + vx,
        vy = cur.vy + vy,
        grounded = if (launched) false else cur.grounded,
        coyoteTicksLeft = if (launched) 0 else cur.coyoteTicksLeft
    )
    return true
}

/** Reads the current kinematic state of a player or NPC, or null if none exists. */
fun WorldSimulation.kinematicBodyOf(entityKey: String): KinematicBody? {
    val key = resolvePhysicsKey(entityKey) ?: entityKey
    return physicsBodies[key]
}

private fun approachZero(v: Float, decel: Float): Float = when {
    v > decel -> v - decel
    v < -decel -> v + decel
    else -> 0f
}

private fun overlapsLadder(map: MapDefinition, px: Float, py: Float): Boolean {
    val ts = map.tileSize.toFloat()
    val lx = floor((px + BODY_LEFT) / ts).toInt()
    val rx = floor((px + BODY_RIGHT - 0.01f) / ts).toInt()
    val ty = floor((py + BODY_TOP) / ts).toInt()
    val by = floor((py + BODY_BOTTOM - 0.01f) / ts).toInt()
    for (y in ty..by) {
        for (x in lx..rx) {
            if (map.getCell(x, y)?.isLadder == true) return true
        }
    }
    return false
}

private fun hitsSolidX(map: MapDefinition, px: Float, py: Float): Boolean {
    val ts = map.tileSize.toFloat()
    val lx = floor((px + BODY_LEFT) / ts).toInt()
    val rx = floor((px + BODY_RIGHT - 0.01f) / ts).toInt()
    val ty = floor((py + BODY_TOP) / ts).toInt()
    val by = floor((py + BODY_BOTTOM - 0.01f) / ts).toInt()
    for (y in ty..by) {
        for (x in lx..rx) {
            if (map.getCell(x, y)?.isBlocked == true) return true
        }
    }
    return false
}

private fun isGroundedSideView(map: MapDefinition, px: Float, py: Float, dropThroughTicks: Int): Boolean {
    val ts = map.tileSize.toFloat()
    val feetY = py + BODY_BOTTOM
    val probeRow = floor((feetY + 1.0f) / ts).toInt()
    val lx = floor((px + BODY_LEFT) / ts).toInt()
    val rx = floor((px + BODY_RIGHT - 0.01f) / ts).toInt()
    for (x in lx..rx) {
        val cell = map.getCell(x, probeRow) ?: continue
        if (cell.isBlocked) return true
        if (cell.isOneWayPlatform && dropThroughTicks == 0 && feetY <= probeRow * ts + ONE_WAY_SNAP_EPS) return true
    }
    return false
}

private fun stepSideViewBody(
    map: MapDefinition,
    phys: PhysicsDefinition,
    dt: Float,
    startPx: Float,
    startPy: Float,
    initial: KinematicBody
): Triple<Float, Float, KinematicBody> {
    var b = initial
    var ix = b.inputX
    var iy = b.inputY
    var hold = b.inputHoldTicks
    if (hold > 0) {
        hold--
    } else {
        ix = 0f
        iy = 0f
    }
    var dropTicks = (b.dropThroughTicks - 1).coerceAtLeast(0)
    var coyote = if (b.grounded) phys.coyoteTicks else (b.coyoteTicksLeft - 1).coerceAtLeast(0)
    var jumpBuf = (b.jumpBufferTicksLeft - 1).coerceAtLeast(0)
    var airJumps = if (b.grounded) 0 else b.airJumpsUsed

    val ladderHit = overlapsLadder(map, startPx, startPy)
    var onLadder = ladderHit && (b.onLadder || abs(iy) > 0.1f)
    var vx = b.vx
    var vy = b.vy
    var grounded = b.grounded

    // Horizontal acceleration / friction
    if (abs(ix) > 0.01f) {
        val accel = if (grounded || onLadder) phys.groundAccelPxPerSec2 else phys.airAccelPxPerSec2
        vx = (vx + ix * accel * dt).coerceIn(-phys.maxRunSpeedPxPerSec, phys.maxRunSpeedPxPerSec)
    } else {
        val fric = if (grounded || onLadder) phys.groundFrictionPxPerSec2 else phys.airAccelPxPerSec2 * 0.25f
        vx = approachZero(vx, fric * dt)
    }

    // Jump execution (buffered + coyote or air jump)
    if (jumpBuf > 0) {
        when {
            grounded || coyote > 0 || onLadder -> {
                vy = -phys.jumpVelocityPxPerSec
                grounded = false
                onLadder = false
                coyote = 0
                jumpBuf = 0
            }
            airJumps < phys.maxAirJumps -> {
                vy = -phys.jumpVelocityPxPerSec
                grounded = false
                airJumps++
                jumpBuf = 0
            }
        }
    }

    if (onLadder) {
        vy = iy * phys.ladderSpeedPxPerSec
        grounded = false
    } else {
        vy = (vy + phys.gravityPxPerSec2 * dt).coerceAtMost(phys.maxFallSpeedPxPerSec)
    }

    val ts = map.tileSize.toFloat()
    val maxPxX = (map.width * map.tileSize - BODY_RIGHT).coerceAtLeast(0f)
    val maxPxY = (map.height * map.tileSize - BODY_BOTTOM).coerceAtLeast(0f)

    // X sweep
    var px = (startPx + vx * dt).coerceIn(-BODY_LEFT, maxPxX)
    var py = startPy
    if (hitsSolidX(map, px, py)) {
        px = startPx
        vx = 0f
    }

    // Y sweep
    val prevBottom = py + BODY_BOTTOM
    var nextPy = py + vy * dt
    grounded = false
    if (vy >= 0f) {
        val nextBottom = nextPy + BODY_BOTTOM
        val startRow = floor((prevBottom - 0.01f) / ts).toInt()
        val endRow = floor((nextBottom - 0.01f) / ts).toInt()
        val lx = floor((px + BODY_LEFT) / ts).toInt()
        val rx = floor((px + BODY_RIGHT - 0.01f) / ts).toInt()
        var landedY: Float? = null
        outer@ for (row in startRow..endRow) {
            val tileTop = row * ts
            for (x in lx..rx) {
                val cell = map.getCell(x, row) ?: continue
                val solidFloor = cell.isBlocked
                val oneWayFloor = cell.isOneWayPlatform && dropTicks == 0 && prevBottom <= tileTop + ONE_WAY_SNAP_EPS
                if (solidFloor || oneWayFloor) {
                    if (nextBottom >= tileTop && (solidFloor || prevBottom <= tileTop + ONE_WAY_SNAP_EPS)) {
                        landedY = tileTop - BODY_BOTTOM
                        break@outer
                    }
                }
            }
        }
        if (landedY != null) {
            nextPy = landedY
            if (phys.bouncePercent > 0 && abs(vy) >= BOUNCE_MIN_SPEED) {
                vy = -vy * (phys.bouncePercent / 100f)
                grounded = false
            } else {
                vy = 0f
                grounded = true
                airJumps = 0
                coyote = phys.coyoteTicks
            }
        }
    } else if (vy < 0f) {
        val topRow = floor((nextPy + BODY_TOP) / ts).toInt()
        val lx = floor((px + BODY_LEFT) / ts).toInt()
        val rx = floor((px + BODY_RIGHT - 0.01f) / ts).toInt()
        if ((lx..rx).any { x -> map.getCell(x, topRow)?.isBlocked == true }) {
            nextPy = (topRow + 1) * ts - BODY_TOP
            vy = 0f
        }
    }

    py = nextPy.coerceIn(-BODY_TOP, maxPxY)
    if (py >= maxPxY && vy >= 0f) {
        vy = 0f
        grounded = true
        airJumps = 0
        coyote = phys.coyoteTicks
    } else if (!grounded && !onLadder && vy >= 0f && isGroundedSideView(map, px, py, dropTicks)) {
        grounded = true
        airJumps = 0
        coyote = phys.coyoteTicks
    }

    return Triple(
        px,
        py,
        KinematicBody(
            vx = vx,
            vy = vy,
            altitudePx = 0f,
            grounded = grounded,
            onLadder = onLadder,
            coyoteTicksLeft = coyote,
            jumpBufferTicksLeft = jumpBuf,
            airJumpsUsed = airJumps,
            dropThroughTicks = dropTicks,
            inputX = ix,
            inputY = iy,
            inputHoldTicks = hold
        )
    )
}

private fun stepBeltZBody(phys: PhysicsDefinition, dt: Float, initial: KinematicBody): KinematicBody {
    var coyote = if (initial.grounded) phys.coyoteTicks else (initial.coyoteTicksLeft - 1).coerceAtLeast(0)
    var jumpBuf = (initial.jumpBufferTicksLeft - 1).coerceAtLeast(0)
    var airJumps = if (initial.grounded) 0 else initial.airJumpsUsed
    var vy = initial.vy
    var alt = initial.altitudePx
    var grounded = initial.grounded

    if (jumpBuf > 0) {
        when {
            grounded || coyote > 0 -> {
                vy = phys.jumpVelocityPxPerSec
                grounded = false
                coyote = 0
                jumpBuf = 0
            }
            airJumps < phys.maxAirJumps -> {
                vy = phys.jumpVelocityPxPerSec
                grounded = false
                airJumps++
                jumpBuf = 0
            }
        }
    }

    if (!grounded || vy > 0f) {
        vy = (vy - phys.gravityPxPerSec2 * dt).coerceAtLeast(-phys.maxFallSpeedPxPerSec)
        alt += vy * dt
        if (alt <= 0f) {
            alt = 0f
            if (phys.bouncePercent > 0 && abs(vy) >= BOUNCE_MIN_SPEED) {
                vy = -vy * (phys.bouncePercent / 100f)
                grounded = false
            } else {
                vy = 0f
                grounded = true
                airJumps = 0
                coyote = phys.coyoteTicks
            }
        }
    }

    return initial.copy(
        vx = approachZero(initial.vx, phys.groundFrictionPxPerSec2 * dt),
        vy = vy,
        altitudePx = alt,
        grounded = grounded,
        coyoteTicksLeft = coyote,
        jumpBufferTicksLeft = jumpBuf,
        airJumpsUsed = airJumps,
        inputHoldTicks = (initial.inputHoldTicks - 1).coerceAtLeast(0)
    )
}

internal fun WorldSimulation.stepKinematicPhysics(out: MutableList<WorldSimulationEvent>) {
    val phys = activePhysics() ?: return
    val dt = 1.0f / game.definition.tickRateHz.coerceAtLeast(1)
    val lifeId = game.lifeVitalId

    // Prune stale bodies for dead or removed entities.
    val deadKeys = physicsBodies.keys.filter { key ->
        when {
            key.startsWith("p:") -> {
                val p = players[key.substring(2)]
                p == null || !p.isAlive(lifeId)
            }
            key.startsWith("n:") -> {
                val raw = key.substring(2)
                mapNpcs.values.none { list -> list.any { it.instanceId == raw && it.isAlive } }
            }
            else -> true
        }
    }
    deadKeys.forEach { physicsBodies.remove(it) }

    if (phys.mode == PhysicsMode.SIDE_VIEW) {
        val playerIds = players.keys.sorted()
        for (pid in playerIds) {
            val player = players[pid] ?: continue
            if (!player.isAlive(lifeId)) continue
            val map = maps[player.position.mapId] ?: continue
            val key = "p:$pid"
            val body = physicsBodies[key] ?: KinematicBody(grounded = isGroundedSideView(map, player.position.pixelX, player.position.pixelY, 0))
            val (nx, ny, nextBody) = stepSideViewBody(map, phys, dt, player.position.pixelX, player.position.pixelY, body)
            physicsBodies[key] = nextBody
            if (nx != player.position.pixelX || ny != player.position.pixelY) {
                val ts = map.tileSize
                val tx = floor((nx + ts * 0.5f) / ts).toInt().coerceIn(0, map.width - 1)
                val ty = floor((ny + ts * 0.5f) / ts).toInt().coerceIn(0, map.height - 1)
                val dir = when {
                    nextBody.inputX < -0.1f -> Direction.LEFT
                    nextBody.inputX > 0.1f -> Direction.RIGHT
                    else -> player.position.direction
                }
                val updated = player.copy(
                    position = player.position.copy(
                        tileX = tx,
                        tileY = ty,
                        pixelX = nx,
                        pixelY = ny,
                        direction = dir,
                        altitudePx = 0f
                    )
                )
                players[pid] = updated
                out.add(WorldSimulationEvent.PlayerMoved(updated, map.id, map.id))
                out.add(WorldSimulationEvent.CharacterUpdated(updated))
            }
        }
        val npcKeys = physicsBodies.keys.filter { it.startsWith("n:") }.sorted()
        for (key in npcKeys) {
            val rawId = key.substring(2)
            val body = physicsBodies[key] ?: continue
            for (mapId in mapNpcs.keys.sorted()) {
                val list = mapNpcs[mapId] ?: continue
                val idx = list.indexOfFirst { it.instanceId == rawId && it.isAlive }
                if (idx < 0) continue
                val npc = list[idx]
                val map = maps[mapId] ?: continue
                val sx = npc.bodyX(map.tileSize)
                val sy = npc.bodyY(map.tileSize)
                val (nx, ny, nextBody) = stepSideViewBody(map, phys, dt, sx, sy, body)
                physicsBodies[key] = nextBody
                if (nx != sx || ny != sy) {
                    val ts = map.tileSize
                    val tx = floor((nx + ts * 0.5f) / ts).toInt().coerceIn(0, map.width - 1)
                    val ty = floor((ny + ts * 0.5f) / ts).toInt().coerceIn(0, map.height - 1)
                    val updated = npc.copy(tileX = tx, tileY = ty, subPixel = true, pixelX = nx, pixelY = ny, altitudePx = 0f)
                    list[idx] = updated
                    out.add(WorldSimulationEvent.NpcUpdated(updated))
                }
                break
            }
        }
    } else {
        // BELT_Z: continuous altitude/gravity/juggle/bounce on top of the horizontal plane.
        val allKeys = physicsBodies.keys.sorted()
        for (key in allKeys) {
            val cur = physicsBodies[key] ?: continue
            val next = stepBeltZBody(phys, dt, cur)
            if (key.startsWith("p:")) {
                val pid = key.substring(2)
                val player = players[pid] ?: continue
                physicsBodies[key] = next
                if (next.altitudePx != player.position.altitudePx) {
                    val updated = player.copy(position = player.position.copy(altitudePx = next.altitudePx))
                    players[pid] = updated
                    out.add(WorldSimulationEvent.PlayerMoved(updated, player.position.mapId, player.position.mapId))
                    out.add(WorldSimulationEvent.CharacterUpdated(updated))
                }
            } else if (key.startsWith("n:")) {
                val rawId = key.substring(2)
                var removed = false
                for (mapId in mapNpcs.keys.sorted()) {
                    val list = mapNpcs[mapId] ?: continue
                    val idx = list.indexOfFirst { it.instanceId == rawId && it.isAlive }
                    if (idx < 0) continue
                    val npc = list[idx]
                    if (next.altitudePx != npc.altitudePx) {
                        val updated = npc.copy(altitudePx = next.altitudePx)
                        list[idx] = updated
                        out.add(WorldSimulationEvent.NpcUpdated(updated))
                    }
                    if (next.grounded && next.altitudePx == 0f && next.vy == 0f && next.vx == 0f) {
                        physicsBodies.remove(key)
                        removed = true
                    }
                    break
                }
                if (!removed) physicsBodies[key] = next
            }
        }
    }
}
