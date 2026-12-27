package com.morgana.domain

import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapLayer
import com.morgana.domain.map.StandeeView
import com.morgana.domain.map.TilePlacement
import com.morgana.domain.map.TileProperties
import com.morgana.domain.map.TilesetCatalog
import com.morgana.domain.map.TilesetDefinition
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.findTilePath
import com.morgana.domain.sim.reachableTilesFor
import com.morgana.domain.spatial.TileCoord
import com.morgana.domain.validation.ContentCatalog
import com.morgana.domain.validation.ContentValidator
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class TerrainMoveCostTest {

    private fun buildSwampSim(): WorldSimulation {
        val sim = WorldSimulation(SeededRandomSource(9L), game = CompiledGame.compile(MorganaClassic.definition))
        sim.tilesets[1] = TilesetDefinition(
            id = 1,
            name = "Terrain",
            tiles = listOf(
                TileProperties(x = 0, y = 0, moveCost = 1, tags = listOf("road")),
                TileProperties(x = 1, y = 0, moveCost = 6, tags = listOf("swamp")),
                TileProperties(x = 2, y = 0, moveCost = 3, tags = listOf("forest"))
            )
        )
        var map = MapDefinition(id = 1, name = "Marsh", width = 6, height = 5)
        for (y in 0 until 5) {
            for (x in 0 until 6) {
                val tx = when {
                    y == 2 && x in 1..3 -> 1 // swamp band across middle row
                    y == 4 && x in 1..3 -> 2 // forest patch
                    else -> 0
                }
                map = map.withCell(x, y, MapCell(layers = mapOf(MapLayer.GROUND to TilePlacement(1, tx, 0))))
            }
        }
        sim.registerMap(map)
        return sim
    }

    @Test
    fun `TileProperties toString omits null moveCost and validator enforces 1 to 16`() {
        val plain = TileProperties(x = 0, y = 0, material = "grass")
        assertFalse(plain.toString().contains("moveCost="))
        val weighted = TileProperties(x = 0, y = 0, moveCost = 4)
        assertTrue(weighted.toString().contains("moveCost=4"))

        val validOnlyCost = TilesetDefinition(id = 1, name = "Valid", tiles = listOf(weighted))
        val okReport = ContentValidator.validate(ContentCatalog(tilesets = mapOf(1 to validOnlyCost)), MorganaClassic.definition)
        assertTrue(okReport.errors.isEmpty())
        assertTrue(okReport.warnings.none { it.code == "empty_entry" })

        val badTileset = TilesetDefinition(
            id = 1,
            name = "Bad",
            tiles = listOf(
                TileProperties(x = 0, y = 0, moveCost = 0),
                TileProperties(x = 1, y = 0, moveCost = 17)
            )
        )
        val badReport = ContentValidator.validate(ContentCatalog(tilesets = mapOf(1 to badTileset)), MorganaClassic.definition)
        assertTrue(badReport.errors.any { it.code == "out_of_range" && it.pointer == "/tiles/0/moveCost" })
        assertTrue(badReport.errors.any { it.code == "out_of_range" && it.pointer == "/tiles/1/moveCost" })
    }

    @Test
    fun `standeeBasePx is left out of toString while null and validated to 0 to 1024`() {
        assertFalse(TileProperties(x = 0, y = 0).toString().contains("standeeBasePx"))
        val tree = TileProperties(x = 0, y = 0, width = 3, height = 5, standeeBasePx = 0)
        assertTrue(tree.toString().contains("standeeBasePx=0"))
        fun report(vararg tiles: TileProperties) = ContentValidator.validate(
            ContentCatalog(tilesets = mapOf(1 to TilesetDefinition(id = 1, name = "Trees", tiles = tiles.toList()))), MorganaClassic.definition
        )
        val ok = report(tree, tree.copy(x = 3, standeeBasePx = 1024))
        assertTrue(ok.errors.isEmpty())
        assertTrue(ok.warnings.none { it.code == "empty_entry" })
        val bad = report(tree.copy(standeeBasePx = -1), tree.copy(standeeBasePx = 1025))
        assertEquals(listOf("/tiles/0/standeeBasePx", "/tiles/1/standeeBasePx"), bad.errors.filter { it.code == "out_of_range" }.map { it.pointer })
    }

    @Test
    fun `standeeTurns are left out of toString while empty and must name standee entries`() {
        val side = StandeeView(2, 4, 0)
        val house = TileProperties(x = 0, y = 0, width = 3, height = 4, standeeBasePx = 8)
        assertFalse(house.toString().contains("standeeTurns"))
        assertTrue(house.copy(standeeTurns = listOf(side)).toString().contains("standeeTurns"))
        fun errors(entry: TileProperties) = ContentValidator.validate(
            ContentCatalog(tilesets = mapOf(
                1 to TilesetDefinition(id = 1, name = "Houses", tiles = listOf(entry)),
                2 to TilesetDefinition(id = 2, name = "Sides", tiles = listOf(house.copy(x = 4), TileProperties(x = 9, y = 9, blocks = true)))
            )), MorganaClassic.definition
        ).errors.map { it.code to it.pointer }
        assertEquals(emptyList<Pair<String, String>>(), errors(house.copy(standeeTurns = listOf(side))))
        assertEquals(
            listOf("missing_reference" to "/tiles/0/standeeTurns/1", "missing_reference" to "/tiles/0/standeeTurns/2"),
            errors(house.copy(standeeTurns = listOf(side, StandeeView(2, 9, 9), StandeeView(3, 0, 0))))
        )
        assertEquals(listOf("not_a_standee" to "/tiles/0/standeeTurns"), errors(house.copy(standeeBasePx = null, standeeTurns = listOf(side))))
        assertEquals(listOf("out_of_range" to "/tiles/0/standeeTurns"), errors(house.copy(standeeTurns = List(32) { side })))
    }

    @Test
    fun `an animated standee keeps its frames apart and may spread its copies`() {
        val mill = TileProperties(x = 0, y = 0, width = 6, height = 7, standeeBasePx = 9, animationFrames = 8, animationSpeedMs = 150, animationFrameStep = 6)
        assertFalse(mill.toString().contains("animationSpread"))
        assertTrue(mill.copy(animationSpread = true).toString().contains("animationSpread=true"))
        fun report(entry: TileProperties) = ContentValidator.validate(
            ContentCatalog(tilesets = mapOf(1 to TilesetDefinition(id = 1, name = "Mills", tiles = listOf(entry)))), MorganaClassic.definition
        )
        for (ok in listOf(mill, mill.copy(animationSpread = true), mill.copy(animationFrameStep = null), mill.copy(animationFrames = 1, animationFrameStep = 1))) {
            assertTrue(report(ok).errors.isEmpty(), "$ok")
        }
        assertEquals(listOf("overlapping_frames" to "/tiles/0/animationFrameStep"), report(mill.copy(animationFrameStep = 5)).errors.map { it.code to it.pointer })
        for (idle in listOf(mill.copy(animationSpread = true, standeeBasePx = null), mill.copy(animationSpread = true, animationFrames = 1))) {
            assertTrue(report(idle).warnings.any { it.code == "no_effect" && it.pointer == "/tiles/0/animationSpread" })
        }
    }

    @Test
    fun `TilesetCatalog moveCost applies tag overrides`() {
        val catalog = TilesetCatalog(
            listOf(
                TilesetDefinition(
                    id = 1,
                    name = "T",
                    tiles = listOf(
                        TileProperties(x = 1, y = 0, moveCost = 6, tags = listOf("swamp"))
                    )
                )
            )
        )
        val cell = MapCell(layers = mapOf(MapLayer.GROUND to TilePlacement(1, 1, 0)))
        assertEquals(6, catalog.moveCost(cell))
        assertEquals(1, catalog.moveCost(cell, mapOf("swamp" to 1)))
    }

    @Test
    fun `findTilePath routes around swamp and tag overrides cut through`() {
        val sim = buildSwampSim()
        val start = TileCoord(0, 2)
        val goal = TileCoord(4, 2)

        val detour = sim.findTilePath(1, start, goal, useTerrainCost = true)
        assertTrue(detour.reachedGoal)
        assertTrue(detour.path.none { it.y == 2 && it.x in 1..3 }, "weighted A* should avoid 6-cost swamp")

        val direct = sim.findTilePath(1, start, goal, useTerrainCost = true, terrainCosts = mapOf("swamp" to 1))
        assertTrue(direct.reachedGoal)
        assertTrue(direct.path.all { it.y == 2 }, "amphibious override should walk straight through swamp")
    }

    @Test
    fun `reachableTilesFor accumulates weighted terrain costs`() {
        val sim = buildSwampSim()
        val reach = sim.reachableTilesFor(1, TileCoord(0, 4), maxSteps = 3, useTerrainCost = true)
        assertEquals(0, reach[TileCoord(0, 4)])
        assertEquals(3, reach[TileCoord(1, 4)])
        assertFalse(TileCoord(2, 4) in reach, "second forest tile costs 6 > budget 3")
    }
}
