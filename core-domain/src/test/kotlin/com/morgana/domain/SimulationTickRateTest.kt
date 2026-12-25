package com.morgana.domain

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.GameDefinitionValidator
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.game.SimulationDefinition
import com.morgana.domain.game.SwarmRulesDefinition
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.sim.MovementRules
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.spawnSwarm
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.MovementMode
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.stats.VitalState
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class SimulationTickRateTest {

    @Test
    fun `defaults are 20 Hz, 50 ms, 50M ns and validator allows only 20, 30, 60`() {
        val base = MorganaClassic.definition
        assertEquals(20, base.tickRateHz)
        assertEquals(50, base.tickDeltaMs)
        assertEquals(50_000_000L, base.tickPeriodNanos)

        for (hz in listOf(20, 30, 60)) {
            val def = base.copy(simulation = SimulationDefinition(tickRateHz = hz))
            assertTrue(GameDefinitionValidator.validate(def).isEmpty(), "expected $hz Hz to validate")
            assertEquals(hz, def.tickRateHz)
            assertEquals(1000 / hz, def.tickDeltaMs)
            assertEquals(1_000_000_000L / hz, def.tickPeriodNanos)
        }

        for (bad in listOf(0, 15, 25, 120)) {
            val def = base.copy(simulation = SimulationDefinition(tickRateHz = bad))
            assertTrue(
                GameDefinitionValidator.validate(def).any { it.pointer == "/simulation/tickRateHz" },
                "expected $bad Hz to fail validation"
            )
        }
    }

    @Test
    fun `movement rules preserve speed per second across 20 Hz and 60 Hz`() {
        val step20 = MovementRules.normalStepPixels(20) * 20f
        val step60 = MovementRules.normalStepPixels(60) * 60f
        assertEquals(step20, step60, 0.01f)

        val max20 = MovementRules.maxStepPixels(20) * 20f
        val max60 = MovementRules.maxStepPixels(60) * 60f
        assertEquals(max20, max60, 0.01f)

        val (clamped20, _, _) = MovementRules.limitStep(100f, 0f, null, hasStamina = false, tickRateHz = 20)
        val (clamped60, _, _) = MovementRules.limitStep(100f, 0f, null, hasStamina = false, tickRateHz = 60)
        assertEquals(clamped20 * 20f, clamped60 * 60f, 0.01f)

        // Grid step cadence scales cleanly: 2 ticks at 20 Hz = 100 ms; 6 ticks at 60 Hz = 100 ms.
        assertEquals(2, MovementRules.minStepTicks(MovementMode.GRID_LOCKED, 20))
        assertEquals(3, MovementRules.minStepTicks(MovementMode.GRID_LOCKED, 30))
        assertEquals(6, MovementRules.minStepTicks(MovementMode.GRID_LOCKED, 60))
        assertEquals(1, MovementRules.minStepTicks(MovementMode.SUB_TILE, 60))
    }

    @Test
    fun `swarm moves the same distance over one simulated second at 20 Hz and 60 Hz`() {
        fun distanceMoved(hz: Int): Float {
            val base = MorganaClassic.definition
            val game = CompiledGame.compile(
                base.copy(
                    simulation = SimulationDefinition(tickRateHz = hz),
                    swarm = SwarmRulesDefinition(enabled = true, defaultSpeedTilesPerSec = 4.0f)
                )
            )
            val sim = WorldSimulation(SeededRandomSource(99L), game = game)
            sim.registerMap(MapDefinition(id = 1, name = "Arena", width = 32, height = 16, cells = List(512) { MapCell() }))
            sim.spawnOrUpdatePlayer(
                CharacterState(
                    id = "hero",
                    accountId = "acc-hero",
                    name = "Hero",
                    vitals = mapOf(game.lifeVitalId to VitalState(100, 100)),
                    position = WorldPosition.fromTile(1, 20, 8, Direction.LEFT)
                )
            )
            sim.spawnSwarm(1, "bat", 0, 2f, 8f, count = 1, spreadTiles = 0f, hp = 10, speed = 4.0f, damage = 0)
            repeat(hz) { sim.stepTick() }
            return sim.mapSwarms[1]!!.single().x - 2f
        }

        val d20 = distanceMoved(20)
        val d60 = distanceMoved(60)
        assertEquals(4.0f, d20, 0.05f)
        assertEquals(4.0f, d60, 0.05f)
        assertEquals(d20, d60, 0.05f)
    }
}
