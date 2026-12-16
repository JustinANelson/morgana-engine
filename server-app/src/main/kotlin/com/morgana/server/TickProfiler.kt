package com.morgana.server

import java.util.concurrent.ConcurrentHashMap

/**
 * Thread-safe rolling profiler for simulation tick phases, optional systems, and Lua script hooks.
 * Keeps up to [windowSize] recent microsecond samples per section so `/api/profile` can report
 * `count`, `avgUs`, `p95Us`, `maxUs`, and `lastUs` with bounded memory.
 */
class TickProfiler(private val windowSize: Int = 200) {

    data class SectionStats(
        val name: String,
        val count: Long,
        val avgUs: Double,
        val p95Us: Double,
        val maxUs: Double,
        val lastUs: Double
    )

    private class Ring(private val capacity: Int) {
        private val samples = LongArray(capacity)
        private var writeIdx = 0
        private var filled = 0
        var totalCount: Long = 0L
            private set
        var maxNs: Long = 0L
            private set
        var lastNs: Long = 0L
            private set

        @Synchronized
        fun record(durationNs: Long) {
            totalCount++
            lastNs = durationNs
            if (durationNs > maxNs) maxNs = durationNs
            samples[writeIdx] = durationNs
            writeIdx = (writeIdx + 1) % capacity
            if (filled < capacity) filled++
        }

        @Synchronized
        fun snapshot(name: String): SectionStats {
            if (filled == 0) return SectionStats(name, totalCount, 0.0, 0.0, 0.0, 0.0)
            val copy = LongArray(filled) { samples[it] }
            copy.sort()
            var sum = 0L
            for (v in copy) sum += v
            val avgUs = (sum.toDouble() / filled) / 1_000.0
            val p95Idx = ((filled - 1) * 95) / 100
            val p95Us = copy[p95Idx].toDouble() / 1_000.0
            return SectionStats(
                name = name,
                count = totalCount,
                avgUs = avgUs,
                p95Us = p95Us,
                maxUs = maxNs.toDouble() / 1_000.0,
                lastUs = lastNs.toDouble() / 1_000.0
            )
        }
    }

    private val sections = ConcurrentHashMap<String, Ring>()

    inline fun measure(section: String, block: () -> Unit) {
        val start = System.nanoTime()
        try {
            block()
        } finally {
            record(section, System.nanoTime() - start)
        }
    }

    fun record(section: String, durationNs: Long) {
        sections.computeIfAbsent(section) { Ring(windowSize) }.record(durationNs.coerceAtLeast(0L))
    }

    fun snapshot(): List<SectionStats> =
        sections.entries.map { (name, ring) -> ring.snapshot(name) }
            .sortedByDescending { it.avgUs }
}
