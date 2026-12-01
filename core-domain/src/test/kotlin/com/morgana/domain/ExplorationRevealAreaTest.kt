package com.morgana.domain

import com.morgana.domain.explore.Exploration
import com.morgana.domain.game.ExplorationDefinition
import com.morgana.domain.game.GameDefinitionValidator
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.game.RevealAreaDefinition
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertNotNull
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** A reveal area adds a whole town to a character's map the first time they stand in it. */
class ExplorationRevealAreaTest {
    @Test
    fun `revealing a rectangle shows every chunk it touches and nothing else`() {
        // A 40 x 40 map is 10 x 10 chunks; the rectangle (8,8) 8 x 8 touches chunks 2..3 on each axis.
        val revealed = Exploration.revealRect(null, 40, 40, 8, 8, 8, 8)!!
        assertEquals(4, Exploration.exploredChunks(revealed))
        assertTrue(Exploration.isTileExplored(revealed, 40, 8, 8))
        assertTrue(Exploration.isTileExplored(revealed, 40, 15, 15))
        assertFalse(Exploration.isTileExplored(revealed, 40, 7, 8), "the chunk to the left is outside the rectangle")
        assertFalse(Exploration.isTileExplored(revealed, 40, 16, 16))
    }

    @Test
    fun `a rectangle that is already seen adds nothing, and what was seen stays seen`() {
        val walked = Exploration.reveal(null, 40, 40, 30, 30)!!
        val withTown = Exploration.revealRect(walked, 40, 40, 0, 0, 12, 12)!!
        assertTrue(Exploration.isTileExplored(withTown, 40, 30, 30), "ground walked before is kept")
        assertNull(Exploration.revealRect(withTown, 40, 40, 0, 0, 12, 12), "nothing new, so nothing to save or send")
    }

    @Test
    fun `a rectangle that sticks out past the map is clipped`() {
        val revealed = Exploration.revealRect(null, 20, 20, 10, 10, 50, 50)!!
        // 20 x 20 is 5 x 5 chunks; from tile 10 the rectangle covers chunks 2..4 on each axis (clipped at the map edge): 9 chunks.
        assertEquals(9, Exploration.exploredChunks(revealed))
        assertTrue(Exploration.isTileExplored(revealed, 20, 19, 19))
        assertNull(Exploration.revealRect(null, 20, 20, 0, 0, 0, 5), "an empty rectangle reveals nothing")
    }

    @Test
    fun `an area contains only its own tiles on its own map`() {
        val area = RevealAreaDefinition("Town", mapId = 3, x = 10, y = 20, width = 5, height = 4)
        assertTrue(area.contains(3, 10, 20))
        assertTrue(area.contains(3, 14, 23))
        assertFalse(area.contains(3, 15, 20))
        assertFalse(area.contains(3, 10, 24))
        assertFalse(area.contains(4, 12, 21), "another map")
    }

    @Test
    fun `the validator rejects blank names, bad rectangles and duplicate names`() {
        fun errors(vararg areas: RevealAreaDefinition) =
            GameDefinitionValidator.validate(MorganaClassic.definition.copy(exploration = ExplorationDefinition(areas.toList()))).filter { it.pointer.startsWith("/exploration") }

        assertTrue(errors(RevealAreaDefinition("Town", 1, 0, 0, 10, 10)).isEmpty())
        assertNotNull(errors(RevealAreaDefinition(" ", 1, 0, 0, 10, 10)).firstOrNull { it.pointer.endsWith("/name") })
        assertNotNull(errors(RevealAreaDefinition("T", 0, 0, 0, 10, 10)).firstOrNull { it.pointer.endsWith("/mapId") })
        assertNotNull(errors(RevealAreaDefinition("T", 1, -1, 0, 10, 10)).firstOrNull { it.pointer.endsWith("/x") })
        assertNotNull(errors(RevealAreaDefinition("T", 1, 0, 0, 0, 10)).firstOrNull { it.pointer.endsWith("/width") })
        assertNotNull(errors(RevealAreaDefinition("T", 1, 0, 0, 5, 5), RevealAreaDefinition("T", 2, 0, 0, 5, 5)).firstOrNull { it.pointer == "/exploration/revealAreas" })
    }
}
