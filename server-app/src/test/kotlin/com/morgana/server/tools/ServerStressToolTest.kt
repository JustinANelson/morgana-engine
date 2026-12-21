package com.morgana.server.tools

import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Path

class ServerStressToolTest {

    @Test
    fun `parseStressArgs reads flags and defaults`() {
        val opts = parseStressArgs(arrayOf("--counts", "10,20", "--ticks", "50", "--layout", "clumped", "--aoi", "--sqlite"))
        assertEquals(listOf(10, 20), opts.counts)
        assertEquals(50, opts.ticksPerStage)
        assertEquals(StressLayout.CLUMPED, opts.layout)
        assertTrue(opts.aoi)
        assertTrue(opts.sqlite)
    }

    @Test
    fun `runStressStage executes a small stage cleanly in temp dir`(@TempDir dir: Path) {
        val opts = StressOptions(counts = listOf(5), ticksPerStage = 20, layout = StressLayout.SPREAD, aoi = true)
        val result = runStressStage(5, opts, dir)
        assertEquals(5, result.players)
        assertTrue(result.avgMs >= 0.0)
        assertTrue(result.p95Ms >= 0.0)
        assertTrue(result.maxMs >= result.p95Ms)
        assertTrue(result.outboundPerTick > 0)
    }

    @Test
    fun `the wire and cap flags, real encoding and the capacity line`(@TempDir dir: Path) {
        val opts = parseStressArgs(arrayOf("--counts", "12", "--ticks", "20", "--wire", "cbor", "--cap", "8"))
        assertEquals(StressWire.CBOR, opts.wire)
        assertEquals(8, opts.maxVisiblePlayers)
        assertTrue(opts.aoi, "a cap turns area of interest on")
        val cbor = runStressStage(12, opts, dir.resolve("cbor"))
        val json = runStressStage(12, opts.copy(wire = StressWire.JSON), dir.resolve("json"))
        assertTrue(cbor.bytesPerPlayerSecond > 0 && json.bytesPerPlayerSecond > cbor.bytesPerPlayerSecond,
            "CBOR ${cbor.bytesPerPlayerSecond} B/s vs JSON ${json.bytesPerPlayerSecond} B/s per player")

        val line = stressCapacityLine(listOf(
            StressStageResult(500, 4.0, 9.0, 12.0, 0, 10),
            StressStageResult(1000, 12.0, 30.0, 40.0, 0, 10, bytesPerPlayerSecond = 2048),
            StressStageResult(2000, 30.0, 60.0, 90.0, 9, 10)
        ))
        assertEquals("Capacity: 1000 players at 20 TPS on one server, 2.0 KB/s sent per player", line)
        assertTrue(stressCapacityLine(listOf(StressStageResult(10, 60.0, 70.0, 80.0, 10, 1))).startsWith("Capacity: no stage"))
    }
}
