package com.morgana.script.luak

import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class LuakAudioBindingsTest {
    @Test
    fun `play_sound, play_music, and play_ambient emit expected ScriptEffects`() {
        val sim = WorldSimulation(SeededRandomSource(77L), game = MorganaClassic.COMPILED)
        val runtime = LuakScriptRuntime()
        val view = sim.asScriptWorldView()

        val res = runtime.evalSnippet(
            """
            world.play_sound('p1', 'coin')
            world.play_music('p1', 'boss_theme', 800)
            world.play_ambient('p1', 'cyber_rain', 1500)
            """.trimIndent(),
            view
        )
        assertTrue(res.ok, res.error)
        assertTrue(res.effects.any { it.contains("PlaySound") && it.contains("coin") }, "Got ${res.effects}")
        assertTrue(res.effects.any { it.contains("PlayMusic") && it.contains("boss_theme") && it.contains("800") }, "Got ${res.effects}")
        assertTrue(res.effects.any { it.contains("PlayAmbient") && it.contains("cyber_rain") && it.contains("1500") }, "Got ${res.effects}")
    }
}
