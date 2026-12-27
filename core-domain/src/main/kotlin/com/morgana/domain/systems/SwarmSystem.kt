package com.morgana.domain.systems

import com.morgana.domain.sim.GameSystem
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.sim.TickParticipant
import com.morgana.domain.sim.TickStage
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.sim.tickSwarms

/**
 * Lightweight high-density swarm / horde system (ADR 0018):
 * steers horde entities, applies separation, resolves projectile hits and contact damage.
 */
object SwarmSystem : GameSystem, TickParticipant {
    override val key: String = OptionalModule.SWARM.configKey
    override val stage: TickStage = TickStage.AFTER_NPCS

    override fun onTick(sim: WorldSimulation, out: MutableList<WorldSimulationEvent>) {
        sim.tickSwarms(out)
    }
}
