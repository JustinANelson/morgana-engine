package com.morgana.domain.sim

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapNpcSpawnSlot
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Test

/** Z-levels and bridges: ZGateway height switches, ZBlock per-layer blocking, and OptionalModule.Z_LEVELS toggle. */
class ZLevelsTest {
    private fun simWithBridge(modules: ModuleFlags = ModuleFlags()): WorldSimulation {
        val w = 10
        val h = 10
        val cells = MutableList(w * h) { MapCell() }
        // Ramp up onto bridge at (2, 2) -> zLevel 1 when moving RIGHT
        cells[2 * w + 2] = MapCell(attribute = TileAttribute.ZGateway(targetZ = 1, direction = Direction.RIGHT))
        // Bridge railing at (3, 2) blocks zLevel 0 (walking under/into bridge pier) but allows zLevel 1 (over bridge)
        cells[2 * w + 3] = MapCell(attribute = TileAttribute.ZBlock(zLevel = 0))
        // Underpass blocker at (4, 2) blocks zLevel 1 (bridge edge) while allowing zLevel 0
        cells[2 * w + 4] = MapCell(attribute = TileAttribute.ZBlock(zLevel = 1))
        // Ramp down at (2, 3) -> zLevel 0 (any direction)
        cells[3 * w + 2] = MapCell(attribute = TileAttribute.ZGateway(targetZ = 0))
        // Bridge deck at (5, 2) over an NPC standing below: solid at zLevel 0, a floor at zLevel 1
        cells[2 * w + 5] = MapCell(attribute = TileAttribute.ZBlock(zLevel = 0))

        val s = WorldSimulation(SeededRandomSource(1L), game = CompiledGame.compile(MorganaClassic.definition))
        s.modules = modules
        s.registerMap(
            MapDefinition(
                id = 1,
                name = "Bridge Map",
                width = w,
                height = h,
                cells = cells,
                npcSpawns = listOf(MapNpcSpawnSlot(slotIndex = 0, npcId = 1, spawnX = 5, spawnY = 2))
            )
        )
        s.spawnOrUpdatePlayer(
            CharacterState(
                id = "hero",
                accountId = "acc-1",
                name = "Hero",
                position = WorldPosition.fromTile(1, 1, 2, Direction.RIGHT)
            )
        )
        return s
    }

    @Test
    fun `ZGateway switches height layer and ZBlock filters per zLevel`() {
        val s = simWithBridge()
        // Step onto directional ZGateway (2,2) moving RIGHT -> zLevel becomes 1
        s.movePlayer("hero", Direction.RIGHT)
        assertEquals(2, s.players.getValue("hero").position.tileX)
        assertEquals(1, s.players.getValue("hero").position.zLevel)

        // Step onto (3,2) which has ZBlock(0): allowed at zLevel 1
        s.movePlayer("hero", Direction.RIGHT)
        assertEquals(3, s.players.getValue("hero").position.tileX)

        // Try stepping onto (4,2) which has ZBlock(1): blocked at zLevel 1
        s.movePlayer("hero", Direction.RIGHT)
        assertEquals(3, s.players.getValue("hero").position.tileX)

        // Walk to (2,3) ZGateway(0) to descend back to ground level
        s.movePlayer("hero", Direction.LEFT)
        s.movePlayer("hero", Direction.DOWN)
        assertEquals(0, s.players.getValue("hero").position.zLevel)

        // Now at (2,3) zLevel 0, try stepping onto (3,2) ZBlock(0) -> blocked
        s.movePlayer("hero", Direction.RIGHT)
        s.movePlayer("hero", Direction.UP)
        assertEquals(3, s.players.getValue("hero").position.tileY)
    }

    @Test
    fun `elevated player walks over ground-level NPCs without colliding`() {
        val s = simWithBridge()
        // Put player at (4, 2) on zLevel 1, NPC is spawned at (5, 2) on zLevel 0
        s.spawnOrUpdatePlayer(
            s.players.getValue("hero").copy(
                position = WorldPosition.fromTile(1, 4, 2, Direction.RIGHT, zLevel = 1)
            )
        )
        s.movePlayer("hero", Direction.RIGHT)
        assertEquals(5, s.players.getValue("hero").position.tileX)
        assertEquals(1, s.players.getValue("hero").position.zLevel)
    }

    @Test
    fun `stepping off the edge of a raised deck onto plain ground drops to ground level`() {
        val s = simWithBridge()
        s.spawnOrUpdatePlayer(
            s.players.getValue("hero").copy(position = WorldPosition.fromTile(1, 3, 2, Direction.DOWN, zLevel = 1))
        )
        // (3, 3) has no ramp and nothing under it at height 1: the hero lands on the ground there.
        s.movePlayer("hero", Direction.DOWN)
        assertEquals(3, s.players.getValue("hero").position.tileY)
        assertEquals(0, s.players.getValue("hero").position.zLevel)
    }

    @Test
    fun `a saved raised height with nothing under it is reset on login`() {
        val s = simWithBridge()
        s.spawnOrUpdatePlayer(
            CharacterState(
                id = "stuck",
                accountId = "acc-2",
                name = "Stuck",
                position = WorldPosition.fromTile(1, 7, 7, Direction.DOWN, zLevel = 1)
            )
        )
        assertEquals(0, s.players.getValue("stuck").position.zLevel)
        s.spawnOrUpdatePlayer(
            CharacterState(
                id = "deck",
                accountId = "acc-3",
                name = "Deck",
                position = WorldPosition.fromTile(1, 3, 2, Direction.DOWN, zLevel = 1)
            )
        )
        assertEquals(1, s.players.getValue("deck").position.zLevel)
    }

    @Test
    fun `ZLevels module off ignores ZGateway and ZBlock`() {
        val s = simWithBridge(ModuleFlags(disabled = setOf(OptionalModule.Z_LEVELS)))
        s.movePlayer("hero", Direction.RIGHT) // onto ZGateway(1)
        assertEquals(0, s.players.getValue("hero").position.zLevel)
        s.movePlayer("hero", Direction.RIGHT) // onto ZBlock(0) -> allowed when Z_LEVELS is off
        assertEquals(3, s.players.getValue("hero").position.tileX)
    }
}
