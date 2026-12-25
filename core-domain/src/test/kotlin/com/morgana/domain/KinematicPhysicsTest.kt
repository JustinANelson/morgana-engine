package com.morgana.domain

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.MapNpcInstance
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.GameDefinitionValidator
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.game.PhysicsDefinition
import com.morgana.domain.game.PhysicsMode
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.replay.StateHasher
import com.morgana.domain.sim.ModuleFlags
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.applyKinematicImpulse
import com.morgana.domain.sim.kinematicBodyOf
import com.morgana.domain.sim.requestKinematicJump
import com.morgana.domain.sim.setKinematicInput
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.stats.VitalState
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class KinematicPhysicsTest {

    private fun sideViewSim(physics: PhysicsDefinition = PhysicsDefinition(mode = PhysicsMode.SIDE_VIEW)): WorldSimulation {
        val game = CompiledGame.compile(MorganaClassic.definition.copy(physics = physics))
        val sim = WorldSimulation(SeededRandomSource(123L), game = game)
        var map = MapDefinition(id = 1, name = "Stage", width = 16, height = 12, cells = List(192) { MapCell() })
        for (x in 0 until 16) {
            map = map.withCell(x, 10, MapCell(attribute = TileAttribute.Blocked))
        }
        // One-way platform ledge at y = 7, x = 4..7
        for (x in 4..7) {
            map = map.withCell(x, 7, MapCell(attribute = TileAttribute.OneWayPlatform))
        }
        // Ladder column at x = 11, y = 5..9
        for (y in 5..9) {
            map = map.withCell(11, y, MapCell(attribute = TileAttribute.Ladder))
        }
        sim.registerMap(map)
        sim.spawnOrUpdatePlayer(
            CharacterState(
                id = "hero",
                accountId = "acc-hero",
                name = "Hero",
                vitals = mapOf(game.lifeVitalId to VitalState(100, 100)),
                position = WorldPosition.fromTile(1, 2, 6, Direction.RIGHT)
            )
        )
        return sim
    }

    private fun beltZSim(physics: PhysicsDefinition = PhysicsDefinition(mode = PhysicsMode.BELT_Z)): WorldSimulation {
        val game = CompiledGame.compile(MorganaClassic.definition.copy(physics = physics))
        val sim = WorldSimulation(SeededRandomSource(321L), game = game)
        sim.registerMap(MapDefinition(id = 1, name = "Street", width = 16, height = 12, cells = List(192) { MapCell() }))
        sim.spawnOrUpdatePlayer(
            CharacterState(
                id = "brawler",
                accountId = "acc-b",
                name = "Brawler",
                vitals = mapOf(game.lifeVitalId to VitalState(100, 100)),
                position = WorldPosition.fromTile(1, 4, 6, Direction.RIGHT)
            )
        )
        sim.mapNpcs[1] = mutableListOf(
            MapNpcInstance(
                instanceId = "thug-1",
                spawnSlotIndex = 0,
                npcId = 1,
                mapId = 1,
                tileX = 6,
                tileY = 6,
                homeX = 6,
                homeY = 6,
                vitals = mapOf(game.lifeVitalId to VitalState(50, 50))
            )
        )
        return sim
    }

    @Test
    fun `TOP_DOWN default keeps physics inert and preserves WorldPosition legacy toString`() {
        val base = MorganaClassic.definition
        assertTrue(GameDefinitionValidator.validate(base).isEmpty())
        val pos = WorldPosition.fromTile(1, 2, 3, Direction.DOWN)
        assertFalse(pos.toString().contains("altitudePx"))
        val lifted = pos.copy(altitudePx = 12.5f)
        assertTrue(lifted.toString().contains("altitudePx=12.5"))

        val bad = base.copy(physics = PhysicsDefinition(mode = PhysicsMode.SIDE_VIEW, gravityPxPerSec2 = -5f, coyoteTicks = 99, bouncePercent = 150))
        val issues = GameDefinitionValidator.validate(bad)
        assertTrue(issues.any { it.pointer == "/physics/gravityPxPerSec2" })
        assertTrue(issues.any { it.pointer == "/physics/coyoteTicks" })
        assertTrue(issues.any { it.pointer == "/physics/bouncePercent" })

        val sim = WorldSimulation(SeededRandomSource(1L), game = CompiledGame.compile(base))
        sim.registerMap(MapDefinition(id = 1, name = "Room", width = 8, height = 8))
        sim.stepTick()
        assertTrue(sim.physicsBodies.isEmpty())
    }

    @Test
    fun `SIDE_VIEW gravity lands on floor, supports horizontal run, double jump, one-way platform drop, and ladders`() {
        val sim = sideViewSim(PhysicsDefinition(mode = PhysicsMode.SIDE_VIEW, maxAirJumps = 1, coyoteTicks = 4, jumpBufferTicks = 4))
        // Fall onto floor at y = 10 -> feet stop at 320px -> pixelY = 288px.
        repeat(40) { sim.stepTick() }
        val landed = sim.players["hero"]!!
        assertEquals(288f, landed.position.pixelY, 0.5f)
        assertTrue(sim.kinematicBodyOf("hero")!!.grounded)

        // Run right onto x = 5..6 under platform (at y=7)
        repeat(15) {
            sim.setKinematicInput("hero", 1f, 0f)
            sim.stepTick()
        }
        val movedX = sim.players["hero"]!!.position.pixelX
        assertTrue(movedX > 100f, "expected hero to run right, got $movedX")

        // Jump + air jump (double jump)
        sim.requestKinematicJump("hero")
        sim.stepTick()
        val vyAfterFirstJump = sim.kinematicBodyOf("hero")!!.vy
        assertTrue(vyAfterFirstJump < -200f)
        repeat(5) { sim.stepTick() }
        val yMid = sim.players["hero"]!!.position.pixelY
        sim.requestKinematicJump("hero")
        sim.stepTick()
        assertEquals(1, sim.kinematicBodyOf("hero")!!.airJumpsUsed)
        assertTrue(sim.players["hero"]!!.position.pixelY < yMid)

        // Place directly above one-way platform at x=5, y=6 (feet at 224 = top of row 7)
        sim.players["hero"] = sim.players["hero"]!!.copy(position = WorldPosition.fromTile(1, 5, 6, Direction.RIGHT))
        sim.physicsBodies.remove("p:hero")
        repeat(5) { sim.stepTick() }
        assertTrue(sim.kinematicBodyOf("hero")!!.grounded, "should land on one-way platform")
        assertEquals(192f, sim.players["hero"]!!.position.pixelY, 0.5f)

        // Drop through one-way platform
        sim.requestKinematicJump("hero", dropThrough = true)
        repeat(25) { sim.stepTick() }
        assertTrue(sim.players["hero"]!!.position.pixelY > 250f, "should drop through one-way platform to solid floor")

        // Ladder climbing ignores gravity
        sim.players["hero"] = sim.players["hero"]!!.copy(position = WorldPosition.fromTile(1, 11, 8, Direction.UP))
        sim.physicsBodies.remove("p:hero")
        repeat(6) {
            sim.setKinematicInput("hero", 0f, -1f)
            sim.stepTick()
        }
        assertTrue(sim.kinematicBodyOf("hero")!!.onLadder)
        assertTrue(sim.players["hero"]!!.position.pixelY < 8 * 32f, "should climb upward on ladder")
    }

    @Test
    fun `BELT_Z jump arc, NPC juggle impulse, bounce restitution, determinism, and module-off guard`() {
        val simA = beltZSim(PhysicsDefinition(mode = PhysicsMode.BELT_Z, bouncePercent = 50))
        val simB = beltZSim(PhysicsDefinition(mode = PhysicsMode.BELT_Z, bouncePercent = 50))

        simA.requestKinematicJump("brawler")
        simB.requestKinematicJump("brawler")
        assertTrue(simA.applyKinematicImpulse("thug-1", 0f, 300f))
        assertTrue(simB.applyKinematicImpulse("thug-1", 0f, 300f))

        var peakPlayerAlt = 0f
        var sawBounce = false
        var prevNpcVy = 300f
        repeat(45) {
            simA.stepTick()
            simB.stepTick()
            peakPlayerAlt = maxOf(peakPlayerAlt, simA.players["brawler"]!!.position.altitudePx)
            val nBody = simA.kinematicBodyOf("thug-1")
            if (nBody != null && prevNpcVy < -60f && nBody.vy > 0f) sawBounce = true
            if (nBody != null) prevNpcVy = nBody.vy
        }
        assertTrue(peakPlayerAlt > 40f, "player should jump into the air in BELT_Z")
        assertTrue(sawBounce, "NPC should bounce upward with bouncePercent = 50")
        assertEquals(0f, simA.players["brawler"]!!.position.altitudePx, 0.01f)
        assertEquals(StateHasher.hash(simA), StateHasher.hash(simB))

        // Module disabled = inert
        val off = beltZSim()
        off.modules = ModuleFlags(disabled = setOf(OptionalModule.KINEMATIC_PHYSICS))
        assertFalse(off.applyKinematicImpulse("thug-1", 0f, 300f))
        off.requestKinematicJump("brawler")
        repeat(10) { off.stepTick() }
        assertEquals(0f, off.players["brawler"]!!.position.altitudePx)
    }
}
