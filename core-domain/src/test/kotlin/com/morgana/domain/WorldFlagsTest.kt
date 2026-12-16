package com.morgana.domain

import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.GameDefinitionValidator
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.game.WorldFlagArea
import com.morgana.domain.game.WorldFlagCover
import com.morgana.domain.game.WorldFlagDefinition
import com.morgana.domain.game.WorldFlagsDefinition
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapLayer
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.map.TilePlacement
import com.morgana.domain.replay.StateHasher
import com.morgana.domain.sim.ModuleFlags
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.validation.ContentCatalog
import com.morgana.domain.validation.ContentValidator
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** Server-wide flags (`worldFlags`) and the map areas that wait for them. */
class WorldFlagsTest {
    private val ground = TilePlacement(tilesetId = 10)
    private val deck = TilePlacement(tilesetId = 20)
    private val rubble = TilePlacement(tilesetId = 30, srcTileX = 2)

    // A creek at x 4..5 with a bridge deck on it (the finished map), and a road at x 8 to a warp at (9, 2).
    private fun map(): MapDefinition {
        var m = MapDefinition(id = 1, name = "Valley", width = 10, height = 5)
        for (y in 0 until 5) for (x in 0 until 10) m = m.withCell(x, y, MapCell(mapOf(MapLayer.GROUND to ground)), bumpRevision = false)
        for (x in 4..5) m = m.withCell(x, 2, MapCell(mapOf(MapLayer.GROUND to ground, MapLayer.MASK_1 to deck)), bumpRevision = false)
        m = m.withCell(9, 2, MapCell(mapOf(MapLayer.GROUND to ground), TileAttribute.Warp(2, 1, 1)), bumpRevision = false)
        return m
    }

    private val flags = WorldFlagsDefinition(
        flags = listOf(WorldFlagDefinition("bridge", "The bridge"), WorldFlagDefinition("road", "The east road"), WorldFlagDefinition("flood")),
        areas = listOf(
            // The deck is hidden and the creek blocked until the bridge is built.
            WorldFlagArea(flag = "bridge", mapId = 1, x = 4, y = 2, width = 2, height = 1, hideTilesets = listOf(20)),
            // Rubble covers the road and closes the warp until it is cleared.
            WorldFlagArea(flag = "road", mapId = 1, x = 8, y = 2, width = 2, height = 1, cover = WorldFlagCover(MapLayer.MASK_2, 30, 2, 0)),
            // A flood closes the south row while it is on.
            WorldFlagArea(flag = "flood", mapId = 1, x = 0, y = 4, width = 3, height = 1, lockedWhenSet = true)
        )
    )

    private fun sim(modules: ModuleFlags = ModuleFlags(), def: WorldFlagsDefinition = flags): WorldSimulation {
        val s = WorldSimulation(SeededRandomSource(5L), game = CompiledGame.compile(MorganaClassic.definition.copy(worldFlags = def)))
        s.modules = modules
        s.registerMap(map())
        return s
    }

    private fun WorldSimulation.cell(x: Int, y: Int): MapCell = maps.getValue(1).let { it.cells[it.cellIndex(x, y)] }

    @Test
    fun `until its flag is set an area hides its layers, takes a cover and is blocked, and the warp on it is closed`() {
        val s = sim()
        s.stepTick()
        val creek = s.cell(4, 2)
        assertEquals(TileAttribute.Blocked, creek.attribute)
        assertFalse(MapLayer.MASK_1 in creek.layers, "the deck is hidden")
        assertEquals(ground, creek.layers[MapLayer.GROUND])
        val warp = s.cell(9, 2)
        assertEquals(TileAttribute.Blocked, warp.attribute)
        assertEquals(rubble, warp.layers[MapLayer.MASK_2])
        assertEquals(MapCell(mapOf(MapLayer.GROUND to ground)), s.cell(0, 4), "an area locked only while its flag is on stays open")
        assertEquals(map().cells, s.authoredMap(1)!!.cells, "the map as authored is unchanged")
    }

    @Test
    fun `setting a flag opens its area at once for everyone, and clearing it closes it again`() {
        val s = sim()
        s.stepTick()
        val out = mutableListOf<WorldSimulationEvent>()
        assertTrue(s.setWorldFlag("road", true, out))
        assertTrue(s.worldSwitches["road"] == true, "a flag is the world switch of its id")
        assertTrue(s.cell(9, 2).attribute is TileAttribute.Warp, "the warp is back")
        assertFalse(MapLayer.MASK_2 in s.cell(8, 2).layers)
        assertTrue(out.any { it is WorldSimulationEvent.TilesChanged && it.mapId == 1 }, "players are told")
        assertFalse(s.setWorldFlag("road", true), "setting it again changes nothing")
        assertFalse(s.setWorldFlag("nowhere", true), "an undeclared flag is refused")

        assertTrue(s.setWorldFlag("flood", true))
        assertEquals(TileAttribute.Blocked, s.cell(1, 4).attribute)
        assertTrue(s.setWorldFlag("road", false))
        assertEquals(TileAttribute.Blocked, s.cell(9, 2).attribute)
    }

    @Test
    fun `a flag switched by an event or a save settles on the next tick, and a tile a script changed since is left alone`() {
        val s = sim()
        s.stepTick()
        s.worldSwitches["bridge"] = true
        s.stepTick()
        assertEquals(deck, s.cell(4, 2).layers[MapLayer.MASK_1])
        assertTrue(s.cell(4, 2).attribute == TileAttribute.None)

        // A script lays its own tile in the road area; opening the road does not undo it.
        s.stepTick()
        val sign = MapCell(mapOf(MapLayer.GROUND to ground, MapLayer.MASK_2 to TilePlacement(tilesetId = 99)), TileAttribute.Blocked)
        s.setTileCell(1, 8, 2, sign)
        s.setWorldFlag("road", true)
        assertEquals(sign, s.cell(8, 2))
        assertTrue(s.cell(9, 2).attribute is TileAttribute.Warp)
    }

    @Test
    fun `switched off, the areas stay as the map file has them and flags cannot be set, and runs hash the same`() {
        val off = sim(ModuleFlags(disabled = setOf(OptionalModule.WORLD_FLAGS)))
        off.stepTick()
        assertEquals(map().cells, off.maps.getValue(1).cells)
        assertFalse(off.setWorldFlag("road", true))

        val a = sim()
        val b = sim()
        repeat(3) { a.stepTick(); b.stepTick() }
        a.setWorldFlag("bridge", true); b.setWorldFlag("bridge", true)
        a.stepTick(); b.stepTick()
        assertEquals(StateHasher.hash(a), StateHasher.hash(b))
    }

    @Test
    fun `validation catches undeclared flags, bad ids, empty areas and areas off the map`() {
        val bad = MorganaClassic.definition.copy(
            worldFlags = WorldFlagsDefinition(
                flags = listOf(WorldFlagDefinition("Bad Id"), WorldFlagDefinition("ok"), WorldFlagDefinition("ok")),
                areas = listOf(
                    WorldFlagArea(flag = "missing", mapId = 1, x = 0, y = 0),
                    WorldFlagArea(flag = "ok", mapId = 1, x = 0, y = 0, blocked = false),
                    WorldFlagArea(flag = "ok", mapId = 1, x = 0, y = 0, width = 0)
                )
            )
        )
        val errors = GameDefinitionValidator.validate(bad).joinToString()
        assertTrue("got 'Bad Id'" in errors, errors)
        assertTrue("declared twice" in errors, errors)
        assertTrue("'missing' is not declared" in errors, errors)
        assertTrue("changes nothing while locked" in errors, errors)
        assertTrue("at least 1" in errors, errors)

        val game = (
            MorganaClassic.definition.copy(
                worldFlags = WorldFlagsDefinition(
                    flags = listOf(WorldFlagDefinition("ok")),
                    areas = listOf(WorldFlagArea(flag = "ok", mapId = 1, x = 8, y = 4, width = 4), WorldFlagArea(flag = "ok", mapId = 3, x = 0, y = 0))
                )
            )
        )
        val report = ContentValidator.validate(ContentCatalog(maps = mapOf(1 to map())), game).issues.joinToString { it.message }
        assertTrue("does not fit on map 1" in report, report)
        assertTrue("map 3, which does not exist" in report, report)
    }
}
