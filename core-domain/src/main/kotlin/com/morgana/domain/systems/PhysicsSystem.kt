package com.morgana.domain.systems

import com.morgana.domain.sim.GameSystem
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.sim.TickParticipant
import com.morgana.domain.sim.TickStage
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.sim.stepKinematicPhysics

/**
 * Deterministic 2D kinematic physics system (ADR 0018):
 * runs `SIDE_VIEW` platformer and `BELT_Z` altitude/juggle/bounce integration.
 */
object PhysicsSystem : GameSystem, TickParticipant {
    override val key: String = OptionalModule.KINEMATIC_PHYSICS.configKey
    override val stage: TickStage = TickStage.AFTER_NPCS

    override fun onTick(sim: WorldSimulation, out: MutableList<WorldSimulationEvent>) {
        sim.stepKinematicPhysics(out)
    }
}
