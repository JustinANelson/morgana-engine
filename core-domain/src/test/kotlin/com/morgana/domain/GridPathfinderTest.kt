package com.morgana.domain

import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.game.NpcCombatDefinition
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapNpcSpawnSlot
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.flowFieldFor
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.GridPathfinder
import com.morgana.domain.spatial.TileCoord
import com.morgana.domain.spatial.WorldPosition
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertNotNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class GridPathfinderTest {
    @Test
    fun `deterministic A-star navigates around a U-shaped wall`() {
        val blocked = mutableSetOf<TileCoord>()
        for (y in 2..6) blocked += TileCoord(5, y)
        for (x in 3..5) { blocked += TileCoord(x, 2); blocked += TileCoord(x, 6) }

        val canStep: (TileCoord, TileCoord, Direction) -> Boolean = { _, to, _ -> to !in blocked }
        val r1 = GridPathfinder.findPath(12, 10, TileCoord(2, 4), TileCoord(7, 4), maxNodes = 256, canStep = canStep)
        val r2 = GridPathfinder.findPath(12, 10, TileCoord(2, 4), TileCoord(7, 4), maxNodes = 256, canStep = canStep)
        assertTrue(r1.reachedGoal)
        assertEquals(r1.path, r2.path, "A* must be strictly deterministic")
        assertEquals(TileCoord(2, 4), r1.path.first())
        assertEquals(TileCoord(7, 4), r1.path.last())
        assertTrue(r1.path.none { it in blocked })
    }

    @Test
    fun `diagonal A-star refuses to cut blocked corners`() {
        val blocked = setOf(TileCoord(2, 1), TileCoord(1, 2))
        val res = GridPathfinder.findPath(
            6, 6, TileCoord(1, 1), TileCoord(2, 2),
            allowDiagonal = true,
            canStep = { _, to, _ -> to !in blocked }
        )
        assertTrue(res.reachedGoal)
        assertTrue(res.path.size > 2, "must detour around blocked corner instead of jumping (1,1)->(2,2)")
        assertTrue(res.path.none { it in blocked })
    }

    @Test
    fun `budget exhaustion returns closest reached tile with reachedGoal false`() {
        val res = GridPathfinder.findPath(
            30, 30, TileCoord(0, 0), TileCoord(29, 29),
            maxNodes = 10,
            canStep = { _, _, _ -> true }
        )
        assertFalse(res.reachedGoal)
        assertTrue(res.expandedNodes <= 10)
        assertTrue(res.path.size > 1)
    }

    @Test
    fun `multi-source flow field respects walls and picks nearest goal`() {
        val blocked = setOf(TileCoord(2, 1), TileCoord(2, 2), TileCoord(2, 3))
        val field = GridPathfinder.buildFlowField(
            mapId = 1, width = 6, height = 5,
            goals = listOf(TileCoord(0, 2), TileCoord(5, 2)),
            canStepToGoal = { from, to, _ -> from !in blocked && to !in blocked }
        )
        assertEquals(0, field.distanceFrom(TileCoord(0, 2)))
        assertEquals(0, field.distanceFrom(TileCoord(5, 2)))
        assertEquals(Direction.LEFT, field.stepFrom(TileCoord(1, 2)))
        assertEquals(Direction.RIGHT, field.stepFrom(TileCoord(4, 2)))
        assertEquals(-1, field.distanceFrom(TileCoord(2, 2)))
    }

    @Test
    fun `opt-in NPC pathfinding routes monster around a wall to reach the player`() {
        val base = MorganaClassic.definition
        val def = base.copy(
            combat = base.combat.copy(npcs = NpcCombatDefinition(pathfinding = true, pathfindMaxNodes = 256, pathfindRepathTicks = 4))
        )
        val sim = WorldSimulation(SeededRandomSource(7L), game = CompiledGame.compile(def))
        val cells = MutableList(12 * 10) { MapCell() }
        // Vertical wall between x=3 (NPC) and x=7 (player), open at y=1 and y=7.
        for (y in 2..6) cells[y * 12 + 5] = MapCell(attribute = TileAttribute.Blocked)
        val map = MapDefinition(
            id = 1, name = "Maze", width = 12, height = 10, cells = cells,
            npcSpawns = listOf(MapNpcSpawnSlot(slotIndex = 0, npcId = 10, spawnX = 3, spawnY = 4, respawnTicks = 100))
        )
        sim.npcs[10] = NpcDefinition(
            id = 10, name = "Chaser", spriteId = 1, vitals = mapOf("hp" to 50),
            behavior = NpcBehavior.ATTACK_ON_SIGHT, aggroRangeTiles = 10, leashRangeTiles = 20,
            moveSpeedTicks = 4, attackDamage = 1
        )
        sim.registerMap(map)
        sim.spawnOrUpdatePlayer(
            CharacterState(
                id = "p1", accountId = "a", name = "Hero",
                position = WorldPosition.fromTile(1, 7, 4, Direction.LEFT)
            ).recalculateVitals(sim.game, sim.items, refill = true)
        )

        var reachedNearPlayer = false
        for (i in 0 until 80) {
            sim.stepTick()
            val npc = sim.mapNpcs[1]?.firstOrNull() ?: break
            val dist = npc.tileCoord.manhattanDistanceTo(TileCoord(7, 4))
            if (dist <= 1) {
                reachedNearPlayer = true
                break
            }
        }
        assertTrue(reachedNearPlayer, "NPC with pathfinding=true should detour around wall to reach the player")
        val field1 = sim.flowFieldFor(1, listOf(TileCoord(7, 4)))
        assertNotNull(field1)
        // Updating a tile invalidates the cached flow field version.
        val verBefore = sim.mapNavVersion[1] ?: 0L
        sim.setTileCell(1, 5, 1, MapCell(attribute = TileAttribute.Blocked))
        assertTrue((sim.mapNavVersion[1] ?: 0L) > verBefore)
    }
}
