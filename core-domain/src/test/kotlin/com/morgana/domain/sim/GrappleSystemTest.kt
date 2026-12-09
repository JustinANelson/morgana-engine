package com.morgana.domain.sim

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** Grapple / hookshot traversal: pulling across blocked gaps to GrappleAnchor tiles and OptionalModule.GRAPPLE. */
class GrappleSystemTest {
    private fun simWithGap(modules: ModuleFlags = ModuleFlags()): WorldSimulation {
        val w = 12
        val h = 8
        val cells = MutableList(w * h) { MapCell() }
        // Row 2: player at (1, 2) facing RIGHT, blocked chasm at (2, 2) and (3, 2), walkable GrappleAnchor at (4, 2)
        cells[2 * w + 2] = MapCell(attribute = TileAttribute.Blocked)
        cells[2 * w + 3] = MapCell(attribute = TileAttribute.Blocked)
        cells[2 * w + 4] = MapCell(attribute = TileAttribute.GrappleAnchor)

        // Row 4: player at (1, 4) facing RIGHT, open space (2, 4), (3, 4), blocked post with GrappleAnchor at (4, 4)
        cells[4 * w + 4] = MapCell(
            attribute = TileAttribute.Blocked,
            extraAttributes = listOf(TileAttribute.GrappleAnchor)
        )

        val s = WorldSimulation(SeededRandomSource(1L), game = CompiledGame.compile(MorganaClassic.definition))
        s.modules = modules
        s.registerMap(MapDefinition(id = 1, name = "Chasm", width = w, height = h, cells = cells))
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
    fun `grapple pulls player across blocked gap onto walkable GrappleAnchor and emits tether`() {
        val s = simWithGap()
        val events = s.executeAdminSlashCommand("hero", "/grapple")
        assertEquals(4, s.players.getValue("hero").position.tileX)
        assertEquals(2, s.players.getValue("hero").position.tileY)
        assertTrue(events.any { it is WorldSimulationEvent.SkillEffect && it.effect == "TETHER" })
        assertTrue(events.any { it is WorldSimulationEvent.PlayerMoved })
    }

    @Test
    fun `grapple stops on the tile in front of a blocked GrappleAnchor post`() {
        val s = simWithGap()
        s.spawnOrUpdatePlayer(
            s.players.getValue("hero").copy(position = WorldPosition.fromTile(1, 1, 4, Direction.RIGHT))
        )
        s.executeAdminSlashCommand("hero", "/grapple")
        assertEquals(3, s.players.getValue("hero").position.tileX)
        assertEquals(4, s.players.getValue("hero").position.tileY)
    }

    @Test
    fun `grapple with no anchor in range leaves player in place with warning`() {
        val s = simWithGap()
        s.spawnOrUpdatePlayer(
            s.players.getValue("hero").copy(position = WorldPosition.fromTile(1, 1, 6, Direction.RIGHT))
        )
        val events = s.executeAdminSlashCommand("hero", "/grapple")
        assertEquals(1, s.players.getValue("hero").position.tileX)
        assertTrue(events.filterIsInstance<WorldSimulationEvent.ChatEmitted>().any { it.message.contains("No grapple anchor") })
    }

    @Test
    fun `grapple module off prevents grappling`() {
        val s = simWithGap(ModuleFlags(disabled = setOf(OptionalModule.GRAPPLE)))
        s.executeAdminSlashCommand("hero", "/grapple")
        assertEquals(1, s.players.getValue("hero").position.tileX)
    }
}
