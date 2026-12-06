package com.morgana.domain

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.CompositionDefinition
import com.morgana.domain.game.GearUpgradeDefinition
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.item.EquipmentSlot
import com.morgana.domain.item.Inventory
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemStack
import com.morgana.domain.item.ItemType
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.spatial.WorldPosition
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Test

class GearCompositionTest {
    private fun simWithComposition(maxPlus: Int = 12): WorldSimulation {
        val baseCompiled = MorganaClassic.COMPILED
        val compDef = baseCompiled.definition.copy(
            gearUpgrade = GearUpgradeDefinition(
                enabled = true,
                maxSockets = 2,
                composition = CompositionDefinition(
                    enabled = true,
                    maxPlus = maxPlus,
                    pointsForNextPlus = listOf(10, 20, 40),
                    fodderPointsByPlus = listOf(2, 10, 35),
                    stonePointsByItemId = mapOf(403 to 15)
                )
            )
        )
        val compiled = com.morgana.domain.game.CompiledGame.compile(compDef)
        val sim = WorldSimulation(SeededRandomSource(7L), game = compiled)
        sim.items[10] = ItemDefinition(id = 10, name = "Iron Sword", type = ItemType.WEAPON, equipSlot = "WEAPON")
        sim.items[11] = ItemDefinition(id = 11, name = "Rusty Blade", type = ItemType.WEAPON, equipSlot = "WEAPON")
        sim.items[403] = ItemDefinition(id = 403, name = "Composition Stone +1", type = ItemType.MATERIAL, stackable = true, maxStack = 99)
        sim.registerMap(MapDefinition(id = 1, name = "Town", width = 10, height = 10))
        sim.spawnOrUpdatePlayer(CharacterState(id = "p1", accountId = "a1", name = "Arthur", position = WorldPosition.fromTile(1, 2, 2)))
        return sim
    }

    @Test
    fun `deterministic composition accumulates points, carries overflow, and consumes stones cleanly`() {
        val sim = simWithComposition(maxPlus = 3)
        val slots = MutableList<ItemStack?>(24) { null }
        slots[0] = ItemStack(itemId = 10, plus = 0, compositionPoints = 0)
        slots[1] = ItemStack(itemId = 11, plus = 0) // +2 pts
        slots[2] = ItemStack(itemId = 11, plus = 2) // +35 pts -> total 37 pts -> +1 (10), +2 (20), 7/40 toward +3
        slots[3] = ItemStack(itemId = 403, amount = 3) // +15 pts each
        sim.players["p1"] = sim.players.getValue("p1").copy(inventory = Inventory(24, slots))

        sim.mergeGear("p1", 0, 1)
        val afterFodder0 = sim.players.getValue("p1").inventory.getSlot(0)!!
        assertEquals(0, afterFodder0.plus)
        assertEquals(2, afterFodder0.compositionPoints)
        assertNull(sim.players.getValue("p1").inventory.getSlot(1))

        sim.mergeGear("p1", 0, 2)
        val afterFodder2 = sim.players.getValue("p1").inventory.getSlot(0)!!
        assertEquals(2, afterFodder2.plus)
        assertEquals(7, afterFodder2.compositionPoints)

        // Stone 1: 7 + 15 = 22/40
        sim.mergeGear("p1", 0, 3)
        assertEquals(2, sim.players.getValue("p1").inventory.getSlot(0)!!.plus)
        assertEquals(22, sim.players.getValue("p1").inventory.getSlot(0)!!.compositionPoints)
        assertEquals(2, sim.players.getValue("p1").inventory.getSlot(3)!!.amount)

        // Stone 2: 22 + 15 = 37/40
        sim.mergeGear("p1", 0, 3)
        // Stone 3: 37 + 15 = 52 >= 40 -> reaches maxPlus 3 and clamps points to 0
        sim.mergeGear("p1", 0, 3)
        val maxed = sim.players.getValue("p1").inventory.getSlot(0)!!
        assertEquals(3, maxed.plus)
        assertEquals(0, maxed.compositionPoints)
        assertNull(sim.players.getValue("p1").inventory.getSlot(3))
    }
}
