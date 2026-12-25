package com.morgana.domain

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.MapProjectile
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.sim.MAX_MAP_PROJECTILES
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.sim.advanceFreeProjectileKinematics
import com.morgana.domain.sim.spawnBulletPattern
import com.morgana.domain.sim.tickProjectiles
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import kotlin.math.PI
import kotlin.math.abs
import kotlin.math.hypot

class BulletPatternTest {

    private fun newSim(): WorldSimulation {
        val sim = WorldSimulation(SeededRandomSource(42L), game = CompiledGame.compile(MorganaClassic.definition))
        sim.registerMap(MapDefinition(id = 1, name = "Arena", width = 32, height = 32, tileSize = 32))
        return sim
    }

    @Test
    fun `MapProjectile toString omits default motion fields for replay stability`() {
        val base = MapProjectile(
            projectileId = "proj-1",
            sourceEntityId = "p1",
            isFromPlayer = true,
            mapId = 1,
            currentTileX = 2,
            currentTileY = 3,
            direction = Direction.RIGHT,
            remainingTiles = 6,
            spriteId = 1,
            damage = 10
        )
        val expected = "MapProjectile(projectileId=proj-1, sourceEntityId=p1, isFromPlayer=true, mapId=1, " +
            "currentTileX=2, currentTileY=3, direction=RIGHT, remainingTiles=6, spriteId=1, damage=10, " +
            "spellId=0, weaponType=, ticksPerTile=1, nextStepTick=0, pierce=false, hitEntityIds=[], " +
            "free=false, px=0.0, py=0.0, vx=0.0, vy=0.0, remainingPixels=0.0, crit=false, actionSkillId=0)"
        assertEquals(expected, base.toString())

        val curved = base.copy(accel = 0.5f, turnRateRad = 0.1f, homingTargetId = "p2")
        val curvedStr = curved.toString()
        assertTrue(curvedStr.contains("accel=0.5"))
        assertTrue(curvedStr.contains("turnRateRad=0.1"))
        assertTrue(curvedStr.contains("homingTargetId=p2"))
        assertFalse(curvedStr.contains("waveAmp="))
    }

    @Test
    fun `advanceFreeProjectileKinematics handles linear, accel, turn, wave, and homing`() {
        val linear = MapProjectile(
            projectileId = "p", sourceEntityId = "e", isFromPlayer = false, mapId = 1,
            currentTileX = 0, currentTileY = 0, direction = Direction.RIGHT, remainingTiles = 5,
            spriteId = 1, damage = 1, free = true, px = 10f, py = 20f, vx = 4f, vy = 0f, remainingPixels = 100f
        )
        val linStep = advanceFreeProjectileKinematics(linear, null)
        assertEquals(14f, linStep.nx, 0.001f)
        assertEquals(20f, linStep.ny, 0.001f)
        assertEquals(0, linStep.nextAgeTicks)

        val accel = linear.copy(accel = 1.5f)
        val accStep = advanceFreeProjectileKinematics(accel, null)
        assertEquals(5.5f, hypot(accStep.nvx, accStep.nvy), 0.001f)
        assertEquals(1, accStep.nextAgeTicks)

        val turning = linear.copy(turnRateRad = (PI / 2.0).toFloat())
        val turnStep = advanceFreeProjectileKinematics(turning, null)
        assertEquals(0f, turnStep.nvx, 0.01f)
        assertEquals(4f, turnStep.nvy, 0.01f)

        val wave = linear.copy(waveAmp = 3f, waveFreq = 0.5f)
        val waveStep = advanceFreeProjectileKinematics(wave, null)
        assertTrue(abs(waveStep.ny - 20f) > 1.0f)

        val homing = linear.copy(homingTargetId = "target", homingTurnRad = 0.3f)
        val homeStep = advanceFreeProjectileKinematics(homing, 100f to 120f)
        assertTrue(homeStep.nvy > 0.5f, "homing projectile should steer downward toward target")
    }

    @Test
    fun `enemy free-flight projectile hits alive player with custom hitRadiusPx and pierce`() {
        val sim = newSim()
        val p1 = CharacterState(
            id = "p1", accountId = "a1", name = "Hero",
            position = WorldPosition.fromTile(1, 10, 10)
        ).recalculateVitals(sim.game, sim.items, refill = true)
        sim.spawnOrUpdatePlayer(p1)
        val startHp = sim.players.getValue("p1").vitals.getValue(sim.game.lifeVitalId).cur

        val events = mutableListOf<WorldSimulationEvent>()
        val proj = MapProjectile(
            projectileId = "b1", sourceEntityId = "boss", isFromPlayer = false, mapId = 1,
            currentTileX = 9, currentTileY = 10, direction = Direction.RIGHT, remainingTiles = 10,
            spriteId = 1, damage = 12, free = true,
            px = 9 * 32f + 16f, py = 10 * 32f + 16f, vx = 16f, vy = 0f, remainingPixels = 200f,
            pierce = true, hitRadiusPx = 28f
        )
        sim.mapProjectiles.getOrPut(1) { mutableListOf() }.add(proj)
        sim.tickProjectiles(events)
        val afterFirst = sim.players.getValue("p1").vitals.getValue(sim.game.lifeVitalId).cur
        assertTrue(afterFirst < startHp, "enemy free-flight bullet should damage player")
        assertTrue(sim.mapProjectiles.getValue(1).isNotEmpty(), "piercing bullet should stay alive")

        sim.tickProjectiles(events)
        val afterSecond = sim.players.getValue("p1").vitals.getValue(sim.game.lifeVitalId).cur
        assertEquals(afterFirst, afterSecond, "piercing bullet must hit each player at most once")
    }

    @Test
    fun `spawnBulletPattern emits all pattern shapes and enforces per-map cap`() {
        val sim = newSim()
        sim.spawnOrUpdatePlayer(
            CharacterState(id = "p1", accountId = "a1", name = "Target", position = WorldPosition.fromTile(1, 15, 10))
                .recalculateVitals(sim.game, sim.items, refill = true)
        )
        val out = mutableListOf<WorldSimulationEvent>()

        sim.spawnBulletPattern(ScriptEffect.SpawnBulletPattern(mapId = 1, tileX = 10, tileY = 10, pattern = "radial", count = 8, speedPxPerTick = 4f), out)
        assertEquals(8, sim.mapProjectiles.getValue(1).size)

        sim.mapProjectiles.getValue(1).clear()
        sim.spawnBulletPattern(ScriptEffect.SpawnBulletPattern(mapId = 1, tileX = 10, tileY = 10, pattern = "spread", count = 5, angleDeg = 0f, spreadDeg = 60f, speedPxPerTick = 4f), out)
        assertEquals(5, sim.mapProjectiles.getValue(1).size)

        sim.mapProjectiles.getValue(1).clear()
        sim.spawnBulletPattern(ScriptEffect.SpawnBulletPattern(mapId = 1, tileX = 10, tileY = 10, pattern = "spiral", count = 6, arms = 2, spiralStepDeg = 20f, speedPxPerTick = 3f, speedStep = 0.5f), out)
        val spiral = sim.mapProjectiles.getValue(1)
        assertEquals(6, spiral.size)
        assertTrue(hypot(spiral[2].vx, spiral[2].vy) > hypot(spiral[0].vx, spiral[0].vy))

        sim.mapProjectiles.getValue(1).clear()
        sim.spawnBulletPattern(ScriptEffect.SpawnBulletPattern(mapId = 1, tileX = 10, tileY = 10, pattern = "aimed", count = 1, speedPxPerTick = 5f, isFromPlayer = false), out)
        val aimed = sim.mapProjectiles.getValue(1).single()
        assertTrue(aimed.vx > 4.5f && abs(aimed.vy) < 0.5f, "auto-aimed enemy bullet should aim right at player")

        sim.mapProjectiles.getValue(1).clear()
        sim.spawnBulletPattern(ScriptEffect.SpawnBulletPattern(mapId = 1, tileX = 10, tileY = 10, pattern = "line", count = 4, speedPxPerTick = 2f, speedStep = 1f), out)
        assertEquals(4, sim.mapProjectiles.getValue(1).size)

        repeat(12) {
            sim.spawnBulletPattern(ScriptEffect.SpawnBulletPattern(mapId = 1, tileX = 10, tileY = 10, pattern = "radial", count = 64), out)
        }
        assertEquals(MAX_MAP_PROJECTILES, sim.mapProjectiles.getValue(1).size)
    }
}
