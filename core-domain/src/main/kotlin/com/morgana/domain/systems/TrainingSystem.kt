package com.morgana.domain.systems

import com.morgana.domain.sim.GameSystem
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.sim.TickParticipant
import com.morgana.domain.sim.TickStage
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.sim.tickOnlineAfkTraining

/**
 * Weapon proficiency, action-skill mastery, equipment passives, and online-AFK / offline training system (ADR 0018).
 */
object TrainingSystem : GameSystem, TickParticipant {
    override val key: String = OptionalModule.MASTERY_TRAINING.configKey
    override val stage: TickStage = TickStage.AFTER_EVENTS

    override fun onTick(sim: WorldSimulation, out: MutableList<WorldSimulationEvent>) {
        sim.tickOnlineAfkTraining(out)
    }
}
