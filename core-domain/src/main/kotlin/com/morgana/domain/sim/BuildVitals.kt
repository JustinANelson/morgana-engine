package com.morgana.domain.sim

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.BuildBonuses

/**
 * [after] with its vital maximums brought in line with its boons and skill-tree nodes, which live in character variables and can
 * raise attributes that a vital's formula uses. Whatever a maximum gains is added to the current value too, so an upgrade that
 * promises more health gives it at once; a maximum that falls only caps the current value. A ghost gains no life this way.
 */
internal fun WorldSimulation.withBuildVitals(before: CharacterState, after: CharacterState): CharacterState {
    val rules = game.definition
    if (BuildBonuses.attributeBonuses(before, rules) == BuildBonuses.attributeBonuses(after, rules)) return after
    val fresh = after.recalculateVitals(game, items)
    if (after.isGhost) return fresh
    return fresh.copy(
        vitals = fresh.vitals.mapValues { (id, v) ->
            val gain = v.max - (after.vitals[id]?.max ?: v.max)
            if (gain > 0) v.copy(cur = (v.cur + gain).coerceAtMost(v.max)) else v
        }
    )
}
