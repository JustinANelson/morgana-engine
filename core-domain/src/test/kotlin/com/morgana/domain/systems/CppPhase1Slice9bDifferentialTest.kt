package com.morgana.domain.systems

import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.HomeAccessPolicy
import com.morgana.domain.game.BlankGame
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.HousingDefinition
import com.morgana.domain.game.HousingTierDefinition
import com.morgana.domain.game.RelationshipsDefinition
import com.morgana.domain.game.VillagerDefinition
import com.morgana.domain.game.WorldFlagDefinition
import com.morgana.domain.game.WorldFlagsDefinition
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemType
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import java.io.File
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test

class CppPhase1Slice9bDifferentialTest {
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
    fun `world flags, relationships, housing and trading match Kotlin`() {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        val seed = 42L
        val def = BlankGame.definition.copy(
            worldFlags = WorldFlagsDefinition(flags = listOf(WorldFlagDefinition(id = "bridge_open", name = "Bridge Open"))),
            relationships = RelationshipsDefinition(
                pointsPerHeart = 100,
                maxHearts = 10,
                giftsPerDay = 1,
                giftsPerWeek = 2,
                villagers = listOf(VillagerDefinition(npcId = 5, loved = listOf(20)))
            ),
            housing = HousingDefinition(
                enabled = true,
                defaultAccess = HomeAccessPolicy.OWNER_ONLY,
                tiers = listOf(HousingTierDefinition(tier = 1, name = "Cottage", templateMapId = 10, entryX = 2, entryY = 2, maxObjects = 10))
            )
        )

        val sim = WorldSimulation(rng = SeededRandomSource(seed), game = CompiledGame.compile(def))
        sim.registerMap(MapDefinition(id = 1, name = "Town", width = 12, height = 12, cells = List(144) { MapCell() }))
        sim.registerMap(MapDefinition(id = 10, name = "Cottage", width = 12, height = 12, instanced = true, cells = List(144) { MapCell() }))
        sim.npcs[5] = NpcDefinition(id = 5, name = "Mira")

        val coin = ItemDefinition(id = 1, name = "Gold", type = ItemType.CURRENCY, stackable = true)
        val flower = ItemDefinition(id = 20, name = "Lily", type = ItemType.MATERIAL, stackable = true)
        sim.items[1] = coin
        sim.items[20] = flower

        val p1 = CharacterState(
            id = "p1", accountId = "acc1", name = "p1", classId = 1, level = 1,
            position = WorldPosition.fromTile(1, 2, 2, Direction.RIGHT, 32)
        ).let {
            it.copy(inventory = it.inventory.addItem(coin, 100).updatedInventory.addItem(flower, 3).updatedInventory)
        }
        val p2 = CharacterState(
            id = "p2", accountId = "acc2", name = "p2", classId = 1, level = 1,
            position = WorldPosition.fromTile(1, 3, 2, Direction.LEFT, 32)
        ).let {
            it.copy(inventory = it.inventory.addItem(coin, 25).updatedInventory)
        }
        sim.spawnOrUpdatePlayer(p1)
        sim.spawnOrUpdatePlayer(p2)

        val out = mutableListOf<WorldSimulationEvent>()
        WorldFlagSystem.set(sim, "bridge_open", true, out)
        RelationshipSystem.giveGift(sim, "p1", 5, 20, out)
        RelationshipSystem.addPoints(sim, "p1", 5, 30, out)
        HousingSystem.ensureHome(sim, "p1", 1)
        HousingSystem.invite(sim, "p1", "p2")
        val p2Allowed = HousingSystem.canEnter(sim, sim.players.getValue("p2"), "p1")
        HousingSystem.enterHome(sim, sim.players.getValue("p1"), "p1", out)
        val insideOwned = HousingSystem.homeOwnerOf(sim, sim.players.getValue("p1").position.mapId) == "p1"
        HousingSystem.leaveHome(sim, sim.players.getValue("p1"), out)

        sim.initiateTradeImpl("p1", "p2")
        sim.addTradeOfferItemImpl("p1", 0, 40)
        sim.addTradeOfferItemImpl("p2", 0, 10)
        sim.lockAndConfirmTradeImpl("p1", false)
        sim.lockAndConfirmTradeImpl("p2", false)
        sim.lockAndConfirmTradeImpl("p1", true)
        sim.lockAndConfirmTradeImpl("p2", true)

        val fv = RelationshipSystem.view(sim, "p1", 5)
        val expected = """{"slice9b":{"flagOpen":${WorldFlagSystem.isSet(sim, "bridge_open")},"insideOwned":$insideOwned,"lilies":${sim.players.getValue("p1").inventory.totalCountOf(20)},"p1Gold":${sim.players.getValue("p1").inventory.totalCountOf(1)},"p2Allowed":$p2Allowed,"p2Gold":${sim.players.getValue("p2").inventory.totalCountOf(1)},"relHearts":${fv?.hearts ?: 0},"relPoints":${fv?.points ?: 0}}}"""
        val actual = runOracle(oracle!!, """{"slice9b":{"seed":$seed}}""")
        assertEquals(expected, actual)
    }
}
