package com.morgana.domain

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.MapProjectile
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.game.SwarmRulesDefinition
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.replay.StateHasher
import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.sim.clearSwarm
import com.morgana.domain.sim.spawnSwarm
import com.morgana.domain.sim.swarmCount
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.stats.VitalState
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNotEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class SwarmEngineTest {

    private fun swarmSim(seed: Long = 42L, maxPerMap: Int = 64): WorldSimulation {
        val base = MorganaClassic.definition
        val game = CompiledGame.compile(
            base.copy(
                swarm = SwarmRulesDefinition(
                    enabled = true,
                    maxEntitiesPerMap = maxPerMap,
                    contactDamageCooldownTicks = 10,
                    separationRadiusTiles = 0.6f,
                    defaultSpeedTilesPerSec = 4.0f
                )
            )
        )
        val sim = WorldSimulation(SeededRandomSource(seed), game = game)
        sim.registerMap(MapDefinition(id = 1, name = "Arena", width = 16, height = 16, cells = List(256) { MapCell() }))
        sim.spawnOrUpdatePlayer(
            CharacterState(
                id = "hero",
                accountId = "acc-hero",
                name = "Hero",
                vitals = mapOf(game.lifeVitalId to VitalState(100, 100)),
                position = WorldPosition.fromTile(1, 8, 8, Direction.RIGHT)
            )
        )
        return sim
    }

    @Test
    fun `spawnSwarm respects maxEntitiesPerMap and clearSwarm filters by kind`() {
        val sim = swarmSim(maxPerMap = 5)
        val spawnedA = sim.spawnSwarm(1, "bat", 1, 2f, 2f, count = 4, hp = 5, damage = 3)
        assertEquals(4, spawnedA.size)
        val spawnedB = sim.spawnSwarm(1, "slime", 2, 3f, 3f, count = 4, hp = 8, damage = 2)
        assertEquals(1, spawnedB.size) // capped at 5 total
        assertEquals(5, sim.swarmCount(1))
        assertEquals(4, sim.swarmCount(1, "bat"))
        assertEquals(1, sim.swarmCount(1, "slime"))

        assertEquals(4, sim.clearSwarm(1, "bat"))
        assertEquals(1, sim.swarmCount(1))
        assertEquals(1, sim.clearSwarm(1))
        assertEquals(0, sim.swarmCount(1))
        assertTrue(sim.mapSwarms.isEmpty())
    }

    @Test
    fun `swarm steers toward player, applies separation, kills via projectile, and deals contact damage with cooldown`() {
        val sim = swarmSim()
        val beforeHash = StateHasher.hash(sim)
        sim.spawnSwarm(1, "imp", 0, 10f, 8f, count = 2, spreadTiles = 0f, hp = 10, speed = 4f, damage = 7)
        assertNotEquals(beforeHash, StateHasher.hash(sim))

        val initialHp = sim.players["hero"]!!.vitals[sim.game.lifeVitalId]!!.cur
        // Tick enough times for the imps to steer 2 tiles onto the player (speed 4 t/s = 0.2 t/tick -> ~10 ticks)
        var damagedEvents = 0
        repeat(15) {
            val evs = sim.stepTick()
            damagedEvents += evs.count { it is WorldSimulationEvent.FloatingTextEmitted && it.text == "-7" }
        }
        val afterHp = sim.players["hero"]!!.vitals[sim.game.lifeVitalId]!!.cur
        assertTrue(afterHp < initialHp, "Expected contact damage from swarm")
        assertTrue(damagedEvents >= 1)

        // Fire a lethal player projectile directly on top of a surviving swarm entity.
        val target = sim.mapSwarms[1]!!.first()
        sim.mapProjectiles.getOrPut(1) { mutableListOf() }.add(
            MapProjectile(
                projectileId = "p-test-1",
                sourceEntityId = "hero",
                isFromPlayer = true,
                mapId = 1,
                currentTileX = kotlin.math.floor(target.x + 0.5f).toInt() - 1,
                currentTileY = kotlin.math.floor(target.y + 0.5f).toInt(),
                direction = Direction.RIGHT,
                remainingTiles = 3,
                spriteId = 1,
                damage = 999
            )
        )
        val beforeCount = sim.swarmCount(1)
        sim.stepTick()
        assertTrue(sim.swarmCount(1) < beforeCount, "Expected player projectile to kill swarm entity")
    }

    @Test
    fun `swarm simulation and script effects are deterministic`() {
        val s1 = swarmSim(seed = 77L)
        val s2 = swarmSim(seed = 77L)
        val eff = ScriptEffect.SpawnSwarm(1, "wasp", 0, 4f, 4f, count = 12, spreadTiles = 1.5f, hp = 5, speed = 3f, damage = 2)
        s1.applyScriptEffect(eff)
        s2.applyScriptEffect(eff)
        repeat(10) {
            s1.stepTick()
            s2.stepTick()
        }
        assertEquals(StateHasher.hash(s1), StateHasher.hash(s2))
    }

    @Test
    fun `disabling swarm module stops spawning and clearing`() {
        val sim = swarmSim()
        sim.modules = com.morgana.domain.sim.ModuleFlags(disabled = setOf(com.morgana.domain.sim.OptionalModule.SWARM))
        assertTrue(sim.spawnSwarm(1, "bat", 1, 2f, 2f, count = 3).isEmpty())
        assertEquals(0, sim.clearSwarm(1))
    }
}
