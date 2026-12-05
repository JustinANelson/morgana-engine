package com.morgana.domain

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapLayer
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.map.TilePlacement
import com.morgana.domain.map.TileProperties
import com.morgana.domain.map.TilesetDefinition
import com.morgana.domain.map.VitalType
import com.morgana.domain.replay.StateHasher
import com.morgana.domain.script.ScriptCapability
import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.script.ScriptTileAttributes
import com.morgana.domain.script.ScriptTileQueries
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.TileEntryObserver
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.TileCoord
import com.morgana.domain.spatial.WorldPosition
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertNotEquals
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertThrows
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** Tiles for scripts: the attribute codec, path and sight queries, runtime tile changes and the tile-entry seam. */
class ScriptTilesTest {

    /** A 10 x 8 field with a wall down column 4 (rows 0 to 6), open at the bottom row. */
    private fun walledMap(): MapDefinition {
        val base = MapDefinition(id = 1, name = "Field", width = 10, height = 8)
        val cells = base.cells.toMutableList()
        for (y in 0..6) cells[base.cellIndex(4, y)] = MapCell(attribute = TileAttribute.Blocked)
        return base.copy(cells = cells)
    }

    private fun world(capabilities: Set<String>? = null): WorldSimulation {
        val sim = WorldSimulation(SeededRandomSource(3L), game = CompiledGame.compile(MorganaClassic.definition.copy(capabilities = capabilities)))
        sim.registerMap(walledMap())
        return sim
    }

    private fun WorldSimulation.hero(x: Int, y: Int) = spawnOrUpdatePlayer(
        CharacterState(
            id = "h", accountId = "a-h", name = "h",
            attributes = mapOf("str" to 10, "def" to 10, "agi" to 10, "vit" to 10),
            position = WorldPosition.fromTile(1, x, y, Direction.DOWN)
        ).recalculateVitals(game, items, refill = true)
    )

    @Test
    fun `every tile attribute goes to a tree and back, and bad trees say what is wrong`() {
        val samples = listOf(
            TileAttribute.None, TileAttribute.Blocked, TileAttribute.NpcAvoid, TileAttribute.BankTile,
            TileAttribute.DirectionalBlock(blockUp = true, blockLeft = true),
            TileAttribute.Warp(2, 3, 4, Direction.LEFT), TileAttribute.Warp(2, 3, 4),
            TileAttribute.ItemSpawn(7, 2, 50), TileAttribute.KeyDoor(9, consumeKey = true, unlockDurationTicks = 40),
            TileAttribute.ResourceNode(3), TileAttribute.ShopTile(5),
            TileAttribute.HealTrap(VitalType.MP, 4, isTrapDamage = true, intervalTicks = 10, animationId = 2),
            TileAttribute.Slide(Direction.UP), TileAttribute.LightSource(96f, "#00FF00", 0.5f, flicker = false),
            TileAttribute.SoundEmitter("waves", 6, 30)
        )
        for (a in samples) assertEquals(a, ScriptTileAttributes.fromTree(ScriptTileAttributes.toTree(a)), a.toString())

        assertEquals(TileAttribute.Blocked, ScriptTileAttributes.fromTree("blocked"))
        assertEquals(TileAttribute.Slide(Direction.DOWN), ScriptTileAttributes.fromTree(mapOf("_type" to "slide", "direction" to "down")))
        assertEquals(TileAttribute.None, ScriptTileAttributes.fromTree(null))
        val missing = assertThrows(IllegalArgumentException::class.java) { ScriptTileAttributes.fromTree(mapOf("type" to "warp", "targetX" to 1)) }
        assertTrue("targetMapId" in missing.message!!, missing.message)
        assertThrows(IllegalArgumentException::class.java) { ScriptTileAttributes.fromTree("lava") }
        assertThrows(IllegalArgumentException::class.java) { ScriptTileAttributes.fromTree(mapOf("type" to "slide", "direction" to "sideways")) }
    }

    @Test
    fun `paths go round walls, give up when walled in or out of budget, and sight stops at walls`() {
        val map = walledMap()
        val open = { _: TileCoord, to: TileCoord, _: Direction -> map.getCell(to)?.attribute != TileAttribute.Blocked }
        val path = ScriptTileQueries.findPath(map, 1, 1, 7, 1, 4096, open)!!
        assertEquals(TileCoord(7, 1), path.last())
        assertTrue(TileCoord(4, 7) in path, "the only way through is the gap at the bottom")
        assertEquals(6 + 6 + 6, path.size, "down 6, across 6, up 6")
        assertEquals(emptyList<TileCoord>(), ScriptTileQueries.findPath(map, 2, 2, 2, 2, 10, open))
        assertNull(ScriptTileQueries.findPath(map, 1, 1, 7, 1, 20, open), "too few tiles searched")
        assertNull(ScriptTileQueries.findPath(map, 1, 1, 4, 3, 4096, open), "the goal is a wall")

        val opaque = { x: Int, y: Int -> map.getCell(x, y)?.attribute == TileAttribute.Blocked }
        assertFalse(ScriptTileQueries.lineOfSight(map, 1, 2, 7, 2, opaque))
        assertTrue(ScriptTileQueries.lineOfSight(map, 1, 7, 8, 7, opaque), "along the open bottom row")
        assertTrue(ScriptTileQueries.lineOfSight(map, 1, 1, 3, 6, opaque))
        for ((a, b) in listOf((0 to 0) to (9 to 7), (2 to 6) to (6 to 7), (5 to 0) to (0 to 3))) {
            assertEquals(
                ScriptTileQueries.lineOfSight(map, a.first, a.second, b.first, b.second, opaque),
                ScriptTileQueries.lineOfSight(map, b.first, b.second, a.first, a.second, opaque), "the same both ways: $a $b"
            )
        }
    }

    @Test
    fun `a script opens a wall at runtime, the map keeps its revision, and putting it back restores the file's tile`() {
        val sim = world()
        val view = sim.asScriptWorldView()
        val revision = sim.maps.getValue(1).revision
        val hashBefore = StateHasher.hash(sim)
        val fingerprint = StateHasher.contentFingerprint(sim)
        assertEquals(5 + 2 + 5, view.findPath(1, 3, 2, 5, 2, 4096)!!.size, "round by the gap at the bottom")

        val events = sim.applyScriptEffect(ScriptEffect.SetTileAttribute(1, 4, 2, TileAttribute.None))
        assertEquals(TileAttribute.None, (events.single() as WorldSimulationEvent.TilesChanged).changes.single().cell.attribute)
        assertEquals(revision, sim.maps.getValue(1).revision)
        assertTrue(view.isWalkable(1, 4, 2))
        assertEquals(listOf(TileCoord(4, 2), TileCoord(5, 2)), view.findPath(1, 3, 2, 5, 2, 4096))
        assertTrue(view.getTile(1, 4, 2)!!.edited)
        assertNotEquals(hashBefore, StateHasher.hash(sim), "runtime tiles are part of the replay hash")
        assertEquals(fingerprint, StateHasher.contentFingerprint(sim), "but not of the content: the map file did not change")
        assertEquals(TileAttribute.Blocked, sim.authoredMap(1)!!.getCell(4, 2)!!.attribute)

        val grass = TilePlacement(tilesetId = 2, srcTileX = 1, srcTileY = 0)
        sim.applyScriptEffect(ScriptEffect.SetTileLayer(1, 4, 2, MapLayer.MASK_1, grass))
        assertEquals(grass, sim.maps.getValue(1).getCell(4, 2)!!.layers[MapLayer.MASK_1])

        sim.applyScriptEffect(ScriptEffect.RestoreTile(1, 4, 2))
        assertEquals(walledMap().getCell(4, 2), sim.maps.getValue(1).getCell(4, 2))
        assertFalse(view.getTile(1, 4, 2)!!.edited)
        assertTrue(sim.tileOriginals.isEmpty())
        assertEquals(hashBefore, StateHasher.hash(sim))
    }

    @Test
    fun `reset map and a new map version undo runtime tiles, and the tiles capability gates the effects`() {
        val sim = world()
        sim.applyScriptEffect(ScriptEffect.SetTileAttribute(1, 4, 0, TileAttribute.None))
        sim.applyScriptEffect(ScriptEffect.SetTileAttribute(1, 4, 1, TileAttribute.None))
        val reset = sim.applyScriptEffect(ScriptEffect.ResetMap(1))
        assertEquals(2, reset.filterIsInstance<WorldSimulationEvent.TilesChanged>().single().changes.size)
        assertEquals(walledMap().cells, sim.maps.getValue(1).cells)

        sim.applyScriptEffect(ScriptEffect.SetTileAttribute(1, 4, 0, TileAttribute.None))
        sim.registerMap(walledMap().copy(revision = 2))
        assertTrue(sim.tileOriginals.isEmpty())
        assertEquals(TileAttribute.Blocked, sim.maps.getValue(1).getCell(4, 0)!!.attribute)

        assertTrue(sim.applyScriptEffect(ScriptEffect.SetTileAttribute(1, 4, 0, TileAttribute.ResourceNode(1))).isEmpty(), "spawns cannot be set later")
        assertTrue(sim.applyScriptEffect(ScriptEffect.SetTileAttribute(1, 99, 0, TileAttribute.None)).isEmpty(), "off the map")

        val locked = world(capabilities = ScriptCapability.ALL - ScriptCapability.TILES)
        assertTrue(locked.applyScriptEffect(ScriptEffect.SetTileAttribute(1, 4, 0, TileAttribute.None)).isEmpty())
        assertEquals(TileAttribute.Blocked, locked.maps.getValue(1).getCell(4, 0)!!.attribute)
    }

    @Test
    fun `tile snapshots carry tileset tags and material, and stepping onto a tile tells the observers`() {
        val sim = world()
        sim.tilesets[2] = TilesetDefinition(
            id = 2, name = "Dungeon", defaultMaterial = "stone",
            tiles = listOf(TileProperties(x = 3, y = 0, material = "wood", tags = listOf("trap")))
        )
        val trap = TilePlacement(tilesetId = 2, srcTileX = 3, srcTileY = 0)
        sim.applyScriptEffect(ScriptEffect.SetTileLayer(1, 2, 3, MapLayer.GROUND, trap))
        val tile = sim.asScriptWorldView().getTile(1, 2, 3)!!
        assertEquals(setOf("trap"), tile.tags)
        assertEquals("wood", tile.material)

        val entered = mutableListOf<TileCoord>()
        sim.install(object : TileEntryObserver {
            override fun onEnterTile(sim: WorldSimulation, player: CharacterState, out: MutableList<WorldSimulationEvent>) {
                entered += player.position.tileCoord
            }
        })
        sim.hero(2, 1)
        fun step(d: Direction) { repeat(10) { sim.stepTick() }; sim.movePlayer("h", d) }
        step(Direction.DOWN)
        step(Direction.DOWN)
        assertEquals(listOf(TileCoord(2, 2), TileCoord(2, 3)), entered)
        sim.spawnOrUpdatePlayer(sim.players.getValue("h").copy(position = WorldPosition.fromTile(1, 3, 3, Direction.RIGHT)))
        step(Direction.RIGHT)
        assertEquals(2, entered.size, "walking into the wall at column 4 enters nothing")
    }
}
