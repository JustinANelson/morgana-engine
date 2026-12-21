package com.morgana.domain.sim

import com.morgana.domain.combat.actionDefence
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.MapNpcInstance
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.TileCoord
import com.morgana.domain.stats.VitalState

/** Half the width of a monster's body in pixels: how close two bodies may come when monsters move freely. */
private const val NPC_BODY_RADIUS = 11f

/**
 * One free-movement step of [npc] towards the point ([goalX], [goalY]) (a body centre, map pixels), [speed] pixels long. A step that
 * would enter a blocked tile, or a tile another body holds, or crowd another monster or a player, is dropped; a blocked diagonal slides
 * along whichever axis is open, so monsters walk round corners instead of sticking. Returns [npc] itself when it did not move.
 */
internal fun WorldSimulation.stepNpcPixels(npc: MapNpcInstance, map: MapDefinition, goalX: Float, goalY: Float, speed: Float): MapNpcInstance {
    val ts = map.tileSize
    val px = npc.bodyX(ts)
    val py = npc.bodyY(ts)
    val dx = goalX - (px + ts / 2f)
    val dy = goalY - (py + ts / 2f)
    val dist = kotlin.math.sqrt(dx * dx + dy * dy)
    if (dist < 1f) return npc
    val step = minOf(speed, dist)
    val gap = NPC_BODY_RADIUS * 2f
    val npcs = mapNpcs[map.id].orEmpty()
    val sepRadius = gap * 1.45f
    var sepX = 0f
    var sepY = 0f
    val selfCx = px + ts / 2f
    val selfCy = py + ts / 2f
    for (other in npcs) {
        if (!other.isAlive || other.instanceId == npc.instanceId) continue
        val ox = other.bodyX(ts) + ts / 2f
        val oy = other.bodyY(ts) + ts / 2f
        val sdx = selfCx - ox
        val sdy = selfCy - oy
        val sd = kotlin.math.sqrt(sdx * sdx + sdy * sdy)
        if (sd > 0.5f && sd < sepRadius) {
            val w = (1f - sd / sepRadius) * 0.65f
            sepX += (sdx / sd) * w
            sepY += (sdy / sd) * w
        }
    }
    val steerX = dx / dist + sepX
    val steerY = dy / dist + sepY
    val steerLen = kotlin.math.sqrt(steerX * steerX + steerY * steerY)
    val vx = (if (steerLen > 0.01f) steerX / steerLen else dx / dist) * step
    val vy = (if (steerLen > 0.01f) steerY / steerLen else dy / dist) * step

    fun attempt(mx: Float, my: Float): MapNpcInstance? {
        if (mx == 0f && my == 0f) return null
        val nx = px + mx
        val ny = py + my
        val seamless = layout.isPlaced(map.id)
        if (!seamless && (nx + ts / 2f < 0f || ny + ts / 2f < 0f)) return null
        val tile = TileCoord(kotlin.math.floor((nx + ts / 2f) / ts).toInt(), kotlin.math.floor((ny + ts / 2f) / ts).toInt())
        if (tile != npc.tileCoord) {
            if (!seamless && !map.isInBounds(tile)) return null
            val dir = Direction.fromDelta((tile.x - npc.tileX).coerceIn(-1, 1), (tile.y - npc.tileY).coerceIn(-1, 1)) ?: return null
            if (!canNpcStepTo(map, npc.tileCoord, tile, dir)) return null
        }
        val ncx = nx + ts / 2f
        val ncy = ny + ts / 2f
        // Bodies keep their distance: a step is refused only if it brings it closer than the gap and closer than it already was.
        fun crowds(ox: Float, oy: Float): Boolean {
            val before = kotlin.math.hypot((ox - (px + ts / 2f)).toDouble(), (oy - (py + ts / 2f)).toDouble())
            val after = kotlin.math.hypot((ox - ncx).toDouble(), (oy - ncy).toDouble())
            return after < gap && after < before
        }
        if (npcs.any { it.instanceId != npc.instanceId && it.isAlive && crowds(it.bodyX(ts) + ts / 2f, it.bodyY(ts) + ts / 2f) }) return null
        if (playersOnOrNear(map.id).any { it.isAlive(game.lifeVitalId) && crowds(it.position.pixelX + ts / 2f, it.position.pixelY + ts / 2f) }) return null
        val dir = if (kotlin.math.abs(mx) >= kotlin.math.abs(my)) (if (mx >= 0f) Direction.RIGHT else Direction.LEFT) else (if (my >= 0f) Direction.DOWN else Direction.UP)
        return npc.copy(subPixel = true, pixelX = nx, pixelY = ny, tileX = tile.x, tileY = tile.y, direction = dir)
    }
    return attempt(vx, vy) ?: attempt(vx, 0f) ?: attempt(0f, vy) ?: npc
}

/** One melee strike of [npc] on [target] for [attackDamage] (before the target's defence): damage, armour, defence, death and reflection. Returns the monster afterwards. */
internal fun WorldSimulation.npcStrike(npc: MapNpcInstance, npcDef: com.morgana.domain.content.NpcDefinition, target: com.morgana.domain.entity.CharacterState, attackDamage: Int, map: MapDefinition, out: MutableList<WorldSimulationEvent>): MapNpcInstance {
    var cur = npc
    val playerAttrs = target.effectiveAttributes(game, items)
    val playerArmor = armorOf(target)
    val npcAttrs = game.definition.attributes.associate { a -> a.id to (npcDef.attributes[a.id] ?: a.base) }
    val baseHit = game.meleeDamage(
        attacker = npcAttrs, defender = playerAttrs, weapon = attackDamage.toLong(), armor = playerArmor.toLong(), crit = false
    ).toInt().coerceAtLeast(1)
    val scaledHit = if (game.definition.combat.levelGapDamageScaling) {
        val effLevel = (rolledVariant(cur)?.effectiveLevel(npcDef.level) ?: npcDef.level) + npcLevelShift(cur)
        LevelOffsetRules.scaleNpcDamageToPlayer(baseHit, target.level, effLevel)
    } else baseHit
    // Dodge from gear (rolled or a unique's fixed affix), at most half of all blows. No roll is drawn without it, so older replays are unchanged.
    val dodgeBp = target.equipment.totalDodgeBonusBp(items, game.definition.gearRules).coerceIn(0, MAX_GEAR_DODGE_BP)
    if (dodgeBp > 0 && rng.rollBasisPoints(dodgeBp)) {
        out.add(WorldSimulationEvent.FloatingTextEmitted(mapId = map.id, tileX = target.position.tileX, tileY = target.position.tileY, text = "Dodge", category = "MISS_DODGE", colorHex = "#A3E635"))
        return cur
    }
    val dmg = actionDefence(target, cur.tileX, cur.tileY, scaledHit, out)
    val lifeId = game.lifeVitalId
    val curLife = target.vitals[lifeId]?.cur ?: 0
    val newLife = (curLife - dmg).coerceAtLeast(0)
    var updatedTarget = target.copy(vitals = target.vitals + (lifeId to (target.vitals[lifeId]?.copy(cur = newLife) ?: VitalState(newLife, newLife))))
    out.add(WorldSimulationEvent.FloatingTextEmitted(mapId = map.id, tileX = updatedTarget.position.tileX, tileY = updatedTarget.position.tileY, text = "-$dmg", category = "DAMAGE", colorHex = "#EF4444"))
    updatedTarget = afterStruck(updatedTarget, out)
    if (!updatedTarget.isAlive(lifeId)) {
        updatedTarget = handlePlayerDeath(updatedTarget, map, out)
        cur = cur.copy(targetEntityId = null)
    } else if (updatedTarget.reflectPercent > 0) {
        cur = reflectOntoNpc(cur, npcDef, updatedTarget, dmg, out)
    }
    players[updatedTarget.id] = updatedTarget
    out.add(WorldSimulationEvent.CharacterUpdated(updatedTarget))
    return cur
}

/** Starts a telegraphed strike: the monster stops, its zone is fixed now, and the client is told to draw the warning for the wind-up. */
internal fun WorldSimulation.beginTelegraph(npc: MapNpcInstance, def: com.morgana.domain.content.NpcDefinition, target: com.morgana.domain.entity.CharacterState, ts: Int, out: MutableList<WorldSimulationEvent>): MapNpcInstance {
    val cx = npc.bodyX(ts) + ts / 2f
    val cy = npc.bodyY(ts) + ts / 2f
    val tx = target.position.pixelX + ts / 2f
    val ty = target.position.pixelY + ts / 2f
    var ex = tx
    var ey = ty
    when (def.telegraphKind) {
        "lunge" -> {
            val d = kotlin.math.hypot((tx - cx).toDouble(), (ty - cy).toDouble()).toFloat().coerceAtLeast(1f)
            val len = def.telegraphLengthPixels.coerceAtLeast(ts).toFloat()
            ex = cx + (tx - cx) / d * len
            ey = cy + (ty - cy) / d * len
        }
        "slam" -> { ex = cx; ey = cy }
    }
    val effect = if (def.telegraphKind == "lunge") "telegraph_line" else "telegraph_circle"
    out.add(WorldSimulationEvent.SkillEffect(npc.mapId, npc.tileX, npc.tileY, effect, cx, cy, ex, ey, def.telegraphRadiusPixels.toFloat(), 0, def.telegraphTicks, npc.instanceId))
    val dir = if (kotlin.math.abs(tx - cx) >= kotlin.math.abs(ty - cy)) (if (tx >= cx) Direction.RIGHT else Direction.LEFT) else (if (ty >= cy) Direction.DOWN else Direction.UP)
    return npc.copy(direction = dir, windUpUntil = currentTick + def.telegraphTicks, windUpX = ex, windUpY = ey)
}

/** The wind-up is over: a lunge dashes along its line, then every player inside the zone is struck. */
internal fun WorldSimulation.resolveTelegraph(npc: MapNpcInstance, def: com.morgana.domain.content.NpcDefinition, map: MapDefinition, attackDamage: Int, out: MutableList<WorldSimulationEvent>): MapNpcInstance {
    val ts = map.tileSize
    val sx = npc.bodyX(ts) + ts / 2f
    val sy = npc.bodyY(ts) + ts / 2f
    var cur = npc
    if (def.telegraphKind == "lunge") {
        for (i in 0 until 10) {
            val moved = stepNpcPixels(cur, map, npc.windUpX, npc.windUpY, 18f)
            if (moved === cur) break
            cur = moved
        }
    }
    val ex = cur.bodyX(ts) + ts / 2f
    val ey = cur.bodyY(ts) + ts / 2f
    val reach = def.telegraphRadiusPixels + 12f
    val victims = playersOnOrNear(map.id).filter { p ->
        if (!p.isAlive(game.lifeVitalId) || p.isFlying) false else {
            val px = p.position.pixelX + ts / 2f
            val py = p.position.pixelY + ts / 2f
            when (def.telegraphKind) {
                "lunge" -> segmentDistance2(sx, sy, ex, ey, px, py) <= reach * reach
                "slam" -> kotlin.math.hypot((px - ex).toDouble(), (py - ey).toDouble()) <= reach
                else -> kotlin.math.hypot((px - npc.windUpX).toDouble(), (py - npc.windUpY).toDouble()) <= reach
            }
        }
    }
    for (v in victims) cur = npcStrike(cur, def, v, attackDamage, map, out)
    return cur.copy(windUpUntil = 0L, lastAttackTick = currentTick)
}

internal fun WorldSimulation.canNpcStepTo(map: MapDefinition, from: TileCoord, to: TileCoord, dir: Direction): Boolean {
    if (!map.isInBounds(to) || !map.isInBounds(from)) {
        // A step over a border in a seamless world: walkable if the tile on the other side is, and nothing stands on it.
        return walkableThrough(map, from, to, dir, isNpc = true) && !bodyAtTileThrough(map, to.x, to.y)
    }
    val unlocked = unlockedDoors[map.id]?.keys ?: emptySet()
    val depleted = mapResources[map.id]?.filterValues { it.depleted }?.keys ?: emptySet()
    if (!map.canTraverse(from, to, dir, isNpc = true, unlockedDoors = unlocked, depletedResources = depleted)) {
        return false
    }
    if (isTileBlockedByObject(map.id, to.x, to.y)) return false
    val occupiedByPlayer = players.values.any {
        it.isAlive(game.lifeVitalId) && it.position.mapId == map.id && it.position.tileX == to.x && it.position.tileY == to.y
    }
    if (occupiedByPlayer) return false
    val occupiedByNpc = mapNpcs[map.id]?.any {
        it.isAlive && it.tileX == to.x && it.tileY == to.y
    } ?: false
    return !occupiedByNpc
}

/** The most a character's gear can raise their chance to dodge a monster's melee blow: 50%. */
private const val MAX_GEAR_DODGE_BP = 5_000
