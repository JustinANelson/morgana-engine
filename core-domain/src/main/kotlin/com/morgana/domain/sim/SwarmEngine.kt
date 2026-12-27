package com.morgana.domain.sim

import com.morgana.domain.game.SwarmRulesDefinition
import com.morgana.domain.spatial.TileCoord
import kotlinx.serialization.Serializable
import kotlin.math.abs
import kotlin.math.floor
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.min

/**
 * Lightweight, non-AI-tree swarm entity optimized for high-density horde/bullet-heaven encounters.
 * Zero per-entity inventory, dialogue, or loot tables; pure deterministic steering, separation,
 * projectile hit checks, and contact damage on the 20 TPS simulation tick.
 */
@Serializable
data class SwarmEntity(
    val id: Int,
    val kind: String,
    val spriteId: Int,
    val x: Float,
    val y: Float,
    val hp: Int,
    val maxHp: Int,
    val speedTilesPerSec: Float,
    val damage: Int,
    val radiusTiles: Float = 0.35f,
    val nextContactTick: Long = 0L
)

private const val SWARM_PLAYER_HIT_RADIUS = 0.45f
private const val SWARM_PROJ_HIT_PAD = 0.55f

private fun swarmCellKey(cx: Int, cy: Int): Long =
    (cx.toLong() shl 32) or (cy.toLong() and 0xffffffffL)

/**
 * Spawns [count] lightweight swarm entities around ([x], [y]) on [mapId], respecting `maxEntitiesPerMap`.
 * Returns the list of newly spawned entities.
 */
fun WorldSimulation.spawnSwarm(
    mapId: Int,
    kind: String,
    spriteId: Int,
    x: Float,
    y: Float,
    count: Int = 1,
    spreadTiles: Float = 0f,
    hp: Int = 10,
    speed: Float = 0f,
    damage: Int = 5,
    radiusTiles: Float = 0.35f,
    out: MutableList<WorldSimulationEvent> = mutableListOf()
): List<SwarmEntity> {
    if (!systemOn(OptionalModule.SWARM.configKey)) return emptyList()
    val rules = game.definition.swarm ?: SwarmRulesDefinition(enabled = true)
    if (game.definition.swarm != null && !rules.enabled) return emptyList()
    val map = maps[mapId] ?: return emptyList()
    val list = mapSwarms.getOrPut(mapId) { mutableListOf() }
    val room = rules.maxEntitiesPerMap - list.size
    if (room <= 0 || count <= 0) return emptyList()
    val toSpawn = min(room, count)
    val maxX = max(0f, map.width - 1f)
    val maxY = max(0f, map.height - 1f)
    val clampedHp = max(1, hp)
    val resolvedSpeed = if (speed > 0f) speed else rules.defaultSpeedTilesPerSec
    val clampedRadius = radiusTiles.coerceIn(0.15f, 1.5f)
    val spawned = ArrayList<SwarmEntity>(toSpawn)
    val safeKind = kind.ifBlank { "swarm" }.take(32)
    for (i in 0 until toSpawn) {
        val ox = if (spreadTiles > 0f) ((rng.nextInt(2001) - 1000) / 1000f) * spreadTiles else 0f
        val oy = if (spreadTiles > 0f) ((rng.nextInt(2001) - 1000) / 1000f) * spreadTiles else 0f
        val sx = (x + ox).coerceIn(0f, maxX)
        val sy = (y + oy).coerceIn(0f, maxY)
        val entity = SwarmEntity(
            id = nextSwarmId++,
            kind = safeKind,
            spriteId = spriteId,
            x = sx,
            y = sy,
            hp = clampedHp,
            maxHp = clampedHp,
            speedTilesPerSec = resolvedSpeed,
            damage = max(0, damage),
            radiusTiles = clampedRadius,
            nextContactTick = 0L
        )
        list.add(entity)
        spawned.add(entity)
    }
    out.add(WorldSimulationEvent.SwarmSnapshotChanged(mapId, list.toList()))
    return spawned
}

/** Clears all swarm entities on [mapId] (or only those matching [kind] when non-blank). */
fun WorldSimulation.clearSwarm(
    mapId: Int,
    kind: String? = null,
    out: MutableList<WorldSimulationEvent> = mutableListOf()
): Int {
    if (!systemOn(OptionalModule.SWARM.configKey)) return 0
    val list = mapSwarms[mapId] ?: return 0
    val filter = kind?.takeIf { it.isNotBlank() }
    val before = list.size
    if (filter == null) {
        list.clear()
    } else {
        list.removeAll { it.kind == filter }
    }
    val removed = before - list.size
    if (removed > 0) {
        if (list.isEmpty()) mapSwarms.remove(mapId)
        out.add(WorldSimulationEvent.SwarmSnapshotChanged(mapId, list.toList()))
    }
    return removed
}

/** Returns the live swarm count on [mapId] (optionally filtered by [kind]). */
fun WorldSimulation.swarmCount(mapId: Int, kind: String? = null): Int {
    val list = mapSwarms[mapId] ?: return 0
    val filter = kind?.takeIf { it.isNotBlank() } ?: return list.size
    return list.count { it.kind == filter }
}

/**
 * Deterministic 20 TPS swarm tick: steers toward nearest alive player, applies lightweight spatial-grid
 * separation, checks player projectile hits, and applies contact damage with cooldown.
 * Fast-paths immediately when no map has active swarm entities.
 */
internal fun WorldSimulation.tickSwarms(out: MutableList<WorldSimulationEvent>) {
    if (mapSwarms.isEmpty()) return
    val rules = game.definition.swarm ?: SwarmRulesDefinition(enabled = true)
    val lifeId = game.lifeVitalId
    val sepRadius = rules.separationRadiusTiles.coerceIn(0.1f, 4.0f)
    val sepSq = sepRadius * sepRadius
    val contactCooldown = rules.contactDamageCooldownTicks.coerceAtLeast(1).toLong()
    val tickDtSec = 1.0f / game.definition.tickRateHz.coerceAtLeast(1)

    val mapIds = mapSwarms.keys.sorted()
    for (mapId in mapIds) {
        val list = mapSwarms[mapId] ?: continue
        if (list.isEmpty()) {
            mapSwarms.remove(mapId)
            continue
        }
        val map = maps[mapId] ?: run {
            mapSwarms.remove(mapId)
            continue
        }
        val maxX = max(0f, map.width - 1f)
        val maxY = max(0f, map.height - 1f)

        val alivePlayers = players.values
            .filter { it.position.mapId == mapId && it.isAlive(lifeId) }
            .sortedBy { it.id }

        // Build deterministic 1-tile spatial grid for lightweight separation.
        val grid = linkedMapOf<Long, MutableList<Int>>()
        for (idx in list.indices) {
            val e = list[idx]
            val key = swarmCellKey(floor(e.x).toInt(), floor(e.y).toInt())
            grid.getOrPut(key) { mutableListOf() }.add(idx)
        }

        val updated = ArrayList<SwarmEntity>(list.size)
        for (idx in list.indices) {
            val e = list[idx]
            var nx = e.x
            var ny = e.y
            var vx = 0f
            var vy = 0f

            // Steer toward nearest alive player.
            if (alivePlayers.isNotEmpty() && e.speedTilesPerSec > 0f) {
                var bestDist = Float.MAX_VALUE
                var bestDx = 0f
                var bestDy = 0f
                for (p in alivePlayers) {
                    val px = p.position.pixelX / 32f
                    val py = p.position.pixelY / 32f
                    val dx = px - e.x
                    val dy = py - e.y
                    val d = hypot(dx, dy)
                    if (d < bestDist) {
                        bestDist = d
                        bestDx = dx
                        bestDy = dy
                    }
                }
                if (bestDist > 0.05f) {
                    val step = min(bestDist, e.speedTilesPerSec * tickDtSec)
                    vx += (bestDx / bestDist) * step
                    vy += (bestDy / bestDist) * step
                }
            }

            // Separation push from neighboring cells.
            val cx = floor(e.x).toInt()
            val cy = floor(e.y).toInt()
            var pushX = 0f
            var pushY = 0f
            var neighbors = 0
            for (dy in -1..1) {
                for (dx in -1..1) {
                    val bucket = grid[swarmCellKey(cx + dx, cy + dy)] ?: continue
                    for (otherIdx in bucket) {
                        if (otherIdx == idx) continue
                        val o = list[otherIdx]
                        val sdx = e.x - o.x
                        val sdy = e.y - o.y
                        val dSq = sdx * sdx + sdy * sdy
                        if (dSq > 0.0001f && dSq < sepSq) {
                            val d = hypot(sdx, sdy)
                            val weight = (sepRadius - d) / sepRadius
                            pushX += (sdx / d) * weight * 0.12f
                            pushY += (sdy / d) * weight * 0.12f
                            neighbors++
                            if (neighbors >= 8) break
                        }
                    }
                    if (neighbors >= 8) break
                }
                if (neighbors >= 8) break
            }
            nx = (nx + vx + pushX).coerceIn(0f, maxX)
            ny = (ny + vy + pushY).coerceIn(0f, maxY)

            val tx = floor(nx + 0.5f).toInt()
            val ty = floor(ny + 0.5f).toInt()
            val cell = map.getCell(tx, ty)
            if (cell != null && cell.isBlocked) {
                nx = e.x
                ny = e.y
            }
            updated.add(e.copy(x = nx, y = ny))
        }

        // Check player projectiles against swarm entities.
        val projectiles = mapProjectiles[mapId]
        val consumedProjIds = mutableSetOf<String>()
        if (projectiles != null && projectiles.isNotEmpty()) {
            for (pi in projectiles.indices) {
                val proj = projectiles[pi]
                if (!proj.isFromPlayer) continue
                val px = if (proj.free) proj.px / 32f else proj.currentTileX.toFloat()
                val py = if (proj.free) proj.py / 32f else proj.currentTileY.toFloat()
                var updatedProj = proj
                var hitAny = false
                for (si in updated.indices) {
                    val se = updated[si]
                    if (se.hp <= 0) continue
                    val hitKey = "swarm:${se.id}"
                    if (hitKey in updatedProj.hitEntityIds) continue
                    val hitDist = se.radiusTiles + SWARM_PROJ_HIT_PAD
                    if (abs(se.x - px) <= hitDist && abs(se.y - py) <= hitDist &&
                        hypot(se.x - px, se.y - py) <= hitDist
                    ) {
                        updated[si] = se.copy(hp = se.hp - proj.damage)
                        hitAny = true
                        if (proj.pierce) {
                            updatedProj = updatedProj.copy(hitEntityIds = updatedProj.hitEntityIds + hitKey)
                        } else {
                            consumedProjIds.add(proj.projectileId)
                            break
                        }
                    }
                }
                if (hitAny && proj.pierce) {
                    projectiles[pi] = updatedProj
                }
            }
            if (consumedProjIds.isNotEmpty()) {
                projectiles.removeAll { it.projectileId in consumedProjIds }
                out.add(WorldSimulationEvent.ProjectilesChanged(mapId, projectiles.toList()))
            }
        }

        // Remove slain swarm entities and process contact damage against alive players.
        val survivors = ArrayList<SwarmEntity>(updated.size)
        for (raw in updated) {
            if (raw.hp <= 0) continue
            var e = raw
            if (e.damage > 0 && currentTick >= e.nextContactTick && alivePlayers.isNotEmpty()) {
                for (p in alivePlayers) {
                    val live = players[p.id] ?: continue
                    if (!live.isAlive(lifeId)) continue
                    val px = live.position.pixelX / 32f
                    val py = live.position.pixelY / 32f
                    val reach = e.radiusTiles + SWARM_PLAYER_HIT_RADIUS
                    if (hypot(e.x - px, e.y - py) <= reach) {
                        val life = live.vitals[lifeId]
                        if (life != null) {
                            val newCur = max(0, life.cur - e.damage)
                            val updatedPlayer = live.copy(vitals = live.vitals + (lifeId to life.copy(cur = newCur)))
                            players[live.id] = updatedPlayer
                            out.add(WorldSimulationEvent.CharacterUpdated(updatedPlayer))
                            out.add(
                                WorldSimulationEvent.FloatingTextEmitted(
                                    mapId = mapId,
                                    tileX = live.position.tileX,
                                    tileY = live.position.tileY,
                                    text = "-${e.damage}",
                                    category = "DAMAGE",
                                    colorHex = "#ef4444"
                                )
                            )
                        }
                        e = e.copy(nextContactTick = currentTick + contactCooldown)
                        break
                    }
                }
            }
            survivors.add(e)
        }

        if (survivors.isEmpty()) {
            mapSwarms.remove(mapId)
            out.add(WorldSimulationEvent.SwarmSnapshotChanged(mapId, emptyList()))
        } else {
            list.clear()
            list.addAll(survivors)
            out.add(WorldSimulationEvent.SwarmSnapshotChanged(mapId, list.toList()))
        }
    }
}
