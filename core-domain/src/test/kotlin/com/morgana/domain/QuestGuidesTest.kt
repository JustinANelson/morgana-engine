package com.morgana.domain

import com.morgana.domain.event.PlayerQuestState
import com.morgana.domain.event.QuestDefinition
import com.morgana.domain.event.QuestObjective
import com.morgana.domain.event.QuestObjectiveType
import com.morgana.domain.event.QuestStatus
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapNeighborLinks
import com.morgana.domain.map.MapNpcSpawnSlot
import com.morgana.domain.map.QuestGuides
import com.morgana.domain.map.TileAttribute
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** Cross-map quest directions: the first step of the route to a target on another map. */
class QuestGuidesTest {
    // 1 (east border) -> 2 -> 3 (a warp tile at 4,4), 4 is far away with nothing leading to it
    private fun map(id: Int, name: String, neighbors: MapNeighborLinks = MapNeighborLinks(), spawns: List<MapNpcSpawnSlot> = emptyList(), warp: Triple<Int, Int, Int>? = null): MapDefinition {
        val cells = MutableList(10 * 10) { MapCell() }
        if (warp != null) cells[4 * 10 + 4] = MapCell(attribute = TileAttribute.Warp(warp.first, warp.second, warp.third))
        return MapDefinition(id = id, name = name, width = 10, height = 10, neighbors = neighbors, npcSpawns = spawns, cells = cells)
    }

    private val maps = listOf(
        map(1, "Town", MapNeighborLinks(eastMapId = 2)),
        map(2, "Road", MapNeighborLinks(westMapId = 1), warp = Triple(3, 1, 1)),
        map(3, "Cave", spawns = listOf(MapNpcSpawnSlot(slotIndex = 0, npcId = 7, spawnX = 5, spawnY = 5))),
        map(4, "Island", spawns = listOf(MapNpcSpawnSlot(slotIndex = 0, npcId = 8, spawnX = 5, spawnY = 5)))
    ).associateBy { it.id }

    private fun quest(type: QuestObjectiveType, target: Int, id: Int = 1) =
        QuestDefinition(id = id, name = "Q$id", objectives = listOf(QuestObjective(type, target, 1)))

    private fun active(id: Int = 1) = mapOf(id to PlayerQuestState(id, QuestStatus.IN_PROGRESS, listOf(0)))

    @Test
    fun `a target two maps away is reached by the border toward the road`() {
        val guides = QuestGuides.compute(maps, 1, 2, 5, active(), mapOf(1 to quest(QuestObjectiveType.KILL_NPC, 7)))
        val g = guides.single()
        assertEquals(1, g.mapId)
        assertEquals(9, g.tileX, "the east edge of the town")
        assertEquals(5, g.tileY, "the border tile level with the player")
        assertEquals("Cave", g.targetMapName)
        assertEquals("Road", g.viaMapName)
    }

    @Test
    fun `from the road the way to the cave is its warp tile`() {
        val g = QuestGuides.compute(maps, 2, 0, 0, active(), mapOf(1 to quest(QuestObjectiveType.TALK_TO_NPC, 7))).single()
        assertEquals(4 to 4, g.tileX to g.tileY)
        assertEquals("Cave", g.viaMapName)
    }

    @Test
    fun `same-map targets return nearest spawn tile, while unreachable or done objectives return none`() {
        val defs = mapOf(1 to quest(QuestObjectiveType.KILL_NPC, 7), 2 to quest(QuestObjectiveType.KILL_NPC, 8, id = 2))
        val local = QuestGuides.compute(maps, 3, 1, 1, active(), defs).single()
        assertEquals(3, local.mapId)
        assertEquals(5 to 5, local.tileX to local.tileY, "points straight to the spawn tile on the current map")
        assertTrue(QuestGuides.compute(maps, 1, 2, 5, active(2), defs).isEmpty(), "the island cannot be reached from the town")
        val done = mapOf(1 to PlayerQuestState(1, QuestStatus.IN_PROGRESS, listOf(1)))
        assertTrue(QuestGuides.compute(maps, 1, 2, 5, done, defs).isEmpty(), "a finished objective needs no direction")
    }

    @Test
    fun `visit-map objectives are guided too`() {
        val g = QuestGuides.compute(maps, 1, 2, 5, active(), mapOf(1 to quest(QuestObjectiveType.VISIT_MAP, 3))).single()
        assertEquals("Cave", g.targetMapName)
    }

    @Test
    fun `seamless world grid picks globally nearest target across borders without jumping`() {
        val west = MapDefinition(
            id = 10, name = "West", width = 10, height = 10, worldX = 0, worldY = 0,
            neighbors = MapNeighborLinks(eastMapId = 11),
            npcSpawns = listOf(MapNpcSpawnSlot(0, npcId = 99, spawnX = 8, spawnY = 2)),
            cells = MutableList(100) { MapCell() }
        )
        val east = MapDefinition(
            id = 11, name = "East", width = 10, height = 10, worldX = 10, worldY = 0,
            neighbors = MapNeighborLinks(westMapId = 10),
            npcSpawns = listOf(MapNpcSpawnSlot(0, npcId = 99, spawnX = 9, spawnY = 9)),
            cells = MutableList(100) { MapCell() }
        )
        val world = mapOf(10 to west, 11 to east)
        val defs = mapOf(1 to quest(QuestObjectiveType.KILL_NPC, 99))
        // Standing at (1, 2) on East (world 11, 2): West's spawn at (8, 2) (world 8, 2) is only 3 tiles away,
        // while East's own spawn at (9, 9) (world 19, 9) is 15 tiles away.
        val g = QuestGuides.compute(world, 11, 1, 2, active(), defs).single()
        assertEquals(-2 to 2, g.tileX to g.tileY, "points directly across seamless seam to West's closer spawn")
        assertEquals("West", g.targetMapName)
    }

    @Test
    fun `liveTargets skips dead spawns right next to player and picks nearest living target`() {
        val west = MapDefinition(
            id = 10, name = "West", width = 10, height = 10, worldX = 0, worldY = 0,
            neighbors = MapNeighborLinks(eastMapId = 11),
            npcSpawns = listOf(MapNpcSpawnSlot(0, npcId = 99, spawnX = 8, spawnY = 2)),
            cells = MutableList(100) { MapCell() }
        )
        val east = MapDefinition(
            id = 11, name = "East", width = 10, height = 10, worldX = 10, worldY = 0,
            neighbors = MapNeighborLinks(westMapId = 10),
            npcSpawns = listOf(
                MapNpcSpawnSlot(0, npcId = 99, spawnX = 2, spawnY = 2),
                MapNpcSpawnSlot(1, npcId = 99, spawnX = 9, spawnY = 9)
            ),
            cells = MutableList(100) { MapCell() }
        )
        val world = mapOf(10 to west, 11 to east)
        val defs = mapOf(1 to quest(QuestObjectiveType.KILL_NPC, 99))
        // The spawn at East (2, 2) right next to player (1, 2) is dead; only West (8, 2) is alive at (7, 3).
        val g = QuestGuides.compute(world, 11, 1, 2, active(), defs) { mid, _, _ ->
            if (mid == 10) listOf(7 to 3) else emptyList()
        }.single()
        assertEquals(-3 to 3, g.tileX to g.tileY, "skips dead local spawn and points to live mob on West")
        assertEquals("West", g.targetMapName)
    }
}
