package com.morgana.domain.systems

import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.MapNpcInstance
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapMoral
import com.morgana.domain.sim.GameSystem
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.sim.TickParticipant
import com.morgana.domain.sim.TickStage
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.sim.applyDamageToNpc
import com.morgana.domain.sim.isHostileNpc
import com.morgana.domain.spatial.Direction
import com.morgana.domain.stats.VitalState
import kotlin.math.abs
import kotlin.math.max

private const val COMPANION_PREFIX = "companion-"

private fun companionInstanceId(ownerId: String, npcId: Int) = "$COMPANION_PREFIX$ownerId-$npcId"

/** The companion's damage for an owner of [ownerLevel]: `attackDamage` grown by `damagePerOwnerLevelPercent` per level above the first. */
internal fun companionDamage(def: NpcDefinition, ownerLevel: Int): Int {
    val traits = def.companion ?: return 0
    return (def.attackDamage.toLong() * (100 + (ownerLevel - 1).coerceAtLeast(0) * traits.damagePerOwnerLevelPercent) / 100)
        .toInt().coerceAtLeast(1)
}

/**
 * Companions as a system: allies that scripts attach to a character (`world.set_companions`, `CharacterState.companionNpcIds`).
 * Each tick every companion is placed beside its character, follows it across maps and instances, engages the nearest monster
 * near its character (one already hunting the character first) and strikes it in melee or from range, its damage counting as
 * the character's. See `CompanionTraits`.
 */
object CompanionSystem : TickParticipant, GameSystem {
    override val key: String = OptionalModule.COMPANIONS.configKey
    override val stage = TickStage.AFTER_EVENTS

    override fun onTick(sim: WorldSimulation, out: MutableList<WorldSimulationEvent>) = sim.tickCompanions(out)
}

internal fun WorldSimulation.tickCompanions(out: MutableList<WorldSimulationEvent>) {
    // Companions whose character left or no longer has them along go away.
    for ((_, list) in mapNpcs) {
        val gone = list.filter { n ->
            n.instanceId.startsWith(COMPANION_PREFIX) && players[n.ownerId]?.companionNpcIds?.contains(n.npcId) != true
        }
        if (gone.isEmpty()) continue
        list.removeAll(gone.toSet())
        for (c in gone) out.add(WorldSimulationEvent.NpcUpdated(c.copy(vitals = goneLife(c), respawnAtTick = 0L)))
    }
    for (owner in players.values.toList()) {
        if (owner.companionNpcIds.isEmpty()) continue
        val map = maps[owner.position.mapId] ?: continue
        for (npcId in owner.companionNpcIds) {
            val def = npcs[npcId]?.takeIf { it.companion != null } ?: continue
            val traits = def.companion ?: continue
            val id = companionInstanceId(owner.id, npcId)
            var live = mapNpcs.values.firstNotNullOfOrNull { l -> l.firstOrNull { it.instanceId == id } }
            if (!traits.followInSafeZone && map.moral == MapMoral.SAFE_ZONE) {
                if (live != null) {
                    mapNpcs[live.mapId]?.removeAll { it.instanceId == id }
                    out.add(WorldSimulationEvent.NpcUpdated(live.copy(vitals = goneLife(live), respawnAtTick = 0L)))
                }
                continue
            }
            if (live != null && live.mapId != map.id) {
                val stale = live
                mapNpcs[stale.mapId]?.removeAll { it.instanceId == id }
                out.add(WorldSimulationEvent.NpcUpdated(stale.copy(vitals = goneLife(stale), respawnAtTick = 0L)))
                live = null
            }
            if (live == null) placeCompanion(owner, def, map, out) else stepCompanion(owner, live, def, map, out)
        }
    }
}

private fun WorldSimulation.goneLife(n: MapNpcInstance): Map<String, VitalState> =
    n.vitals + (game.lifeVitalId to VitalState(0, n.vitals[game.lifeVitalId]?.max ?: 1))

private fun WorldSimulation.placeCompanion(owner: CharacterState, def: NpcDefinition, map: MapDefinition, out: MutableList<WorldSimulationEvent>) {
    val list = mapNpcs.getOrPut(map.id) { mutableListOf() }
    val ox = owner.position.tileX
    val oy = owner.position.tileY
    val (fx, fy) = when (owner.position.direction.primaryCardinal()) {
        Direction.UP -> 0 to -1
        Direction.DOWN -> 0 to 1
        Direction.LEFT -> -1 to 0
        Direction.RIGHT -> 1 to 0
        else -> 0 to 1
    }
    val bx = -fx
    val by = -fy
    val ring = listOf(
        bx to by,
        (if (fx == 0) -1 else bx) to (if (fy == 0) -1 else by),
        (if (fx == 0) 1 else bx) to (if (fy == 0) 1 else by),
        (if (fx == 0) -1 else 0) to (if (fy == 0) -1 else 0),
        (if (fx == 0) 1 else 0) to (if (fy == 0) 1 else 0),
        (bx * 2) to (by * 2),
        (if (fx == 0) -1 else fx) to (if (fy == 0) -1 else fy),
        (if (fx == 0) 1 else fx) to (if (fy == 0) 1 else fy),
        fx to fy,
        -2 to 0, 2 to 0, 0 to 2, 0 to -2
    ).distinct()
    val spot = ring.map { (dx, dy) -> ox + dx to oy + dy }.firstOrNull { (x, y) ->
        map.isInBounds(x, y) && map.getCell(x, y)?.isBlocked != true && list.none { it.isAlive && it.tileX == x && it.tileY == y }
    } ?: (ox to oy)
    val compLevel = (owner.variables["comp_lv_${def.id - 10}"] ?: owner.level).coerceIn(1, 99)
    val bonusHp = (owner.variables["comp_hp_${def.id - 10}"] ?: 0).coerceAtLeast(0)
    val baseVitals = spawnVitalsForNpc(def, null)
    val scaledVitals = if (compLevel > 1 || bonusHp > 0) {
        val v = baseVitals[game.lifeVitalId]
        if (v != null) {
            val scaledMax = v.max + (compLevel - 1) * 28 + bonusHp
            baseVitals + (game.lifeVitalId to VitalState(scaledMax, scaledMax))
        } else baseVitals
    } else baseVitals
    val c = MapNpcInstance(
        instanceId = companionInstanceId(owner.id, def.id), spawnSlotIndex = -1, npcId = def.id, mapId = map.id,
        tileX = spot.first, tileY = spot.second, homeX = spot.first, homeY = spot.second,
        vitals = scaledVitals, ownerId = owner.id, direction = owner.position.direction
    )
    list.add(c)
    out.add(WorldSimulationEvent.NpcUpdated(c))
}

private fun WorldSimulation.stepCompanion(owner: CharacterState, start: MapNpcInstance, def: NpcDefinition, map: MapDefinition, out: MutableList<WorldSimulationEvent>) {
    if (!start.isAlive) return
    val traits = def.companion ?: return
    val list = mapNpcs[start.mapId] ?: return
    var me = start
    run {
        val compLevel = (owner.variables["comp_lv_${def.id - 10}"] ?: owner.level).coerceIn(1, 99)
        val bonusHp = (owner.variables["comp_hp_${def.id - 10}"] ?: 0).coerceAtLeast(0)
        val baseMax = def.vitals[game.lifeVitalId] ?: 100
        val targetMax = baseMax + (compLevel - 1) * 28 + bonusHp
        val curVital = me.vitals[game.lifeVitalId]
        if (curVital != null && curVital.max < targetMax) {
            val delta = targetMax - curVital.max
            me = me.copy(vitals = me.vitals + (game.lifeVitalId to VitalState((curVital.cur + delta).coerceAtMost(targetMax), targetMax)))
            list[list.indexOfFirst { it.instanceId == me.instanceId }] = me
            out.add(WorldSimulationEvent.NpcUpdated(me))
        }
    }
    val ox = owner.position.tileX
    val oy = owner.position.tileY
    fun cheb(ax: Int, ay: Int, bx: Int, by: Int) = max(abs(ax - bx), abs(ay - by))

    // 1. A monster near its character: one hunting the character first, then the nearest to the companion.
    // Tactics (`party_order`): 0 = Balanced, 1 = Aggressive (+range/+15% dmg), 2 = Defensive (guard owner only, tight follow).
    val order = owner.variables["party_order"] ?: 0
    // Defensive / Triage order: ranged (Invoker) companions heal the owner when HP drops below 60%.
    if (order == 2 && traits.attackRangeTiles >= 3 && owner.isAlive(game.lifeVitalId) && !owner.isGhost) {
        val ownerHp = owner.vitals[game.lifeVitalId]
        if (ownerHp != null && ownerHp.max > 0 && ownerHp.cur * 100 < ownerHp.max * 60 && currentTick - me.lastAttackTick >= def.attackSpeedTicks * 2) {
            val healAmt = (ownerHp.max * 20 / 100).coerceAtLeast(10)
            val nextHp = (ownerHp.cur + healAmt).coerceAtMost(ownerHp.max)
            val healedOwner = owner.copy(vitals = owner.vitals + (game.lifeVitalId to ownerHp.copy(cur = nextHp)))
            players[owner.id] = healedOwner
            val dir = Direction.fromDelta((ox - me.tileX).coerceIn(-1, 1), (oy - me.tileY).coerceIn(-1, 1)) ?: me.direction
            me = me.copy(direction = dir, lastAttackTick = currentTick)
            list[list.indexOfFirst { it.instanceId == me.instanceId }] = me
            out.add(WorldSimulationEvent.NpcUpdated(me))
            out.add(WorldSimulationEvent.CharacterUpdated(healedOwner))
            out.add(WorldSimulationEvent.AnimationTriggered(map.id, ox, oy, 15, casterEntityId = me.instanceId))
            out.add(WorldSimulationEvent.FloatingTextEmitted(map.id, ox, oy, "+$healAmt", "HEAL", "#4ADE80", targetCharacterId = owner.id))
            return
        }
    }
    val holdUntilTick = (owner.variables["party_hold_until_tick"] ?: 0).toLong()
    val holdingFire = holdUntilTick > currentTick
    val engageRange = if (order == 1) traits.engageRangeTiles + 2 else traits.engageRangeTiles
    val followDist = if (order == 2) 1 else traits.followDistance
    val fighting = !holdingFire && traits.engageRangeTiles > 0 && owner.isAlive(game.lifeVitalId) && !owner.isGhost
    val foe = if (!fighting) null else list
        .filter {
            isHostileNpc(it) && it.ownerId == null &&
                cheb(it.tileX, it.tileY, ox, oy) <= engageRange &&
                (order != 2 || it.targetEntityId == owner.id)
        }
        .minWithOrNull(compareBy({ if (it.targetEntityId == owner.id) 0 else 1 }, { cheb(it.tileX, it.tileY, me.tileX, me.tileY) }, { it.instanceId }))

    if (cheb(me.tileX, me.tileY, ox, oy) > traits.regroupTiles) {
        list.removeAll { it.instanceId == me.instanceId }
        out.add(WorldSimulationEvent.NpcUpdated(me.copy(vitals = goneLife(me), respawnAtTick = 0L)))
        placeCompanion(owner, def, map, out)
        return
    }

    if (foe != null) {
        val reach = cheb(me.tileX, me.tileY, foe.tileX, foe.tileY)
        val inReach = reach <= traits.attackRangeTiles && (reach <= 1 || com.morgana.domain.script.ScriptTileQueries.lineOfSight(map, me.tileX, me.tileY, foe.tileX, foe.tileY) { x, y ->
            map.getCell(x, y)?.isBlocked == true
        })
        if (inReach) {
            if (currentTick - me.lastAttackTick >= def.attackSpeedTicks) {
                val dir = Direction.fromDelta((foe.tileX - me.tileX).coerceIn(-1, 1), (foe.tileY - me.tileY).coerceIn(-1, 1)) ?: me.direction
                me = me.copy(direction = dir, lastAttackTick = currentTick)
                list[list.indexOfFirst { it.instanceId == me.instanceId }] = me
                out.add(WorldSimulationEvent.NpcUpdated(me))
                if (traits.attackAnimationId != 0) {
                    out.add(WorldSimulationEvent.AnimationTriggered(foe.mapId, foe.tileX, foe.tileY, traits.attackAnimationId, casterEntityId = me.instanceId))
                }
                val compLevel = (owner.variables["comp_lv_${def.id - 10}"] ?: owner.level).coerceIn(1, 99)
                val bonusAtk = (owner.variables["comp_atk_${def.id - 10}"] ?: 0).coerceAtLeast(0)
                val baseDmg = companionDamage(def, compLevel) + bonusAtk
                val finalDmg = if (order == 1) (baseDmg * 115 / 100).coerceAtLeast(1) else baseDmg
                applyDamageToNpc(owner, foe, finalDmg, isCrit = false, out = out)
            }
            return
        }
        val dist = abs(me.tileX - ox) + abs(me.tileY - oy)
        val stepTicks = if (dist >= 4) 2L else def.moveSpeedTicks.coerceIn(2, 3).toLong()
        if (currentTick - me.lastMoveTick >= stepTicks) stepFollowerToward(owner, me, foe.tileX to foe.tileY, map, list, out)
        return
    }

    // 2. Otherwise keep near its character.
    val dist = abs(me.tileX - ox) + abs(me.tileY - oy)
    val stepTicks = if (dist >= 4) 2L else def.moveSpeedTicks.coerceIn(2, 3).toLong()
    if (dist > followDist && currentTick - me.lastMoveTick >= stepTicks) {
        stepFollowerToward(owner, me, ox to oy, map, list, out)
    }
}
