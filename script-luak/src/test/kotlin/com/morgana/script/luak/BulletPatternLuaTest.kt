package com.morgana.script.luak

import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.script.ScriptCapability
import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class BulletPatternLuaTest {

    @Test
    fun `world spawn_bullet_pattern emits SpawnBulletPattern with projectile capability`() {
        val sim = WorldSimulation(SeededRandomSource(7L), game = CompiledGame.compile(MorganaClassic.definition))
        val effects = mutableListOf<ScriptEffect>()
        val globals = LuakSandbox.createGlobals()
        globals.set("world", LuakSandbox.bindWorld(globals, sim.asScriptWorldView(), effects))
        globals.load(
            """
            world.spawn_bullet_pattern(1, {
                source_id = "boss-1",
                is_player = false,
                x = 10,
                y = 8,
                pattern = "spiral",
                count = 6,
                arms = 2,
                speed = 5,
                turn_rate_deg = 4,
                wave_amp = 2,
                wave_freq = 0.5,
                damage = 10,
                hit_radius_px = 14,
                pierce = true,
                scale_with_source = true
            })
            """.trimIndent(),
            "bullet_pattern_test"
        )!!.call()

        assertEquals(1, effects.size)
        val eff = effects.single() as ScriptEffect.SpawnBulletPattern
        assertEquals(1, eff.mapId)
        assertEquals("boss-1", eff.sourceEntityId)
        assertEquals(false, eff.isFromPlayer)
        assertEquals("spiral", eff.pattern)
        assertEquals(6, eff.count)
        assertEquals(2, eff.arms)
        assertEquals(5f, eff.speedPxPerTick)
        assertEquals(4f, eff.turnRateDegPerTick)
        assertEquals(2f, eff.waveAmp)
        assertEquals(0.5f, eff.waveFreqRad)
        assertEquals(10, eff.damage)
        assertEquals(14f, eff.hitRadiusPx)
        assertTrue(eff.pierce)
        assertTrue(eff.scaleWithSource)
        assertEquals(ScriptCapability.PROJECTILE, ScriptCapability.requiredCapability(eff))
    }
}
