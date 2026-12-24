package com.morgana.domain.systems

import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.entity.WorldObject
import com.morgana.domain.game.WorldObjectBehavior
import com.morgana.domain.game.WorldObjectBehaviorKind
import com.morgana.domain.game.WorldObjectBehaviorTarget
import com.morgana.domain.game.WorldObjectKind
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.sim.handleNpcKilled
import com.morgana.domain.stats.VitalState

/**
 * Deterministic declarative behaviors for placed [WorldObject]s ticked by [WorldStateSystem]:
 * - `turret`: strikes the nearest hostile monster within `rangeTiles` for `damage`.
 * - `aura`: adjusts `vitalId` by `amount` on matching nearby players or enemies.
 * - `producer`: increments `data[outputKey]` by `outputAmount` up to `outputCap` (setting `readyLook` on cap).
 * - `decay`: subtracts `damage` HP each pulse and removes with reason `"decayed"` at 0 HP.
 */
internal fun runObjectBehavior(
    sim: WorldSimulation,
    obj: WorldObject,
    kind: WorldObjectKind,
    behavior: WorldObjectBehavior,
    out: MutableList<WorldSimulationEvent>
) {
    when (behavior.kind) {
        WorldObjectBehaviorKind.TURRET -> tickTurret(sim, obj, kind, behavior, out)
        WorldObjectBehaviorKind.AURA -> tickAura(sim, obj, kind, behavior, out)
        WorldObjectBehaviorKind.PRODUCER -> tickProducer(sim, obj, kind, behavior, out)
        WorldObjectBehaviorKind.DECAY -> tickDecay(sim, obj, behavior, out)
    }
}

private fun footprintChebyshev(obj: WorldObject, kind: WorldObjectKind, x: Int, y: Int): Int {
    val maxX = obj.tileX + kind.widthTiles.coerceAtLeast(1) - 1
    val maxY = obj.tileY + kind.heightTiles.coerceAtLeast(1) - 1
    val dx = when {
        x < obj.tileX -> obj.tileX - x
        x > maxX -> x - maxX
        else -> 0
    }
    val dy = when {
        y < obj.tileY -> obj.tileY - y
        y > maxY -> y - maxY
        else -> 0
    }
    return maxOf(dx, dy)
}

private fun tickTurret(
    sim: WorldSimulation,
    obj: WorldObject,
    kind: WorldObjectKind,
    behavior: WorldObjectBehavior,
    out: MutableList<WorldSimulationEvent>
) {
    val list = sim.mapNpcs[obj.mapId] ?: return
    val targetIdx = list.indices
        .filter { i ->
            val npc = list[i]
            val def = sim.npcs[npc.npcId] ?: return@filter false
            npc.isAlive(sim.game.lifeVitalId) &&
                npc.ownerId == null &&
                (def.behavior == NpcBehavior.ATTACK_ON_SIGHT || def.behavior == NpcBehavior.GUARD) &&
                footprintChebyshev(obj, kind, npc.tileX, npc.tileY) <= behavior.rangeTiles
        }
        .minWithOrNull(compareBy({ footprintChebyshev(obj, kind, list[it].tileX, list[it].tileY) }, { list[it].instanceId }))
        ?: return
    val target = list[targetIdx]
    val def = sim.npcs[target.npcId] ?: return
    val lifeId = sim.game.lifeVitalId
    val cur = target.vitals[lifeId]?.cur ?: return
    val dmg = behavior.damage.coerceAtLeast(1)
    val next = (cur - dmg).coerceAtLeast(0)
    var updated = target.copy(
        vitals = target.vitals + (lifeId to (target.vitals[lifeId]?.copy(cur = next) ?: VitalState(next, next)))
    )
    out.add(WorldSimulationEvent.FloatingTextEmitted(obj.mapId, target.tileX, target.tileY, "-$dmg", "DAMAGE", "#F59E0B"))
    if (behavior.animationId > 0) {
        out.add(WorldSimulationEvent.AnimationTriggered(obj.mapId, target.tileX, target.tileY, behavior.animationId))
    }
    if (!updated.isAlive(lifeId)) {
        val owner = obj.ownerCharacterId?.let { sim.players[it] }
        updated = sim.handleNpcKilled(updated, def, owner, out)
    }
    list[targetIdx] = updated
    out.add(WorldSimulationEvent.NpcUpdated(updated))
}

private fun tickAura(
    sim: WorldSimulation,
    obj: WorldObject,
    kind: WorldObjectKind,
    behavior: WorldObjectBehavior,
    out: MutableList<WorldSimulationEvent>
) {
    val delta = behavior.amount
    if (delta == 0) return
    val vitalId = behavior.vitalId.ifBlank { sim.game.lifeVitalId }
    if (behavior.target == WorldObjectBehaviorTarget.ENEMIES) {
        val list = sim.mapNpcs[obj.mapId] ?: return
        for (idx in list.indices) {
            val npc = list[idx]
            val def = sim.npcs[npc.npcId] ?: continue
            if (!npc.isAlive(sim.game.lifeVitalId) || npc.ownerId != null) continue
            if (def.behavior != NpcBehavior.ATTACK_ON_SIGHT && def.behavior != NpcBehavior.GUARD) continue
            if (footprintChebyshev(obj, kind, npc.tileX, npc.tileY) > behavior.rangeTiles) continue
            val state = npc.vitals[vitalId] ?: continue
            val next = (state.cur + delta).coerceIn(0, state.max)
            if (next == state.cur) continue
            var updated = npc.copy(vitals = npc.vitals + (vitalId to state.copy(cur = next)))
            if (behavior.animationId > 0) {
                out.add(WorldSimulationEvent.AnimationTriggered(obj.mapId, npc.tileX, npc.tileY, behavior.animationId))
            }
            if (!updated.isAlive(sim.game.lifeVitalId)) {
                val owner = obj.ownerCharacterId?.let { sim.players[it] }
                updated = sim.handleNpcKilled(updated, def, owner, out)
            }
            list[idx] = updated
            out.add(WorldSimulationEvent.NpcUpdated(updated))
        }
        return
    }
    val owner = obj.ownerCharacterId?.let { sim.players[it] }
    val candidates = sim.players.values
        .filter { it.position.mapId == obj.mapId && it.isAlive(sim.game.lifeVitalId) }
        .filter { footprintChebyshev(obj, kind, it.position.tileX, it.position.tileY) <= behavior.rangeTiles }
        .filter { p ->
            when (behavior.target) {
                WorldObjectBehaviorTarget.OWNER -> obj.ownerCharacterId != null && p.id == obj.ownerCharacterId
                WorldObjectBehaviorTarget.ALLIES ->
                    (obj.ownerCharacterId != null && p.id == obj.ownerCharacterId) ||
                        (owner?.partyId != null && p.partyId == owner.partyId) ||
                        (obj.ownerGuildId != null && p.guildId == obj.ownerGuildId)
                WorldObjectBehaviorTarget.PLAYERS -> true
                else -> false
            }
        }
        .sortedBy { it.id }
    for (p in candidates) {
        val state = p.vitals[vitalId] ?: continue
        val next = (state.cur + delta).coerceIn(0, state.max)
        if (next == state.cur) continue
        val updated = p.copy(vitals = p.vitals + (vitalId to state.copy(cur = next)))
        sim.players[p.id] = updated
        if (behavior.animationId > 0) {
            out.add(WorldSimulationEvent.AnimationTriggered(obj.mapId, p.position.tileX, p.position.tileY, behavior.animationId))
        }
        out.add(WorldSimulationEvent.CharacterUpdated(updated))
    }
}

private fun tickProducer(
    sim: WorldSimulation,
    obj: WorldObject,
    kind: WorldObjectKind,
    behavior: WorldObjectBehavior,
    out: MutableList<WorldSimulationEvent>
) {
    val cur = obj.data[behavior.outputKey]?.toIntOrNull() ?: 0
    if (cur >= behavior.outputCap) return
    val next = (cur + behavior.outputAmount).coerceAtMost(behavior.outputCap)
    val nextData = LinkedHashMap(obj.data)
    nextData[behavior.outputKey] = next.toString()
    if (next >= behavior.outputCap && behavior.readyLook.isNotBlank() && kind.look(behavior.readyLook) != null) {
        nextData[WorldObjectKind.LOOK_KEY] = behavior.readyLook
    }
    WorldStateSystem.setData(sim, obj.id, nextData, out)
}

private fun tickDecay(
    sim: WorldSimulation,
    obj: WorldObject,
    behavior: WorldObjectBehavior,
    out: MutableList<WorldSimulationEvent>
) {
    val dmg = behavior.damage.coerceAtLeast(1)
    if (obj.hp <= dmg) {
        WorldStateSystem.remove(sim, obj.id, "decayed", out)
    } else {
        WorldStateSystem.damage(sim, obj.id, dmg, out)
    }
}
