package com.morgana.domain

import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapProjection
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.findTilePath
import com.morgana.domain.sim.reachableTilesFor
import com.morgana.domain.spatial.GridPathfinder
import com.morgana.domain.spatial.TileCoord
import com.morgana.domain.validation.ContentCatalog
import com.morgana.domain.validation.ContentValidator
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class ElevationAndHexPathTest {

    @Test
    fun `MapCell elevation defaults to 0 with unchanged fingerprint and validates 0 to 8`() {
        val flat = MapCell()
        assertFalse(flat.toString().contains("elevation="))
        val cliff = MapCell(elevation = 3)
        assertTrue(cliff.toString().contains("elevation=3"))

        val badMap = MapDefinition(
            id = 1,
            name = "Cliff",
            width = 6,
            height = 6,
            cells = List(36) { i -> if (i == 4) MapCell(elevation = 9) else MapCell() }
        )
        val report = ContentValidator.validate(ContentCatalog(maps = mapOf(1 to badMap)), MorganaClassic.definition)
        assertTrue(report.errors.any { it.code == "invalid_elevation" && it.pointer == "/cells/4/elevation" })
    }

    @Test
    fun `GridPathfinder findPath and reachableTiles honor hex 6-neighbor topology`() {
        val start = TileCoord(2, 2)
        val goal = TileCoord(3, 1) // odd-r diagonal neighbor from even row? No, (2,2)->(2,1) is step, (3,1) is distance 2
        val res = GridPathfinder.findPath(
            width = 8,
            height = 8,
            start = start,
            goal = TileCoord(2, 1),
            canStep = { _, _, _ -> true },
            projection = MapProjection.HEX
        )
        assertTrue(res.reachedGoal)
        assertEquals(listOf(TileCoord(2, 2), TileCoord(2, 1)), res.path)

        val reached1 = GridPathfinder.reachableTiles(
            width = 8,
            height = 8,
            start = TileCoord(3, 3),
            maxSteps = 1,
            projection = MapProjection.HEX,
            canStep = { _, _, _ -> true }
        )
        assertEquals(7, reached1.size) // center + 6 hex neighbors
        assertTrue(goal in GridPathfinder.reachableTiles(8, 8, TileCoord(2, 2), 2, MapProjection.HEX, canStep = { _, _, _ -> true }))
    }

    @Test
    fun `elevation maxClimb and maxDrop restrict A star and reachableTiles`() {
        val sim = WorldSimulation(SeededRandomSource(11L), game = CompiledGame.compile(MorganaClassic.definition))
        var map = MapDefinition(id = 1, name = "Plateau", width = 8, height = 8, projection = MapProjection.ISOMETRIC)
        // Raised plateau on x >= 4 with elevation 2
        for (y in 0 until 8) {
            for (x in 4 until 8) {
                map = map.withCell(x, y, MapCell(elevation = 2))
            }
        }
        sim.registerMap(map)

        val blocked = sim.findTilePath(1, TileCoord(3, 3), TileCoord(4, 3), maxClimb = 1, maxDrop = 1)
        assertFalse(blocked.reachedGoal)

        val allowed = sim.findTilePath(1, TileCoord(3, 3), TileCoord(4, 3), maxClimb = 2, maxDrop = 2)
        assertTrue(allowed.reachedGoal)

        val reach = sim.reachableTilesFor(1, TileCoord(3, 3), maxSteps = 2, maxClimb = 1, maxDrop = 1)
        assertTrue(reach.keys.all { it.x <= 3 })
    }
}
