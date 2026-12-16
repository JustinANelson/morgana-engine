package com.morgana.domain.replay

import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class ReplayDiffTest {

    private fun newSim(seed: Long = 123L): WorldSimulation =
        WorldSimulation(rng = SeededRandomSource(seed), game = MorganaClassic.COMPILED)

    @Test
    fun `identical runs produce ok report with no field diffs`() {
        val sim = newSim()
        val recorder = InputRecorder(sim, seed = 123L, checkpointEveryTicks = 2)
        repeat(4) { recorder.apply(SimInput.Tick(50)) }
        val log = recorder.finish()

        val report = ReplayDiff.compare(newSim(), newSim(), log)
        assertTrue(report.ok)
        assertTrue(report.contentMatches)
        assertEquals(null, report.firstDivergentTick)
        assertTrue(report.fieldDiffs.isEmpty())

        val verified = ReplayDiff.verifyAgainstCheckpoints({ newSim() }, log)
        assertTrue(verified.ok)
    }

    @Test
    fun `compare detects exact divergent tick and field`() {
        val sim = newSim()
        val recorder = InputRecorder(sim, seed = 123L, checkpointEveryTicks = 1)
        recorder.apply(SimInput.Tick(50))
        recorder.apply(SimInput.WallClock(1_000L))
        recorder.apply(SimInput.Tick(50))
        val log = recorder.finish()

        val simA = newSim(seed = 123L)
        val simB = newSim(seed = 123L)
        simB.worldVariables["score"] = 42
        val report = ReplayDiff.compare(simA, simB, log)

        assertFalse(report.ok)
        assertEquals(1L, report.firstDivergentTick)
        assertTrue(report.fieldDiffs.any { it.section == "worldVariables" })
    }

    @Test
    fun `compareLogs pinpoints first divergent input between two logs`() {
        val recA = InputRecorder(newSim(), seed = 123L)
        recA.apply(SimInput.Tick(50))
        recA.apply(SimInput.WallClock(1_000L))
        val logA = recA.finish()

        val recB = InputRecorder(newSim(), seed = 123L)
        recB.apply(SimInput.Tick(50))
        recB.apply(SimInput.WallClock(2_000L))
        val logB = recB.finish()

        val report = ReplayDiff.compareLogs(logA, logB) { newSim() }
        assertFalse(report.ok)
        assertEquals(1L, report.firstDivergentTick)
        assertTrue(report.fieldDiffs.any { it.section == "wallClock" })
    }
}
