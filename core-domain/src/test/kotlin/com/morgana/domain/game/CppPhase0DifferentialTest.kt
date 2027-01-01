package com.morgana.domain.game

import com.morgana.domain.replay.StateHasher
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test
import java.nio.charset.StandardCharsets
import java.nio.file.Files
import java.nio.file.Path
import java.nio.file.Paths

/**
 * Live differential verification oracle comparing the Phase 0 C++20 `morgana_domain` implementation
 * (`build/cpp/tests/cpp/morgana_diff_oracle`) against Kotlin's `Formula`, `CompiledGame`, and `StateHasher.fnv1a64`.
 */
class CppPhase0DifferentialTest {

    private data class FormulaCase(val expr: String, val env: Map<String, Long> = emptyMap())

    private fun findOracleBinary(): Path? {
        val repoRoot = Paths.get("..").toAbsolutePath().normalize()
        val candidates = listOf(
            repoRoot.resolve("build/cpp/tests/cpp/morgana_diff_oracle.exe"),
            repoRoot.resolve("build/cpp/tests/cpp/morgana_diff_oracle"),
            repoRoot.resolve("build/cpp/tests/cpp/Release/morgana_diff_oracle.exe"),
        )
        return candidates.firstOrNull { Files.isRegularFile(it) }
    }

    private fun jsonEscape(s: String): String = buildString {
        append('"')
        for (c in s) {
            when (c) {
                '\\' -> append("\\\\")
                '"' -> append("\\\"")
                '\n' -> append("\\n")
                '\r' -> append("\\r")
                '\t' -> append("\\t")
                else -> append(c)
            }
        }
        append('"')
    }

    private fun runOracle(binary: Path, payload: String): String {
        val proc = ProcessBuilder(binary.toString()).redirectErrorStream(false).start()
        proc.outputStream.use { it.write(payload.toByteArray(StandardCharsets.UTF_8)) }
        val stdout = proc.inputStream.readBytes().toString(StandardCharsets.UTF_8).trim()
        val stderr = proc.errorStream.readBytes().toString(StandardCharsets.UTF_8).trim()
        val exit = proc.waitFor()
        assertEquals(0, exit, "morgana_diff_oracle exited $exit: $stderr")
        return stdout
    }

    private fun parseFlatStringArray(raw: String, key: String): List<String> {
        val marker = "\"$key\":["
        val start = raw.indexOf(marker)
        require(start >= 0) { "Missing key $key in oracle response: $raw" }
        var i = start + marker.length
        val out = mutableListOf<String>()
        while (i < raw.length && raw[i] != ']') {
            if (raw[i] == '"') {
                val sb = StringBuilder()
                i++
                while (i < raw.length && raw[i] != '"') {
                    if (raw[i] == '\\' && i + 1 < raw.length) {
                        i++
                        sb.append(raw[i])
                    } else {
                        sb.append(raw[i])
                    }
                    i++
                }
                i++
                out += sb.toString()
            } else {
                i++
            }
        }
        return out
    }

    private fun parseFormulaResults(raw: String): List<Pair<Boolean, String?>> {
        val marker = "\"formulas\":["
        val start = raw.indexOf(marker)
        require(start >= 0) { "Missing formulas in oracle response: $raw" }
        val objRegex = Regex("""\{([^}]*)\}""")
        val end = raw.indexOf(']', start)
        val slice = raw.substring(start + marker.length, end)
        val valRegex = Regex(""""value":"(-?\d+)"""")
        return objRegex.findAll(slice).map { m ->
            val body = m.groupValues[1]
            val ok = body.contains("\"ok\":true")
            val value = valRegex.find(body)?.groupValues?.get(1)
            ok to value
        }.toList()
    }

    @Test
    fun `formulas, fnv1a64 hashes, and BlankGame match C++20 oracle byte-for-byte`() {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "build/cpp/tests/cpp/morgana_diff_oracle not built; skipping differential check")

        val formulaCases = listOf(
            FormulaCase("raw = a.str*2 + weapon + a.agi/3; mit = d.def + armor/2 + d.vit/4; base = max(1, raw - mit); crit ? max(2, (3*base + 1)/2) : base",
                mapOf("a.str" to 12L, "weapon" to 10L, "a.agi" to 9L, "d.def" to 5L, "armor" to 8L, "d.vit" to 4L, "crit" to 1L)),
            FormulaCase("mulDiv(a, b, c)", mapOf("a" to 9_000_000_000_000_000_000L, "b" to 3L, "c" to 9L)),
            FormulaCase("isqrt(x)", mapOf("x" to Long.MAX_VALUE)),
            FormulaCase("pow(3, 12)"),
            FormulaCase("clamp(x, -100, 100)", mapOf("x" to -250L)),
            FormulaCase("x != 0 && 100 / x > 5", mapOf("x" to 0L)),
            FormulaCase("x == 0 || 100 / x > 5", mapOf("x" to 0L)),
            FormulaCase("x % -1", mapOf("x" to Long.MIN_VALUE)),
            FormulaCase("x / -1", mapOf("x" to Long.MIN_VALUE)),
            FormulaCase("x + 1", mapOf("x" to Long.MAX_VALUE)),
            FormulaCase("abs(x)", mapOf("x" to Long.MIN_VALUE)),
            FormulaCase("mulDiv(x, 2, 1)", mapOf("x" to Long.MAX_VALUE)),
            FormulaCase("isqrt(-5)"),
            FormulaCase("pow(2, 17)"),
            FormulaCase("1 / 0"),
            FormulaCase("10 % 0"),
            FormulaCase("clamp(5, 10, 2)"),
            FormulaCase("(-7) / 2"),
            FormulaCase("(-7) % 2"),
        )

        val hashInputs = listOf("", "morgana", "tick=1\nrng=42\n", "héllo-utf8-✓")
        val repoRoot = Paths.get("..").toAbsolutePath().normalize()
        val blankGameJson = Files.readString(repoRoot.resolve("games/blank/game.json"), StandardCharsets.UTF_8)

        val attrsA = mapOf("str" to 14, "agi" to 18, "int" to 9, "vit" to 11)
        val attrsD = mapOf("str" to 8, "agi" to 12, "int" to 15, "vit" to 13)
        fun attrsJson(m: Map<String, Int>) = m.entries.joinToString(",", "{", "}") { (k, v) -> "\"$k\":$v" }

        val payload = buildString {
            append("{\"formulas\":[")
            formulaCases.forEachIndexed { idx, c ->
                if (idx > 0) append(',')
                append("{\"expr\":${jsonEscape(c.expr)},\"env\":{")
                c.env.entries.forEachIndexed { j, (k, v) ->
                    if (j > 0) append(',')
                    append("${jsonEscape(k)}:$v")
                }
                append("}}")
            }
            append("],\"hashes\":[")
            hashInputs.forEachIndexed { idx, s ->
                if (idx > 0) append(',')
                append(jsonEscape(s))
            }
            append("],\"gameTest\":{\"game\":$blankGameJson,\"calls\":[")
            append("{\"kind\":\"vitalMax\",\"vitalId\":\"hp\",\"level\":12,\"attrs\":${attrsJson(attrsA)},\"bonus\":35},")
            append("{\"kind\":\"vitalMax\",\"vitalId\":\"mp\",\"level\":12,\"attrs\":${attrsJson(attrsA)},\"bonus\":10},")
            append("{\"kind\":\"regenAmount\",\"vitalId\":\"hp\",\"level\":12,\"attrs\":${attrsJson(attrsA)}},")
            append("{\"kind\":\"xpToNext\",\"level\":12},")
            append("{\"kind\":\"melee\",\"attacker\":${attrsJson(attrsA)},\"defender\":${attrsJson(attrsD)},\"weapon\":25,\"armor\":6,\"crit\":true},")
            append("{\"kind\":\"ranged\",\"attacker\":${attrsJson(attrsA)},\"defender\":${attrsJson(attrsD)},\"weapon\":18,\"ammo\":4,\"armor\":3,\"crit\":false},")
            append("{\"kind\":\"spell\",\"attacker\":${attrsJson(attrsA)},\"defender\":${attrsJson(attrsD)},\"basePower\":30,\"scales\":true,\"heals\":false},")
            append("{\"kind\":\"critBp\",\"attacker\":${attrsJson(attrsA)}},")
            append("{\"kind\":\"dodgeBp\",\"attacker\":${attrsJson(attrsA)},\"defender\":${attrsJson(attrsD)}}")
            append("]}}")
        }

        val response = runOracle(oracle!!, payload)

        // 1. Differential formula evaluation
        val cppFormulas = parseFormulaResults(response)
        assertEquals(formulaCases.size, cppFormulas.size, "Formula result count mismatch")
        for ((idx, c) in formulaCases.withIndex()) {
            val ktResult = try {
                val v = Formula.parse(c.expr).evaluate { name -> c.env[name] }
                true to v.toString()
            } catch (_: Exception) {
                false to null
            }
            assertEquals(ktResult, cppFormulas[idx], "Formula mismatch for case #$idx '${c.expr}': kt=$ktResult cpp=${cppFormulas[idx]}")
        }

        // 2. Differential FNV-1a 64-bit hashes
        val cppHashes = parseFlatStringArray(response, "hashes")
        val ktHashes = hashInputs.map { StateHasher.fnv1a64(it) }
        assertEquals(ktHashes, cppHashes, "FNV-1a hash mismatch")

        // 3. Differential BlankGame compiled evaluations
        val compiled = BlankGame.COMPILED
        val ktGame = listOf(
            compiled.vitalMax("hp", 12, attrsA, 35).toString(),
            compiled.vitalMax("mp", 12, attrsA, 10).toString(),
            compiled.regenAmount("hp", 12, attrsA).toString(),
            compiled.xpToNext(12).toString(),
            compiled.meleeDamage(attrsA, attrsD, 25, 6, true).toString(),
            compiled.rangedDamage(attrsA, attrsD, 18, 4, 3, false).toString(),
            compiled.spellOutput(attrsA, attrsD, 30, true, false).toString(),
            compiled.critChanceBp(attrsA).toString(),
            compiled.dodgeChanceBp(attrsA, attrsD).toString(),
        )
        val cppGame = parseFlatStringArray(response, "gameTest")
        assertEquals(ktGame, cppGame, "BlankGame compiled evaluation mismatch")
    }
}
