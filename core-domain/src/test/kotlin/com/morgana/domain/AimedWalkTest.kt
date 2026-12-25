package com.morgana.domain

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.stepDirection
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.MovementMode
import com.morgana.domain.spatial.WorldPosition
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** A twin-stick character walks one way while it faces (aims) another. */
class AimedWalkTest {
    @Test
    fun walkingLeftWhileFacingRightMovesLeftAndKeepsTheFacing() {
        val s = WorldSimulation(SeededRandomSource(3L), game = CompiledGame.compile(MorganaClassic.definition))
        s.registerMap(MapDefinition(id = 1, name = "Field", width = 20, height = 20))
        s.spawnOrUpdatePlayer(CharacterState(id = "p", accountId = "a", name = "P", position = WorldPosition.fromTile(1, 10, 10, Direction.DOWN)))
        s.stepTick()
        val before = s.players.getValue("p").position.pixelX
        s.stepTick()
        s.movePlayer("p", Direction.RIGHT, MovementMode.SUB_TILE, deltaPixelsX = -6f)
        val after = s.players.getValue("p").position
        assertTrue(after.pixelX < before)
        assertEquals(Direction.RIGHT, after.direction)
    }

    @Test
    fun theStepDirectionComesFromTheWalk() {
        assertEquals(Direction.LEFT, stepDirection(-6f, 0.5f))
        assertEquals(Direction.UP_RIGHT, stepDirection(4f, -4f))
        assertNull(stepDirection(0f, 0f))
    }
}
