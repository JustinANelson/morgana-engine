package com.morgana.domain.sim

import com.morgana.domain.content.ResourceCategory
import com.morgana.domain.content.ResourceDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemType
import com.morgana.domain.item.ToolType
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.TileCoord
import com.morgana.domain.spatial.WorldPosition
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Test

class GatheringSweetSpotTest {
    private fun setupSim(): WorldSimulation {
        val sim = WorldSimulation(SeededRandomSource(13L), game = MorganaClassic.COMPILED)
        sim.items[10] = ItemDefinition(id = 10, name = "Copper Ore", type = ItemType.MATERIAL, stackable = true, maxStack = 99)
        sim.resources[1] = ResourceDefinition(
            id = 1,
            name = "Copper Vein",
            category = ResourceCategory.ORE_VEIN,
            requiredTool = ToolType.NONE,
            rewardItemId = 10,
            minYield = 1,
            maxYield = 1,
            maxHealth = 3,
            xpReward = 20L
        )
        sim.registerMap(MapDefinition(id = 1, name = "Mine", width = 10, height = 10))
        sim.spawnOrUpdatePlayer(
            CharacterState(
                id = "p1",
                accountId = "a1",
                name = "Percival",
                position = WorldPosition.fromTile(1, 5, 5, Direction.UP)
            )
        )
        return sim
    }

    @Test
    fun `sweet-spot rhythm swing deals bonus harvest power and 1_5x xp`() {
        val sim = setupSim()
        val cooldown = sim.game.definition.gameplayTuning.harvestCooldownTicks
        val out = mutableListOf<WorldSimulationEvent>()
        val coord = TileCoord(5, 4)

        sim.currentTick = 10L
        sim.harvestResourceAt(sim.players.getValue("p1"), coord, 1, out)
        assertEquals(2, sim.mapResources.getValue(1).getValue(coord).currentHealth)

        // Swing inside sweet-spot window (cooldown + 2 ticks)
        sim.currentTick += cooldown + 2L
        sim.harvestResourceAt(sim.players.getValue("p1"), coord, 1, out)
        assertEquals(true, sim.mapResources.getValue(1).getValue(coord).depleted)
        assertEquals(30L, sim.players.getValue("p1").xp)
    }

    @Test
    fun `slow swing outside sweet-spot window deals normal harvest power`() {
        val sim = setupSim()
        val cooldown = sim.game.definition.gameplayTuning.harvestCooldownTicks
        val out = mutableListOf<WorldSimulationEvent>()
        val coord = TileCoord(5, 4)

        sim.currentTick = 10L
        sim.harvestResourceAt(sim.players.getValue("p1"), coord, 1, out)
        assertEquals(2, sim.mapResources.getValue(1).getValue(coord).currentHealth)

        // Swing well outside sweet-spot window (cooldown + 15 ticks)
        sim.currentTick += cooldown + 15L
        sim.harvestResourceAt(sim.players.getValue("p1"), coord, 1, out)
        assertEquals(1, sim.mapResources.getValue(1).getValue(coord).currentHealth)
        assertEquals(false, sim.mapResources.getValue(1).getValue(coord).depleted)
    }
}
