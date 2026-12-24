package com.morgana.domain

import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.ExplorationDefinition
import com.morgana.domain.game.GameDefinitionValidator
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.game.NpcCombatDefinition
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapNpcSpawnSlot
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.GridVisibility
import com.morgana.domain.spatial.TileCoord
import com.morgana.domain.spatial.WorldPosition
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class GridVisibilityTest {
    @Test
    fun `raycast hits wall and records last open tile, and misses when clear`() {
        val opaque: (Int, Int) -> Boolean = { x, y -> x == 5 && y in 2..6 }
        val hit = GridVisibility.raycast(10, 10, 2, 4, 8, 4, isOpaque = opaque)
        assertTrue(hit.hit)
        assertEquals(5, hit.tileX)
        assertEquals(4, hit.tileY)
        assertEquals(4, hit.lastOpenX)
        assertEquals(4, hit.lastOpenY)

        val clear = GridVisibility.raycast(10, 10, 2, 1, 8, 1, isOpaque = opaque)
        assertFalse(clear.hit)
        assertEquals(8, clear.tileX)
        assertEquals(1, clear.tileY)
    }

    @Test
    fun `hasLineOfSight is symmetric across walls and open space`() {
        val opaque: (Int, Int) -> Boolean = { x, y -> x == 4 && y == 3 }
        for (y1 in 0 until 8) {
            for (x1 in 0 until 8) {
                assertEquals(
                    GridVisibility.hasLineOfSight(8, 8, 1, 2, x1, y1, opaque),
                    GridVisibility.hasLineOfSight(8, 8, x1, y1, 1, 2, opaque)
                )
            }
        }
        assertFalse(GridVisibility.hasLineOfSight(8, 8, 2, 3, 6, 3, opaque))
        assertTrue(GridVisibility.hasLineOfSight(8, 8, 2, 2, 6, 2, opaque))
    }

    @Test
    fun `shadowcasting marks wall visible while hiding tiles behind it and cone clips directionally`() {
        val wall: (Int, Int) -> Boolean = { x, y -> x == 5 && y in 2..6 }
        val fov = GridVisibility.computeFov(10, 10, 3, 4, 6, wall)
        assertTrue(fov[4 * 10 + 3], "origin visible")
        assertTrue(fov[4 * 10 + 5], "struck wall visible")
        assertFalse(fov[4 * 10 + 7], "tile behind wall hidden")

        val cone = GridVisibility.visibleTiles(10, 10, 3, 4, 4, { _, _ -> false }, facing = Direction.RIGHT, coneHalfAngleDeg = 45)
        assertTrue(TileCoord(5, 4) in cone)
        assertFalse(TileCoord(1, 4) in cone)
        assertTrue(TileCoord(3, 4) in cone)
    }

    @Test
    fun `exploration visionRadiusTiles validates bounds`() {
        val base = MorganaClassic.definition
        val bad = base.copy(exploration = ExplorationDefinition(lineOfSightFog = true, visionRadiusTiles = 99))
        assertTrue(GameDefinitionValidator.validate(bad).any { it.pointer == "/exploration/visionRadiusTiles" })
        val ok = base.copy(exploration = ExplorationDefinition(lineOfSightFog = true, visionRadiusTiles = 10))
        assertTrue(GameDefinitionValidator.validate(ok).none { it.pointer == "/exploration/visionRadiusTiles" })
    }

    @Test
    fun `opt-in requireLineOfSightAggro blocks aggro through walls and allows clear sightline`() {
        val base = MorganaClassic.definition
        val def = base.copy(combat = base.combat.copy(npcs = NpcCombatDefinition(requireLineOfSightAggro = true)))
        val sim = WorldSimulation(SeededRandomSource(3L), game = CompiledGame.compile(def))
        val cells = MutableList(10 * 8) { MapCell() }
        for (y in 0 until 8) cells[y * 10 + 4] = MapCell(attribute = TileAttribute.Blocked)
        sim.npcs[7] = NpcDefinition(
            id = 7, name = "Watcher", spriteId = 1, vitals = mapOf("hp" to 40),
            behavior = NpcBehavior.ATTACK_ON_SIGHT, aggroRangeTiles = 8, leashRangeTiles = 12,
            moveSpeedTicks = 0, attackDamage = 1
        )
        sim.registerMap(
            MapDefinition(
                id = 1, name = "Vault", width = 10, height = 8, cells = cells,
                npcSpawns = listOf(MapNpcSpawnSlot(slotIndex = 0, npcId = 7, spawnX = 2, spawnY = 4, respawnTicks = 100))
            )
        )
        sim.spawnOrUpdatePlayer(
            CharacterState(id = "p1", accountId = "a", name = "Ash", position = WorldPosition.fromTile(1, 6, 4, Direction.LEFT))
                .recalculateVitals(sim.game, sim.items, refill = true)
        )
        repeat(3) { sim.stepTick() }
        assertEquals(null, sim.mapNpcs[1]!!.single().targetEntityId, "cannot aggro through solid wall")

        // Open a doorway in the wall at (4, 4).
        sim.setTileCell(1, 4, 4, MapCell())
        repeat(2) { sim.stepTick() }
        assertEquals("p1", sim.mapNpcs[1]!!.single().targetEntityId, "aggros once line of sight is open")
    }
}
