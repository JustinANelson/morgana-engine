package com.morgana.script.luak

import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class LuakEvalSnippetTest {
    @Test
    fun `evalSnippet runs isolated dry-run snippets, collects effects, and enforces budget`() {
        val sim = WorldSimulation(SeededRandomSource(123L), game = MorganaClassic.COMPILED)
        val runtime = LuakScriptRuntime()
        val view = sim.asScriptWorldView()

        val okRes = runtime.evalSnippet("world.set_flag('test_flag', true); return 2 + 3", view)
        assertTrue(okRes.ok, okRes.error)
        assertEquals("5", okRes.returnValue)
        assertTrue(okRes.instructionsUsed > 0)
        assertTrue(okRes.effects.any { it.contains("test_flag") }, "Expected effect containing test_flag, got ${okRes.effects}")
        // Dry-run must never mutate the live simulation
        assertFalse(sim.worldSwitches.containsKey("test_flag"))

        val loopRes = runtime.evalSnippet("while true do end", view, maxInstructions = 500)
        assertFalse(loopRes.ok)
        assertTrue(loopRes.error.isNotBlank())

        val badSyntax = runtime.evalSnippet("if then end", view)
        assertFalse(badSyntax.ok)
        assertTrue(badSyntax.error.isNotBlank())
    }
}
