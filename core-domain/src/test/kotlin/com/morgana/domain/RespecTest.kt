package com.morgana.domain

import com.morgana.domain.content.ClassDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemType
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.systems.changeClassTemplate
import com.morgana.domain.systems.respecAttributes
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** Taking back spent attribute points. */
class RespecTest {
    private val marks = ItemDefinition(id = 1, name = "Marks", type = ItemType.CURRENCY, maxStack = 9999)

    private fun world(spent: Map<String, Int>, coins: Int): WorldSimulation {
        val sim = WorldSimulation(SeededRandomSource(1L), game = MorganaClassic.COMPILED)
        sim.items[1] = marks
        sim.registerMap(MapDefinition(id = 1, name = "Town", width = 10, height = 10))
        val base = MorganaClassic.definition.attributes.associate { it.id to it.base }
        val hero = CharacterState(
            id = "h", accountId = "a", name = "h", attributes = base.mapValues { (k, v) -> v + (spent[k] ?: 0) }, unspentStatPoints = 2,
            position = WorldPosition.fromTile(1, 3, 3, Direction.DOWN)
        ).recalculateVitals(sim.game, sim.items, refill = true)
        sim.spawnOrUpdatePlayer(hero.copy(inventory = if (coins > 0) hero.inventory.addItem(marks, coins).updatedInventory else hero.inventory))
        return sim
    }

    private fun told(events: List<WorldSimulationEvent>, text: String) = events.filterIsInstance<WorldSimulationEvent.ChatEmitted>().any { text in it.message }

    @Test
    fun `spent points come back as unspent points, for a price per point`() {
        val firstAttr = MorganaClassic.definition.attributes.first().id
        val base = MorganaClassic.definition.attributes.first().base
        val sim = world(mapOf(firstAttr to 6), coins = 1000)
        val events = sim.respecAttributes("h", currencyItemId = 1, pricePerPoint = 25)
        val p = sim.players.getValue("h")
        assertEquals(base, p.attributes.getValue(firstAttr), "the attribute is back at its starting value")
        assertEquals(8, p.unspentStatPoints, "the 2 unspent points plus the 6 returned")
        assertEquals(1000 - 6 * 25, p.inventory.totalCountOf(1), "six points at 25 each")
        assertTrue(told(events, "paid 150"))
    }

    @Test
    fun `without the money or without anything spent, nothing changes`() {
        val firstAttr = MorganaClassic.definition.attributes.first().id
        val poor = world(mapOf(firstAttr to 6), coins = 100)
        assertTrue(told(poor.respecAttributes("h", 1, 25), "costs 150"))
        assertEquals(2, poor.players.getValue("h").unspentStatPoints)
        val fresh = world(emptyMap(), coins = 0)
        assertTrue(told(fresh.respecAttributes("h", 1, 25), "no spent attribute points"))
    }

    @Test
    fun `a free respec costs nothing`() {
        val firstAttr = MorganaClassic.definition.attributes.first().id
        val sim = world(mapOf(firstAttr to 3), coins = 0)
        sim.respecAttributes("h", 1, 0)
        assertEquals(5, sim.players.getValue("h").unspentStatPoints)
    }

    @Test
    fun `changeClassTemplate switches between auto templates and manual allocation for a cost`() {
        val sim = world(emptyMap(), coins = 120)
        sim.classes[1] = ClassDefinition(id = 1, name = "Melee", baseAttributes = mapOf("str" to 12, "int" to 8), statPointsPerLevel = 0, autoStatGrowthPerLevel = mapOf("str" to 2, "vit" to 1))
        sim.classes[3] = ClassDefinition(id = 3, name = "Mage", baseAttributes = mapOf("str" to 8, "int" to 14), statPointsPerLevel = 0, autoStatGrowthPerLevel = mapOf("int" to 2, "vit" to 1))
        sim.classes[7] = ClassDefinition(id = 7, name = "Freelancer", baseAttributes = mapOf("str" to 10, "int" to 10), statPointsPerLevel = 3, autoStatGrowthPerLevel = emptyMap())
        sim.players["h"] = sim.players.getValue("h").copy(level = 10, classId = 1)

        // Melee (lv 10) -> Mage (costs 50)
        val ev1 = sim.changeClassTemplate("h", classId = 3, currencyItemId = 1, cost = 50)
        val p1 = sim.players.getValue("h")
        assertEquals(3, p1.classId)
        assertEquals(14 + 2 * 9, p1.attributes.getValue("int"))
        assertEquals(0, p1.unspentStatPoints)
        assertEquals(70, p1.inventory.totalCountOf(1))
        assertTrue(told(ev1, "Switched to Mage"))

        // Mage (lv 10) -> Freelancer (manual 3 pts * 9 levels = 27 unspent)
        val ev2 = sim.changeClassTemplate("h", classId = 7, currencyItemId = 1, cost = 50)
        val p2 = sim.players.getValue("h")
        assertEquals(7, p2.classId)
        assertEquals(27, p2.unspentStatPoints)
        assertEquals(20, p2.inventory.totalCountOf(1))
        assertTrue(told(ev2, "27 stat points"))

        // Insufficient funds (20 < 50)
        val ev3 = sim.changeClassTemplate("h", classId = 1, currencyItemId = 1, cost = 50)
        assertEquals(7, sim.players.getValue("h").classId)
        assertTrue(told(ev3, "costs 50"))
    }
}
