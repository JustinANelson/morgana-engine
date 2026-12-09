package com.morgana.domain.sim

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.item.Inventory
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemType
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapMoral
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** Player bounties: /bounty set, /bounty board, stacking, validation, PvP claims, and OptionalModule.BOUNTIES. */
class BountySystemTest {
    private val gold = ItemDefinition(id = 5, name = "Gold", type = ItemType.CURRENCY, stackable = true, maxStack = 999999)

    private fun sim(modules: ModuleFlags = ModuleFlags()): WorldSimulation {
        val s = WorldSimulation(SeededRandomSource(1L), game = CompiledGame.compile(MorganaClassic.definition.copy(combatStance = null)))
        s.modules = modules
        s.items[5] = gold
        s.registerMap(MapDefinition(id = 1, name = "PvP Plains", width = 12, height = 12, moral = MapMoral.OPEN_PVP))
        s.spawnOrUpdatePlayer(
            CharacterState(
                id = "placer",
                accountId = "acc-1",
                name = "Placer",
                position = WorldPosition.fromTile(1, 2, 2, Direction.RIGHT),
                inventory = Inventory().addItem(gold, 500).updatedInventory
            )
        )
        s.spawnOrUpdatePlayer(
            CharacterState(
                id = "hunter",
                accountId = "acc-2",
                name = "Hunter",
                position = WorldPosition.fromTile(1, 4, 2, Direction.RIGHT),
                inventory = Inventory()
            )
        )
        s.spawnOrUpdatePlayer(
            CharacterState(
                id = "target",
                accountId = "acc-3",
                name = "Target",
                position = WorldPosition.fromTile(1, 5, 2, Direction.LEFT),
                inventory = Inventory()
            )
        )
        return s
    }

    private fun WorldSimulation.say(id: String, cmd: String) =
        executeAdminSlashCommand(id, cmd).filterIsInstance<WorldSimulationEvent.ChatEmitted>().map { it.message }

    @Test
    fun `placing and stacking bounties deducts currency and shows on board`() {
        val s = sim()
        s.say("placer", "/bounty set Target 150")
        s.say("placer", "/bounty set Target 100")
        assertEquals(250, s.players.getValue("placer").inventory.totalCountOf(5))
        assertEquals(250L, s.bounties["target"])

        val board = s.say("hunter", "/bounty board")
        assertTrue(board.any { it.contains("Target: 250 Gold") })
    }

    @Test
    fun `rejects self-bounty, non-positive amount, and insufficient funds`() {
        val s = sim()
        val selfMsgs = s.say("placer", "/bounty set Placer 50")
        assertTrue(selfMsgs.any { it.contains("yourself") })
        val zeroMsgs = s.say("placer", "/bounty set Target 0")
        assertTrue(zeroMsgs.any { it.contains("greater than zero") })
        val brokeMsgs = s.say("hunter", "/bounty set Target 50")
        assertTrue(brokeMsgs.any { it.contains("Need 50 Gold") })
        assertTrue(s.bounties.isEmpty())
    }

    @Test
    fun `killing wanted player in PvP awards bounty to killer and clears it`() {
        val s = sim()
        s.say("placer", "/bounty set Target 200")
        // Make target low HP so one hit from hunter kills them
        s.spawnOrUpdatePlayer(
            s.players.getValue("target").copy(
                vitals = mapOf("hp" to com.morgana.domain.stats.VitalState(1, 100))
            )
        )
        repeat(20) { s.stepTick() }
        val events = s.playerAttack("hunter")
        assertEquals(200, s.players.getValue("hunter").inventory.totalCountOf(5))
        assertTrue(s.bounties.isEmpty())
        assertTrue(events.filterIsInstance<WorldSimulationEvent.ChatEmitted>().any { it.message.contains("claimed the 200 Gold bounty") })
    }

    @Test
    fun `bounties module off disables command and claims`() {
        val s = sim(ModuleFlags(disabled = setOf(OptionalModule.BOUNTIES)))
        assertTrue(s.executeAdminSlashCommand("placer", "/bounty set Target 100").isEmpty())
        s.bounties["target"] = 100L
        s.spawnOrUpdatePlayer(
            s.players.getValue("target").copy(
                vitals = mapOf("hp" to com.morgana.domain.stats.VitalState(1, 100))
            )
        )
        repeat(20) { s.stepTick() }
        s.playerAttack("hunter")
        assertEquals(0, s.players.getValue("hunter").inventory.totalCountOf(5))
        assertEquals(100L, s.bounties["target"])
    }
}
