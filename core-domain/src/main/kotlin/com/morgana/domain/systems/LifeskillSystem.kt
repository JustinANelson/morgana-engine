package com.morgana.domain.systems

import com.morgana.domain.sim.GameSystem
import com.morgana.domain.sim.OptionalModule

/**
 * Three-tier gathering and crafting lifeskill mastery system (ADR 0018).
 */
object LifeskillSystem : GameSystem {
    override val key: String = OptionalModule.LIFESKILL_MASTERY.configKey
}
