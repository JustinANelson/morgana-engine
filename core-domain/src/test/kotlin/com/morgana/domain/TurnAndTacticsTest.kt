package com.morgana.domain

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.game.TileHighlight
import com.morgana.domain.game.TurnRulesDefinition
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.replay.InputRecorder
import com.morgana.domain.replay.ReplayPlayer
import com.morgana.domain.replay.SimInput
import com.morgana.domain.replay.StateHasher
import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.sim.ModuleFlags
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.sim.PlayerActivity
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.sim.actionBlocked
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.systems.TurnSystem
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertNotEquals
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class TurnAndTacticsTest {

    private fun tacticsSim(autoAdvance: Boolean = true, modules: ModuleFlags = ModuleFlags.ALL_ENABLED): WorldSimulation {
        val base = MorganaClassic.definition
        val game = CompiledGame.compile(
            base.copy(
                turns = TurnRulesDefinition(
                    enabled = true,
                    turnDurationTicks = 20,
                    phases = listOf("player", "enemy"),
                    blockActionsOffTurn = true,
                    autoAdvance = autoAdvance
                )
            )
        )
        val sim = WorldSimulation(SeededRandomSource(99L), game = game)
        sim.modules = modules
        sim.registerMap(MapDefinition(id = 1, name = "Grid", width = 12, height = 12, cells = List(144) { MapCell() }))
        sim.spawnOrUpdatePlayer(CharacterState(id = "a", accountId = "acc-a", name = "Alpha", position = WorldPosition.fromTile(1, 2, 2, Direction.RIGHT)))
        sim.spawnOrUpdatePlayer(CharacterState(id = "b", accountId = "acc-b", name = "Beta", position = WorldPosition.fromTile(1, 5, 2, Direction.LEFT)))
        return sim
    }

    @Test
    fun `TurnSystem gates actions off-turn, advances order and rounds, and auto-advances on timer`() {
        val sim = tacticsSim(autoAdvance = true)
        val out = mutableListOf<WorldSimulationEvent>()
        val started = TurnSystem.startTurns(sim, 1, listOf("a", "b"), "player", out)!!
        assertEquals("a", started.activeParticipantId)
        assertEquals(1, started.round)
        assertFalse(sim.actionBlocked("a", PlayerActivity.MOVE))
        assertTrue(sim.actionBlocked("b", PlayerActivity.MOVE))
        assertTrue(sim.actionBlocked("b", PlayerActivity.ATTACK))

        // /endturn by b is rejected; by a advances to b.
        val deny = sim.executeAdminSlashCommand("b", "/endturn")
        assertTrue(deny.any { it is WorldSimulationEvent.ChatEmitted && "not your turn" in it.message })
        sim.executeAdminSlashCommand("a", "/endturn")
        assertEquals("b", sim.turnStates[1]!!.activeParticipantId)
        assertFalse(sim.actionBlocked("b", PlayerActivity.MOVE))
        assertTrue(sim.actionBlocked("a", PlayerActivity.MOVE))

        // Auto-advance advances from b -> next phase (enemy), wrapping back to a.
        repeat(20) { sim.stepTick() }
        val afterTimer = sim.turnStates[1]!!
        assertEquals("enemy", afterTimer.phase)
        assertEquals("a", afterTimer.activeParticipantId)

        // End turns clears state and restores free action.
        assertTrue(TurnSystem.endTurns(sim, 1, out))
        assertNull(sim.turnStates[1])
        assertFalse(sim.actionBlocked("b", PlayerActivity.MOVE))
    }

    @Test
    fun `TURN_ENGINE module off leaves actions unblocked`() {
        val sim = tacticsSim(modules = ModuleFlags(disabled = setOf(OptionalModule.TURN_ENGINE)))
        assertNull(TurnSystem.startTurns(sim, 1, listOf("a", "b")))
        assertFalse(sim.actionBlocked("b", PlayerActivity.MOVE))
    }

    @Test
    fun `tile highlights script effect emits event and turnStates affect replay hash only when active`() {
        val sim = tacticsSim()
        val beforeHash = StateHasher.hash(sim)
        val out = sim.applyScriptEffect(ScriptEffect.SetTileHighlights("a", 1, "move_range", listOf(TileHighlight(3, 2, "#22c55e", 0.4f))))
        val ev = out.filterIsInstance<WorldSimulationEvent.TileHighlightsChanged>().single()
        assertEquals("move_range", ev.group)
        assertEquals(1, ev.tiles.size)

        TurnSystem.startTurns(sim, 1, listOf("a"))
        assertNotEquals(beforeHash, StateHasher.hash(sim))
    }

    @Test
    fun `SimInput UnitOrder is replay-deterministic`() {
        val s1 = tacticsSim()
        val s2 = tacticsSim()
        val rec = InputRecorder(s1, seed = 99L)
        rec.apply(SimInput.UnitOrder("a", listOf("npc-1", "npc-2"), "move", 6, 4))
        rec.apply(SimInput.Tick())
        val log = rec.finish()
        val replay = ReplayPlayer.replay(s2, log)
        assertTrue(replay.ok, replay.toString())
    }
}
