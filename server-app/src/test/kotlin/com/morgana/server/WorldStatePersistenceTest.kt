package com.morgana.server

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.WorldObject
import com.morgana.domain.game.ClockDefinition
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.CropDefinition
import com.morgana.domain.game.CropGrowth
import com.morgana.domain.game.CropStage
import com.morgana.domain.game.FarmingDefinition
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.game.WorldObjectKind
import com.morgana.domain.game.WorldObjectsDefinition
import com.morgana.domain.item.Inventory
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemType
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.systems.WorldObjectResult
import com.morgana.persistence.MorganaDataStore
import com.morgana.persistence.WorldObjectRepository
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertNotEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Files
import java.nio.file.Path

/** Things placed on maps survive a restart: one file per map, written off the tick thread and on shutdown. */
class WorldStatePersistenceTest {
    private fun obj(id: String, map: Int, x: Int, y: Int) = WorldObject(id, "wall", map, x, y, "p", "g", 40, 123L, mapOf("tier" to "2"))

    @Test
    fun `objects are saved one file per map and read back exactly`(@TempDir dir: Path) {
        val repo = WorldObjectRepository(dir.resolve("world-objects"))
        assertEquals(emptyList<WorldObject>(), repo.loadAll(), "nothing saved yet")
        val a = listOf(obj("obj-1", 1, 3, 4), obj("obj-2", 1, 5, 6))
        val b = listOf(obj("obj-3", 7, 0, 0))
        repo.save(1, a)
        repo.save(7, b)
        assertTrue(Files.exists(dir.resolve("world-objects/map_1.json")) && Files.exists(dir.resolve("world-objects/map_7.json")))
        assertEquals(a + b, repo.loadAll(), "map by map, in id order, every field")

        repo.save(1, emptyList())
        assertFalse(Files.exists(dir.resolve("world-objects/map_1.json")), "a map with nothing left has no file")
        assertEquals(b, repo.loadAll())
    }

    @Test
    fun `a file that cannot be read is reported and skipped, and left as it was`(@TempDir dir: Path) {
        val repo = WorldObjectRepository(dir.resolve("world-objects"))
        repo.save(1, listOf(obj("obj-1", 1, 1, 1)))
        Files.writeString(dir.resolve("world-objects/map_2.json"), "{ this is not json")
        val problems = mutableListOf<String>()
        assertEquals(listOf(obj("obj-1", 1, 1, 1)), repo.loadAll { problems += it }, "the good map still loads")
        assertEquals(1, problems.size)
        assertTrue(problems.single().contains("map_2.json"), problems.single())
        assertEquals("{ this is not json", Files.readString(dir.resolve("world-objects/map_2.json")), "the bad file is not touched")
    }

    private val game = CompiledGame.compile(
        MorganaClassic.definition.copy(worldObjects = WorldObjectsDefinition(listOf(WorldObjectKind("wall", "Wall", maxHp = 40))))
    )

    private fun boot(dir: Path): MorganaWorldCoordinator {
        val sim = WorldSimulation(game = game)
        sim.registerMap(MapDefinition(id = 1, name = "Yard", width = 20, height = 20))
        return MorganaWorldCoordinator(dataStore = MorganaDataStore(rootDir = dir), simulation = sim)
    }

    @Test
    fun `the server saves changed maps on its autosave tick and everything on shutdown, then restores them`(@TempDir dir: Path) {
        val first = boot(dir)
        val placed = (first.simulation.placeWorldObject("wall", 1, 4, 4, "p") as WorldObjectResult.Placed).obj
        assertTrue(first.simulation.dirtyWorldObjectMaps.contains(1))
        repeat(200) { first.stepServerTick(50) } // the autosave tick
        first.flushPersistence()
        assertTrue(Files.exists(dir.resolve("world-objects/map_1.json")), "written by the autosave, not only at shutdown")
        assertTrue(first.simulation.dirtyWorldObjectMaps.isEmpty())

        // A change after the autosave is still saved when the server shuts down.
        val second = (first.simulation.placeWorldObject("wall", 1, 5, 4, "p") as WorldObjectResult.Placed).obj
        first.close()

        val restarted = boot(dir)
        assertEquals(setOf(placed.id, second.id), restarted.simulation.worldObjectsOn(1).map { it.id }.toSet(), "both came back")
        assertEquals(placed, restarted.simulation.worldObjectAt(1, 4, 4))
        assertTrue(restarted.simulation.dirtyWorldObjectMaps.isEmpty(), "loading is not a change to save")
        val next = (restarted.simulation.placeWorldObject("wall", 1, 6, 4, "p") as WorldObjectResult.Placed).obj
        assertNotEquals(placed.id, next.id)
        assertNotEquals(second.id, next.id)

        // Taking everything down removes the file at the next save.
        for (o in restarted.simulation.worldObjectsOn(1).toList()) restarted.simulation.removeWorldObject(o.id)
        restarted.close()
        assertFalse(Files.exists(dir.resolve("world-objects/map_1.json")))
    }

    @Test
    fun `planted and watered crops survive a server restart mid-growth and harvest on time`(@TempDir dir: Path) {
        val clock = ClockDefinition(dayLengthTicks = 200, daysPerSeason = 2, seasons = listOf("Spring", "Summer"), startTimePermille = 250)
        val soilKind = WorldObjectKind("soil", "Tilled soil", blocksMovement = false)
        val parsnip = CropDefinition(
            id = "parsnip", name = "Parsnip", seedItemId = 32, produceItemId = 33, minYield = 1, maxYield = 1,
            stages = listOf(CropStage("Seed", 100), CropStage("Sprout", 100), CropStage("Ripe", 0)),
            waterGrowthPercent = 200, xpReward = 7
        )
        val farming = FarmingDefinition(
            soilKind = "soil", tillToolItemIds = listOf(30), waterToolItemIds = listOf(31),
            wateredForTicks = 50, crops = listOf(parsnip)
        )
        val farmingGame = CompiledGame.compile(
            MorganaClassic.definition.copy(
                clock = clock,
                worldObjects = WorldObjectsDefinition(listOf(soilKind)),
                farming = farming
            )
        )
        val hoe = ItemDefinition(id = 30, name = "Hoe", type = ItemType.MATERIAL)
        val can = ItemDefinition(id = 31, name = "Watering can", type = ItemType.MATERIAL)
        val seed = ItemDefinition(id = 32, name = "Parsnip seeds", type = ItemType.MATERIAL, stackable = true, maxStack = 99)
        val produce = ItemDefinition(id = 33, name = "Parsnip", type = ItemType.MATERIAL, stackable = true, maxStack = 99)

        fun bootFarming(): MorganaWorldCoordinator {
            val sim = WorldSimulation(game = farmingGame)
            listOf(hoe, can, seed, produce).forEach { sim.items[it.id] = it }
            sim.registerMap(MapDefinition(id = 1, name = "Field", width = 12, height = 12))
            val bag = Inventory().addItem(hoe, 1).updatedInventory
                .addItem(can, 1).updatedInventory
                .addItem(seed, 5).updatedInventory
            sim.spawnOrUpdatePlayer(
                CharacterState(
                    id = "p", accountId = "a-p", name = "Pat",
                    position = WorldPosition.fromTile(1, 2, 2, Direction.RIGHT),
                    inventory = bag
                )
            )
            return MorganaWorldCoordinator(dataStore = MorganaDataStore(rootDir = dir), simulation = sim)
        }

        val first = bootFarming()
        first.simulation.playerInteractFacing("p") // till (3, 2)
        val seedSlot = first.simulation.players.getValue("p").inventory.slots.indexOfFirst { it?.itemId == 32 }
        first.simulation.useInventorySlot("p", seedSlot) // sow parsnip at tick 0
        repeat(40) { first.stepServerTick(50) } // tick 40
        first.simulation.playerInteractFacing("p") // water for 50 ticks -> stage 1 at 70, ripe at 150

        val savedSoil = first.simulation.worldObjectAt(1, 3, 2)!!
        assertEquals("parsnip", savedSoil.data[CropGrowth.KEY_CROP])
        assertTrue(savedSoil.data.containsKey(CropGrowth.KEY_WATERED_UNTIL))
        assertFalse(CropGrowth.state(parsnip, savedSoil.data, first.simulation.effectiveWorldTick()).ripe)
        first.close()

        val restarted = bootFarming()
        val loadedSoil = restarted.simulation.worldObjectAt(1, 3, 2)!!
        assertEquals(savedSoil.data, loadedSoil.data, "crop growth data survives restart")
        assertFalse(CropGrowth.state(parsnip, loadedSoil.data, restarted.simulation.effectiveWorldTick()).ripe, "still mid-growth at restart")

        repeat(120) { restarted.stepServerTick(50) } // past ripe tick 150
        assertTrue(CropGrowth.state(parsnip, loadedSoil.data, restarted.simulation.effectiveWorldTick()).ripe)
        restarted.simulation.playerInteractFacing("p") // harvest
        val harvestedCount = restarted.simulation.players.getValue("p").inventory.slots
            .filterNotNull().filter { it.itemId == 33 }.sumOf { it.amount }
        assertEquals(1, harvestedCount, "harvested parsnip after restart")
        assertFalse(restarted.simulation.worldObjectAt(1, 3, 2)!!.data.containsKey(CropGrowth.KEY_CROP))
        restarted.close()
    }
}
