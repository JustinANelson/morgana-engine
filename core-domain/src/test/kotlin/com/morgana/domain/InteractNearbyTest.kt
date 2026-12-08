package com.morgana.domain

import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.event.EventCommand
import com.morgana.domain.event.EventDefinition
import com.morgana.domain.event.EventPage
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapNpcSpawnSlot
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertNotEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** Interact reaches a friendly NPC up to two tiles away, but never over an event on the faced or current tile. */
class InteractNearbyTest {

    private fun world(withEventAt: Pair<Int, Int>? = null): WorldSimulation {
        val sim = WorldSimulation(SeededRandomSource(7L), game = MorganaClassic.COMPILED)
        sim.npcs[1] = NpcDefinition(id = 1, name = "Banker", behavior = NpcBehavior.BANKER)
        if (withEventAt != null) {
            sim.events[1] = EventDefinition(
                id = 1, name = "Fire", mapId = 1, tileX = withEventAt.first, tileY = withEventAt.second,
                pages = listOf(EventPage(pageIndex = 0, commands = listOf(EventCommand.SetSwitch("used_fire", true))))
            )
        }
        sim.registerMap(
            MapDefinition(
                id = 1, name = "Square", width = 12, height = 12,
                npcSpawns = listOf(MapNpcSpawnSlot(slotIndex = 0, npcId = 1, spawnX = 5, spawnY = 5, respawnTicks = 100))
            )
        )
        return sim
    }

    private fun place(sim: WorldSimulation, x: Int, y: Int, dir: Direction) =
        sim.spawnOrUpdatePlayer(CharacterState(id = "p", accountId = "a", name = "Hero", position = WorldPosition.fromTile(1, x, y, dir)))

    private fun opensBank(events: List<WorldSimulationEvent>) =
        events.any { it is WorldSimulationEvent.OpenUiRequested && it.windowType == "BANK" }

    @Test
    fun `a friendly NPC two tiles away answers even when not faced`() {
        val sim = world()
        val banker = sim.mapNpcs[1]!!.single()
        place(sim, banker.tileX - 1, banker.tileY + 2, Direction.UP)
        assertNotEquals(banker.tileX to banker.tileY, (banker.tileX - 1) to (banker.tileY + 1), "the faced tile is empty")
        assertTrue(opensBank(sim.playerInteractFacing("p")))
    }

    @Test
    fun `an NPC three tiles away does not answer`() {
        val sim = world()
        val banker = sim.mapNpcs[1]!!.single()
        place(sim, banker.tileX - 3, banker.tileY, Direction.UP)
        assertFalse(opensBank(sim.playerInteractFacing("p")))
    }

    @Test
    fun `an event on the faced tile wins over a nearby NPC`() {
        val probe = world()
        val banker = probe.mapNpcs[1]!!.single()
        // stand one tile left of the banker, facing a fire one tile down
        val sim = world(withEventAt = (banker.tileX - 1) to (banker.tileY + 1))
        place(sim, banker.tileX - 1, banker.tileY, Direction.DOWN)
        val out = sim.playerInteractFacing("p")
        assertFalse(opensBank(out), "the fire is used, not the banker")
        assertTrue(sim.players["p"]!!.switches["used_fire"] == true)
    }
}
