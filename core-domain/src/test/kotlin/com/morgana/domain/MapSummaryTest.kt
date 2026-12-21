package com.morgana.domain

import com.morgana.domain.content.ClassDefinition
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapNpcSpawnSlot
import com.morgana.domain.map.MapRegion
import com.morgana.domain.map.MapSummarizer
import com.morgana.domain.map.MapSummaryOptions
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.validation.ContentCatalog
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class MapSummaryTest {
    // 12 x 8: a wall down column 6 with a gap at row 4, a warp at (10,1), a spawn at (2,6), a region on the left half.
    private fun map(gap: Boolean = true): MapDefinition {
        val w = 12; val h = 8
        val cells = List(w * h) { i ->
            val x = i % w; val y = i / w
            when {
                x == 6 && !(gap && y == 4) -> MapCell(attribute = TileAttribute.Blocked)
                x == 10 && y == 1 -> MapCell(attribute = TileAttribute.Warp(2, 1, 1))
                else -> MapCell()
            }
        }
        return MapDefinition(id = 1, name = "Yard", width = w, height = h, cells = cells,
            npcSpawns = listOf(MapNpcSpawnSlot(0, 5, 2, 6)), regions = listOf(MapRegion("west_yard", "West yard", 0, 0, 6, 8, listOf("town"))))
    }

    private val catalog = ContentCatalog(
        maps = mapOf(2 to MapDefinition(id = 2, name = "Cellar")),
        classes = mapOf(1 to ClassDefinition(id = 1, name = "Hero", startMapId = 1, startX = 1, startY = 1)),
        npcs = mapOf(5 to NpcDefinition(id = 5, name = "Rat", level = 2))
    )

    @Test
    fun `landmarks, routes and ascii describe the map`() {
        val s = MapSummarizer.summarize(map(), catalog, MapSummaryOptions(includeAscii = true))
        assertEquals(12 * 8 - 7, s.openTiles)
        val kinds = s.landmarks.map { it.kind }
        assertTrue(listOf("class_start", "region", "warp", "npc_spawn").all { it in kinds }, kinds.toString())
        assertTrue(s.landmarks.first { it.kind == "warp" }.label.contains("Cellar"))
        assertTrue(s.landmarks.first { it.kind == "npc_spawn" }.label.contains("Rat"))
        val toWarp = s.routes.first { setOf(it.from, it.to) == setOf("start1", "warp@10,1") }
        assertTrue(toWarp.reachable)
        val crossing = toWarp.waypoints.zipWithNext().any { (p, q) -> p[1] == 4 && q[1] == 4 && minOf(p[0], q[0]) < 6 && maxOf(p[0], q[0]) > 6 }
        assertTrue(crossing, "the route goes through the gap: ${toWarp.waypoints}")
        assertEquals(listOf(1, 1), toWarp.waypoints.first().takeIf { toWarp.from == "start1" } ?: toWarp.waypoints.last())
        assertEquals(8, s.ascii.size)
        assertEquals('W', s.ascii[1][10]); assertEquals('#', s.ascii[0][6]); assertEquals('N', s.ascii[6][2])
        assertEquals(1, s.areas.size)
        assertTrue(s.openSites.isNotEmpty() && s.openSites.all { it.width >= 3 && it.height >= 3 })
    }

    @Test
    fun `a sealed wall splits the map into areas and the route is unreachable`() {
        val s = MapSummarizer.summarize(map(gap = false), catalog)
        assertEquals(2, s.areas.size)
        assertFalse(s.routes.first { setOf(it.from, it.to) == setOf("start1", "warp@10,1") }.reachable)
        assertTrue(s.ascii.isEmpty())
        assertEquals(s, MapSummarizer.summarize(map(gap = false), catalog))
    }
}
