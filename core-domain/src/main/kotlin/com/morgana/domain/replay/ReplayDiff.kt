package com.morgana.domain.replay

import com.morgana.domain.sim.WorldSimulation

/**
 * Field-level diff for a single section of [StateHasher.canonicalState] (e.g. `players`, `npcs`, `rng`).
 */
data class ReplayFieldDiff(
    val section: String,
    val expected: String,
    val actual: String
)

/**
 * Report of comparing two simulation runs or verifying a [ReplayLog] against its checkpoints.
 */
data class ReplayDiffReport(
    val ok: Boolean,
    val contentMatches: Boolean,
    val firstDivergentTick: Long?,
    val inputAtDivergence: String?,
    val expectedHash: String?,
    val actualHash: String?,
    val fieldDiffs: List<ReplayFieldDiff>
)

/**
 * Pinpoints the exact tick, input, and canonical state sections where two deterministic runs or
 * replay logs first diverge.
 */
object ReplayDiff {

    private fun seedSimulation(sim: WorldSimulation, log: ReplayLog) {
        sim.worldEpochTicks = log.startingEpochTicks
        sim.worldSwitches.putAll(log.startingWorldSwitches)
        sim.worldVariables.putAll(log.startingWorldVariables)
        sim.worldStringVariables.putAll(log.startingWorldStringVariables)
        sim.scheduleCursorMillis = log.startingScheduleCursorMillis
        sim.scheduleLastFired.putAll(log.startingScheduleLastFired)
        sim.scheduleOneShots.putAll(log.startingScheduleOneShots)
        sim.loadWorldObjects(log.startingWorldObjects)
    }

    /** Line-by-line diff of two [StateHasher.canonicalState] strings. */
    fun diffCanonicalStates(expectedCanonical: String, actualCanonical: String): List<ReplayFieldDiff> {
        val left = parseSections(expectedCanonical)
        val right = parseSections(actualCanonical)
        val keys = (left.keys + right.keys).toCollection(LinkedHashSet())
        val diffs = mutableListOf<ReplayFieldDiff>()
        for (k in keys) {
            val l = left[k] ?: "<missing>"
            val r = right[k] ?: "<missing>"
            if (l != r) diffs += ReplayFieldDiff(k, l, r)
        }
        return diffs
    }

    private fun parseSections(canonical: String): Map<String, String> {
        val out = linkedMapOf<String, String>()
        for (line in canonical.lines()) {
            if (line.isBlank()) continue
            val eq = line.indexOf('=')
            if (eq <= 0) continue
            out[line.substring(0, eq)] = line.substring(eq + 1)
        }
        return out
    }

    /**
     * Replays [log] simultaneously on [simA] and [simB], returning the first tick where their
     * [StateHasher.hash] values diverge along with a section-by-section diff.
     */
    fun compare(simA: WorldSimulation, simB: WorldSimulation, log: ReplayLog): ReplayDiffReport {
        require(log.formatVersion == ReplayLog.FORMAT_VERSION) { "Unsupported replay format ${log.formatVersion}" }
        seedSimulation(simA, log)
        seedSimulation(simB, log)
        val contentMatches = StateHasher.contentFingerprint(simA) == StateHasher.contentFingerprint(simB)
        for (input in log.inputs) {
            input.applyTo(simA)
            input.applyTo(simB)
            val hA = StateHasher.hash(simA)
            val hB = StateHasher.hash(simB)
            if (hA != hB) {
                val diffs = diffCanonicalStates(StateHasher.canonicalState(simA), StateHasher.canonicalState(simB))
                return ReplayDiffReport(
                    ok = false,
                    contentMatches = contentMatches,
                    firstDivergentTick = simA.currentTick,
                    inputAtDivergence = input.toString(),
                    expectedHash = hA,
                    actualHash = hB,
                    fieldDiffs = diffs
                )
            }
        }
        return ReplayDiffReport(
            ok = contentMatches,
            contentMatches = contentMatches,
            firstDivergentTick = null,
            inputAtDivergence = null,
            expectedHash = StateHasher.hash(simA),
            actualHash = StateHasher.hash(simB),
            fieldDiffs = emptyList()
        )
    }

    /**
     * Replays [logA] and [logB] on fresh simulations from [simFactory], pinpointing the first tick
     * where their states diverge (or where their inputs differ).
     */
    fun compareLogs(logA: ReplayLog, logB: ReplayLog, simFactory: () -> WorldSimulation): ReplayDiffReport {
        val simA = simFactory()
        val simB = simFactory()
        seedSimulation(simA, logA)
        seedSimulation(simB, logB)
        val contentMatches = logA.contentFingerprint == logB.contentFingerprint
        val steps = maxOf(logA.inputs.size, logB.inputs.size)
        for (i in 0 until steps) {
            val inA = logA.inputs.getOrNull(i)
            val inB = logB.inputs.getOrNull(i)
            if (inA != null) inA.applyTo(simA)
            if (inB != null) inB.applyTo(simB)
            val hA = StateHasher.hash(simA)
            val hB = StateHasher.hash(simB)
            if (hA != hB || inA != inB) {
                val diffs = diffCanonicalStates(StateHasher.canonicalState(simA), StateHasher.canonicalState(simB))
                return ReplayDiffReport(
                    ok = false,
                    contentMatches = contentMatches,
                    firstDivergentTick = simA.currentTick,
                    inputAtDivergence = "A=${inA ?: "<eof>"} | B=${inB ?: "<eof>"}",
                    expectedHash = hA,
                    actualHash = hB,
                    fieldDiffs = diffs
                )
            }
        }
        return ReplayDiffReport(
            ok = contentMatches && logA.finalHash == logB.finalHash,
            contentMatches = contentMatches,
            firstDivergentTick = null,
            inputAtDivergence = null,
            expectedHash = logA.finalHash,
            actualHash = logB.finalHash,
            fieldDiffs = emptyList()
        )
    }

    /**
     * Replays [log] against a fresh [WorldSimulation] and verifies every checkpoint and final hash.
     * On divergence, captures the canonical state at the divergent tick.
     */
    fun verifyAgainstCheckpoints(simFactory: () -> WorldSimulation, log: ReplayLog): ReplayDiffReport {
        val sim = simFactory()
        seedSimulation(sim, log)
        val contentMatches = log.contentFingerprint.isEmpty() || log.contentFingerprint == StateHasher.contentFingerprint(sim)
        val expected = log.checkpoints.associateBy { it.tick }
        var lastInput: SimInput? = null
        for (input in log.inputs) {
            lastInput = input
            input.applyTo(sim)
            if (input is SimInput.Tick) {
                val cp = expected[sim.currentTick]
                if (cp != null) {
                    val actual = StateHasher.hash(sim)
                    if (actual != cp.hash) {
                        val snapshot = parseSections(StateHasher.canonicalState(sim)).entries
                            .map { (k, v) -> ReplayFieldDiff(k, "<checkpoint:${cp.hash}>", v) }
                        return ReplayDiffReport(
                            ok = false,
                            contentMatches = contentMatches,
                            firstDivergentTick = sim.currentTick,
                            inputAtDivergence = input.toString(),
                            expectedHash = cp.hash,
                            actualHash = actual,
                            fieldDiffs = snapshot
                        )
                    }
                }
            }
        }
        val finalHash = StateHasher.hash(sim)
        if (sim.currentTick != log.finalTick || finalHash != log.finalHash) {
            val snapshot = parseSections(StateHasher.canonicalState(sim)).entries
                .map { (k, v) -> ReplayFieldDiff(k, "<final:${log.finalHash}>", v) }
            return ReplayDiffReport(
                ok = false,
                contentMatches = contentMatches,
                firstDivergentTick = sim.currentTick,
                inputAtDivergence = lastInput?.toString(),
                expectedHash = log.finalHash,
                actualHash = finalHash,
                fieldDiffs = snapshot
            )
        }
        return ReplayDiffReport(
            ok = contentMatches,
            contentMatches = contentMatches,
            firstDivergentTick = null,
            inputAtDivergence = null,
            expectedHash = log.finalHash,
            actualHash = finalHash,
            fieldDiffs = emptyList()
        )
    }
}
