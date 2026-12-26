package com.morgana.domain.combat

import com.morgana.domain.content.SkillHitbox
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.sim.applyPvpDamage
import com.morgana.domain.sim.projectileDamageOn

/**
 * The players one area hitbox strikes (`combat.areaSkillsHitPlayers`): everyone the attacker may fight whose body is inside [shape]
 * centred on ([ox], [oy]) takes the skill's damage, once per hit group, in id order. Reactions, stuns and chains stay for monsters.
 * Returns [state] itself when nobody was struck.
 */
internal fun ActionCombatModule.hitPlayersInArea(
    sim: WorldSimulation, player: CharacterState, state: ActionState, hb: SkillHitbox, shape: SkillHitbox,
    ox: Double, oy: Double, tileSize: Int, out: MutableList<WorldSimulationEvent>
): ActionState {
    var st = state
    val life = sim.game.lifeVitalId
    val radius = sim.game.definition.gameplayTuning.actionTargetRadiusPixels
    for (target in sim.players.values.sortedBy { it.id }) {
        val attacker = sim.players[player.id] ?: player
        if (target.id == attacker.id || target.position.mapId != attacker.position.mapId || !target.isAlive(life) || target.isGhost) continue
        val key = "${hb.hitGroup}:${target.id}"
        val count = st.groupCounts[hb.hitGroup] ?: 0
        if (key in st.hits || (hb.maxTargets > 0 && count >= hb.maxTargets) || !sim.canAttackPlayer(attacker, target)) continue
        val tx = target.position.pixelX + tileSize / 2.0
        val ty = target.position.pixelY + tileSize / 2.0
        if (!ActionCombatRules.inShape(shape, ox, oy, st.fx, st.fy, tx, ty, radius)) continue
        st = st.copy(hits = st.hits + key, groupCounts = st.groupCounts + (hb.hitGroup to count + 1), hit = true)
        val (damage, crit) = damageOf(sim, attacker, target.effectiveAttributes(sim.game, sim.items), hb.hit, st.skillId)
        // A dodge or a guard counts against players as it does against monsters.
        val dealt = sim.actionDefence(target, attacker.position.tileX, attacker.position.tileY, sim.projectileDamageOn(target, damage), out, fromMonster = false)
        if (damage > 0 && dealt > 0) sim.applyPvpDamage(attacker, sim.players[target.id] ?: target, dealt, crit, out)
    }
    return st
}
