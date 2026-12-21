package com.morgana.domain

import com.morgana.domain.content.ClassDefinition
import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.event.QuestDefinition
import com.morgana.domain.event.QuestObjective
import com.morgana.domain.event.QuestObjectiveType
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapNeighborLinks
import com.morgana.domain.map.MapNpcSpawnSlot
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.validation.ContentCatalog
import com.morgana.domain.validation.PlayabilityLint
import com.morgana.domain.validation.PlayabilityOptions
import com.morgana.domain.validation.PlayabilitySeverity
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue

class PlayabilityLintTest {

    private fun map(id: Int, w: Int = 6, h: Int = 6, neighbors: MapNeighborLinks = MapNeighborLinks(), spawns: List<MapNpcSpawnSlot> = emptyList(),
                    attrs: Map<Pair<Int, Int>, TileAttribute> = emptyMap()) =
        MapDefinition(id = id, name = "M$id", width = w, height = h, neighbors = neighbors, npcSpawns = spawns,
            cells = List(w * h) { i -> MapCell(attribute = attrs[(i % w) to (i / w)] ?: TileAttribute.None) })

    private fun cls(mapId: Int = 1, x: Int = 1, y: Int = 1) = ClassDefinition(id = 1, name = "Hero", startMapId = mapId, startX = x, startY = y)

    private fun codes(c: ContentCatalog, o: PlayabilityOptions = PlayabilityOptions()) = PlayabilityLint.lint(c, o).issues.map { it.code }

    /** A wall down column [x], except at the rows in [gaps]. */
    private fun wall(x: Int, h: Int, gaps: Set<Int> = emptySet()) = (0 until h).filter { it !in gaps }.associate { (x to it) to TileAttribute.Blocked }

    @Test
    fun `a connected game passes with every map reached`() {
        val c = ContentCatalog(
            maps = mapOf(1 to map(1, attrs = mapOf((5 to 5) to TileAttribute.Warp(2, 0, 0))), 2 to map(2, attrs = mapOf((5 to 5) to TileAttribute.Warp(1, 0, 0)))),
            classes = mapOf(1 to cls())
        )
        val r = PlayabilityLint.lint(c)
        assertTrue(r.ok)
        assertEquals(2, r.stats.reachableMaps)
        assertTrue(r.issues.none { it.severity != PlayabilitySeverity.INFO }, r.issues.toString())
    }

    @Test
    fun `a start on a blocked tile and a warp into a wall are errors`() {
        val c = ContentCatalog(
            maps = mapOf(1 to map(1, attrs = mapOf((1 to 1) to TileAttribute.Blocked, (2 to 2) to TileAttribute.Warp(1, 3, 3), (3 to 3) to TileAttribute.Blocked))),
            classes = mapOf(1 to cls())
        )
        val r = PlayabilityLint.lint(c)
        assertFalse(r.ok)
        assertEquals(setOf("start_blocked", "warp_into_blocked"), r.errors.map { it.code }.toSet())
    }

    @Test
    fun `an unlinked map is unreachable and a one-way warp into a sealed pocket is a dead end`() {
        // Map 2: a wall at column 3 seals the right side; the warp lands at (4,1) with nothing leading out.
        val c = ContentCatalog(
            maps = mapOf(1 to map(1, attrs = mapOf((5 to 5) to TileAttribute.Warp(2, 4, 1))), 2 to map(2, attrs = wall(3, 6)), 3 to map(3)),
            classes = mapOf(1 to cls())
        )
        val got = codes(c)
        assertTrue("map_unreachable" in got)
        assertTrue("dead_end" in got)
    }

    @Test
    fun `a key door counts as open only when the key can be obtained`() {
        val attrs = wall(3, 6, gaps = setOf(2)) + mapOf((3 to 2) to TileAttribute.KeyDoor(keyItemId = 50), (5 to 5) to TileAttribute.Warp(2, 0, 0))
        val locked = ContentCatalog(maps = mapOf(1 to map(1, attrs = attrs), 2 to map(2)), classes = mapOf(1 to cls()))
        assertTrue("map_unreachable" in codes(locked))
        val keyed = locked.copy(classes = mapOf(1 to cls().copy(startingItems = listOf(com.morgana.domain.item.ItemStack(itemId = 50)))))
        assertFalse("map_unreachable" in codes(keyed))
    }

    @Test
    fun `quest targets that exist nowhere reachable are reported`() {
        val q = QuestDefinition(id = 7, name = "Lost", objectives = listOf(
            QuestObjective(QuestObjectiveType.KILL_NPC, 9), QuestObjective(QuestObjectiveType.COLLECT_ITEM, 33), QuestObjective(QuestObjectiveType.VISIT_MAP, 2)))
        val c = ContentCatalog(maps = mapOf(1 to map(1), 2 to map(2)), classes = mapOf(1 to cls()), quests = mapOf(7 to q),
            npcs = mapOf(9 to NpcDefinition(id = 9, name = "Ghost")))
        val msgs = PlayabilityLint.lint(c).issues.filter { it.code == "quest_target_unreachable" }.map { it.message }
        assertEquals(3, msgs.size, msgs.toString())
    }

    @Test
    fun `seams must link back and line up`() {
        // Map 1's east edge is open only at row 0; map 2's west edge is blocked at row 0; map 2 does not link back.
        val c = ContentCatalog(
            maps = mapOf(
                1 to map(1, neighbors = MapNeighborLinks(eastMapId = 2), attrs = wall(5, 6, gaps = setOf(0))),
                2 to map(2, attrs = mapOf((0 to 0) to TileAttribute.Blocked))
            ),
            classes = mapOf(1 to cls())
        )
        val got = codes(c)
        assertTrue("seam_not_reciprocal" in got)
        assertTrue("seam_mismatch" in got)
        val closed = c.copy(maps = c.maps + (1 to map(1, neighbors = MapNeighborLinks(eastMapId = 2), attrs = wall(5, 6))))
        assertTrue("seam_closed" in codes(closed))
    }

    @Test
    fun `crowded maps and level jumps are flagged`() {
        val npcs = mapOf(1 to NpcDefinition(id = 1, name = "Rat", level = 1, behavior = NpcBehavior.ATTACK_ON_SIGHT),
            2 to NpcDefinition(id = 2, name = "Dragon", level = 30, behavior = NpcBehavior.ATTACK_ON_SIGHT))
        val c = ContentCatalog(
            maps = mapOf(
                1 to map(1, spawns = listOf(MapNpcSpawnSlot(0, 1, 2, 2)), attrs = mapOf((5 to 5) to TileAttribute.Warp(2, 0, 0))),
                2 to map(2, spawns = (0 until 3).map { MapNpcSpawnSlot(it, 2, it, 3) })
            ),
            classes = mapOf(1 to cls()), npcs = npcs
        )
        val got = codes(c, PlayabilityOptions(maxHostilesPer100Tiles = 4))
        assertTrue("spawn_level_jump" in got)
        assertTrue("spawn_density" in got)
    }

    @Test
    fun `a single gap between two exits is a choke point and the report is deterministic`() {
        val attrs = wall(3, 6, gaps = setOf(2)) + mapOf((0 to 0) to TileAttribute.Warp(2, 0, 0), (5 to 5) to TileAttribute.Warp(2, 1, 1))
        val c = ContentCatalog(maps = mapOf(1 to map(1, attrs = attrs), 2 to map(2, attrs = mapOf((5 to 5) to TileAttribute.Warp(1, 1, 1)))), classes = mapOf(1 to cls()))
        val r = PlayabilityLint.lint(c)
        val chokes = r.issues.filter { it.code == "choke_point" && it.mapId == 1 }
        assertTrue(chokes.any { it.x == 3 && it.y == 2 }, chokes.toString())
        assertEquals(r, PlayabilityLint.lint(c))
    }
}
