package com.morgana.domain

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.event.EventCommand
import com.morgana.domain.event.GearUpgradeKind
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.GearUpgradeDefinition
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.game.QualityStep
import com.morgana.domain.game.QualityUpgradeDefinition
import com.morgana.domain.game.SocketCost
import com.morgana.domain.item.EquipmentLoadout
import com.morgana.domain.item.EquipmentSlot
import com.morgana.domain.item.GearRules
import com.morgana.domain.item.Inventory
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemStack
import com.morgana.domain.item.ItemType
import com.morgana.domain.item.LootRules
import com.morgana.domain.item.RarityDefinition
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class CatalystUpgradeTest {
    private val shard = ItemDefinition(id = 10, name = "Shard", type = ItemType.MATERIAL)
    private val core = ItemDefinition(id = 11, name = "Core", type = ItemType.MATERIAL)
    private val punch = ItemDefinition(id = 12, name = "Punch", type = ItemType.MATERIAL)
    private val sword = ItemDefinition(
        id = 2, name = "Sword", type = ItemType.WEAPON, attackDamage = 50,
        attributeBonuses = mapOf("str" to 20), vitalMaxBonuses = mapOf("hp" to 100)
    )

    private val loot = LootRules(
        rarities = listOf(
            RarityDefinition("normal", "Common", weight = 1, unlabeled = true),
            RarityDefinition("magic", "Magic", weight = 1, statPercent = 10),
            RarityDefinition("legendary", "Legendary", weight = 1, statPercent = 35)
        )
    )

    private val upgrade = GearUpgradeDefinition(
        maxSockets = 2,
        quality = QualityUpgradeDefinition(
            steps = listOf(
                QualityStep("magic", materialAmount = 5, materialItemId = 10),
                QualityStep("legendary", materialAmount = 1, materialItemId = 11)
            )
        ),
        socketCosts = listOf(SocketCost(mapOf(12 to 1)), SocketCost(mapOf(12 to 2, 11 to 1)))
    )

    private fun sim(vararg carried: Pair<ItemDefinition, Int>): WorldSimulation {
        val game = CompiledGame.compile(MorganaClassic.definition.copy(loot = loot, gearUpgrade = upgrade))
        val s = WorldSimulation(SeededRandomSource(1L), game = game)
        s.registerMap(MapDefinition(id = 1, name = "Room", width = 8, height = 8))
        listOf(shard, core, punch, sword).forEach { s.items[it.id] = it }
        var inv = Inventory()
        for ((def, n) in carried) inv = inv.addItem(def, n).updatedInventory
        s.spawnOrUpdatePlayer(
            CharacterState(
                id = "p1", accountId = "a", name = "P", level = 20, inventory = inv,
                equipment = EquipmentLoadout(mapOf(EquipmentSlot.WEAPON to ItemStack(2)))
            ).recalculateVitals(game, s.items, refill = true)
        )
        return s
    }

    private fun WorldSimulation.run(step: EventCommand) = executeEventCommands("p1", 1, listOf(step), mutableListOf())
    private fun WorldSimulation.weapon() = players.getValue("p1").equipment.getEquipped(EquipmentSlot.WEAPON)!!
    private fun WorldSimulation.carried(id: Int) = players.getValue("p1").inventory.totalCountOf(id)

    @Test
    fun `each quality step uses its own item and raises the piece's base stats`() {
        val s = sim(shard to 6, core to 1)
        // The menu names the shard; the legendary step still takes a core.
        val refine = EventCommand.UpgradeGear(GearUpgradeKind.UPGRADE_QUALITY, EquipmentSlot.WEAPON, 10)
        s.run(refine)
        assertEquals("magic", s.weapon().rolls?.rarity)
        assertEquals(1, s.carried(10))
        s.run(refine)
        assertEquals("legendary", s.weapon().rolls?.rarity)
        assertEquals(1, s.carried(10), "the legendary step took no shards")
        assertEquals(0, s.carried(11))

        val rules = s.game.definition.gearRules
        val worn = s.players.getValue("p1").equipment
        assertEquals(67, worn.weaponDamageOf(s.weapon(), s.items, rules), "50 + 35%")
        assertEquals(27, worn.totalAttributeBonuses(s.items, rules)["str"])
        assertEquals(135L, worn.totalVitalMaxBonuses("hp", s.items, rules))
    }

    @Test
    fun `every plus level adds something to every stat the piece has`() {
        val rules = GearRules(plusWeaponDamage = 0, plusArmorDefense = 0, plusRingHp = 0, plusPercentPerLevel = 5, plusMinPerLevel = 1, plusAllStats = true)
        for (base in listOf(1, 5, 25, 200)) {
            var last = 0
            for (plus in 1..9) {
                val now = rules.plusStat(base, plus)
                assertTrue(now > last, "+$plus on $base")
                assertEquals(now, rules.plusDamage(base, plus))
                last = now
            }
        }
        assertEquals(90, rules.plusStat(200, 9), "a big stat still grows by percent")
        assertEquals(0, rules.plusStat(0, 9), "a stat the piece lacks stays absent")
        assertEquals(0, GearRules(plusPercentPerLevel = 5).plusStat(20, 9), "off by default")

        val worn = EquipmentLoadout(mapOf(EquipmentSlot.WEAPON to ItemStack(2, plus = 4)))
        val items = mapOf(2 to sword)
        assertEquals(24, worn.totalAttributeBonuses(items, rules)["str"])
        assertEquals(120L, worn.totalVitalMaxBonuses("hp", items, rules))
    }

    @Test
    fun `each socket has its own cost and a short bag takes nothing`() {
        val s = sim(punch to 3)
        val open = EventCommand.UpgradeGear(GearUpgradeKind.ADD_SOCKET, EquipmentSlot.WEAPON, 12)
        s.run(open)
        assertEquals(listOf(0), s.weapon().sockets)
        assertEquals(2, s.carried(12))
        s.run(open) // no core yet
        assertEquals(listOf(0), s.weapon().sockets)
        assertEquals(2, s.carried(12), "nothing taken when part of the cost is missing")
        s.players["p1"] = s.players.getValue("p1").let { it.copy(inventory = it.inventory.addItem(core, 1).updatedInventory) }
        s.run(open)
        assertEquals(listOf(0, 0), s.weapon().sockets)
        assertEquals(0, s.carried(12))
        assertEquals(0, s.carried(11))
    }
}
