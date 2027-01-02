package com.morgana.domain.systems

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.MapNpcInstance
import com.morgana.domain.event.EventCommand
import com.morgana.domain.game.BlankGame
import com.morgana.domain.game.CombatStanceDefinition
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.DurabilityDefinition
import com.morgana.domain.game.PromotionDefinition
import com.morgana.domain.game.PromotionTier
import com.morgana.domain.game.RebirthDefinition
import com.morgana.domain.game.StancePermission
import com.morgana.domain.item.EquipmentSlot
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemStack
import com.morgana.domain.item.ItemType
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapMoral
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.sim.afterAttack
import com.morgana.domain.sim.monsterHit
import com.morgana.domain.sim.runChatCommand
import com.morgana.domain.sim.runSystemCommand
import com.morgana.domain.sim.tauntedMonster
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.stats.VitalState
import java.io.File
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test

class CppPhase1Slice9aDifferentialTest {
    private fun findOracleBinary(): File? {
        val candidates = listOf(
            File("../build/cpp/tests/cpp/morgana_diff_oracle.exe"),
            File("build/cpp/tests/cpp/morgana_diff_oracle.exe"),
            File("../build/cpp/tests/cpp/morgana_diff_oracle"),
            File("build/cpp/tests/cpp/morgana_diff_oracle")
        )
        return candidates.firstOrNull { it.isFile && it.canExecute() }
    }

    private fun runOracle(binary: File, payload: String): String {
        val proc = ProcessBuilder(binary.absolutePath)
            .redirectErrorStream(false)
            .start()
        proc.outputStream.use { it.write(payload.toByteArray(Charsets.UTF_8)) }
        val stdout = proc.inputStream.bufferedReader(Charsets.UTF_8).readText().trim()
        val stderr = proc.errorStream.bufferedReader(Charsets.UTF_8).readText().trim()
        val code = proc.waitFor()
        require(code == 0) { "morgana_diff_oracle exited $code: $stderr" }
        return stdout
    }

    @Test
    fun `rebirth, promotion, stance, bounty, durability, grapple and threat match Kotlin`() {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        val seed = 42L
        val def = BlankGame.definition.copy(
            promotion = PromotionDefinition(enabled = true, tiers = listOf(PromotionTier(name = "Knight", minLevel = 5, bonusStatPoints = 3))),
            rebirth = RebirthDefinition(enabled = true, minLevel = 10, resetLevel = 1, maxRebirths = 2, bonusStatPointsPerRebirth = 5),
            combatStance = CombatStanceDefinition(defaultPermission = StancePermission.OPTIONAL, armTicks = 0, disarmTicks = 0, switchTicks = 0),
            durability = DurabilityDefinition(enabled = true, weaponWearChancePercent = 100, wearPerHit = 15),
            combat = BlankGame.definition.combat.copy(
                npcs = BlankGame.definition.combat.npcs.copy(threatSwitchPercent = 110, tauntThreatPercent = 120)
            )
        )

        val sim = WorldSimulation(rng = SeededRandomSource(seed), game = CompiledGame.compile(def))
        val gold = ItemDefinition(id = 1, name = "Gold", type = ItemType.CURRENCY, stackable = true)
        val sword = ItemDefinition(id = 10, name = "Blade", type = ItemType.WEAPON, price = 100, attackDamage = 10)
        sim.items[1] = gold
        sim.items[10] = sword

        val cells = MutableList(144) { MapCell() }
        cells[2 * 12 + 3] = MapCell(attribute = TileAttribute.Blocked)
        cells[2 * 12 + 5] = MapCell(attribute = TileAttribute.GrappleAnchor)
        sim.registerMap(MapDefinition(id = 1, name = "Field", width = 12, height = 12, moral = MapMoral.OPEN_PVP, cells = cells))

        val p1 = CharacterState(
            id = "p1", accountId = "acc1", name = "p1", classId = 1, level = 10,
            position = WorldPosition.fromTile(1, 2, 2, Direction.RIGHT, 32)
        ).let { ch ->
            ch.copy(
                inventory = ch.inventory.addItem(gold, 500).updatedInventory,
                equipment = ch.equipment.copy(equipped = ch.equipment.equipped + (EquipmentSlot.WEAPON to ItemStack(itemId = 10, amount = 1, durability = 100)))
            )
        }
        sim.spawnOrUpdatePlayer(p1)
        sim.spawnOrUpdatePlayer(
            CharacterState(
                id = "p2", accountId = "acc2", name = "p2", classId = 1, level = 10,
                position = WorldPosition.fromTile(1, 7, 2, Direction.LEFT, 32)
            )
        )

        val out = mutableListOf<WorldSimulationEvent>()
        sim.runSystemCommand("p1", EventCommand.Promote, out)
        sim.runChatCommand(sim.players.getValue("p1"), listOf("stance", "pvp"), out)
        sim.runChatCommand(sim.players.getValue("p1"), listOf("bounty", "set", "p2", "50"), out)
        sim.afterAttack("p1", out)
        sim.runSystemCommand("p1", EventCommand.RepairGear(1), out)
        GrappleSystem.grapple(sim, "p1", 6)
        BountySystem.onPlayerKilled(sim, "p1", sim.players.getValue("p2"), out)
        sim.runSystemCommand("p1", EventCommand.Rebirth(1), out)

        val npc = MapNpcInstance(
            instanceId = "n1", mapId = 1, spawnSlotIndex = 0, npcId = 1,
            tileX = 0, tileY = 0, homeX = 0, homeY = 0,
            vitals = mapOf("hp" to VitalState(100, 100))
        )
        val hit = sim.monsterHit(npc, sim.players.getValue("p1"), 40)!!
        val taunted = sim.tauntedMonster(hit, sim.players.getValue("p2"))

        val fp = sim.players.getValue("p1")
        val stanceName = fp.stance.name
        val expected = """{"slice9a":{"gold":${fp.inventory.totalCountOf(1)},"level":${fp.level},"promo":${fp.variables["promotion"] ?: 0},"rebirths":${fp.variables["rebirths"] ?: 0},"stance":"$stanceName","threatP1":${taunted.threat["p1"] ?: 0},"threatP2":${taunted.threat["p2"] ?: 0},"tileX":${fp.position.tileX},"weaponDur":${fp.equipment.getEquipped(EquipmentSlot.WEAPON)?.durability ?: 0}}}"""
        val actual = runOracle(oracle!!, """{"slice9a":{"seed":$seed}}""")
        assertEquals(expected, actual)
    }
}
