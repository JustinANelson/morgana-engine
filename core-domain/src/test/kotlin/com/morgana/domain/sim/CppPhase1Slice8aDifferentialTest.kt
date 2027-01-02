package com.morgana.domain.sim

import java.io.File
import kotlin.math.roundToLong
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test

class CppPhase1Slice8aDifferentialTest {
    private fun findOracleBinary(): File? {
        val candidates = listOf(
            File("build/cpp/tests/cpp/morgana_diff_oracle.exe"),
            File("build/cpp/tests/cpp/morgana_diff_oracle"),
            File("../build/cpp/tests/cpp/morgana_diff_oracle.exe"),
            File("../build/cpp/tests/cpp/morgana_diff_oracle")
        )
        return candidates.firstOrNull { it.isFile && it.canExecute() }
    }

    private fun runOracle(binary: File, jsonInput: String): String {
        val proc = ProcessBuilder(binary.absolutePath)
            .redirectErrorStream(false)
            .start()
        proc.outputStream.use { it.write(jsonInput.toByteArray(Charsets.UTF_8)) }
        val stdout = proc.inputStream.bufferedReader(Charsets.UTF_8).readText().trim()
        val stderr = proc.errorStream.bufferedReader(Charsets.UTF_8).readText().trim()
        val code = proc.waitFor()
        require(code == 0) { "morgana_diff_oracle failed ($code): $stderr" }
        return stdout
    }

    @Test
    fun `OptionalModules, LevelOffsetRules, and MovementRules match Kotlin`() {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        val disabled = listOf("mail", "worldState", "my-mod:feature", "bad:id:extra")
        val customIds = listOf("ab:x", "my-plug_1:cool.Mod-2", "a:x", "Bad:x", "ab:Bad")
        val genre = "action"

        val expKeys = OptionalModule.entries.joinToString(",", "[", "]") { "\"${it.configKey}\"" }
        val expDisabled = ModuleFlags.fromDisabledKeys(disabled).disabledKeys().joinToString(",", "[", "]") { "\"$it\"" }
        val expUnmet = OptionalModule.unmetRequirements(disabled).joinToString(",", "[", "]") { "\"${it.first.configKey}:${it.second.configKey}\"" }
        val expCustom = customIds.joinToString(",", "[", "]") { ModuleRegistry.isCustomId(it).toString() }
        val expGenreOff = SystemGroups.disabledKeysFor(genre).sorted().joinToString(",", "[", "]") { "\"$it\"" }

        val levelCases = listOf(
            listOf(10, 7, 100, 100),
            listOf(10, 10, 100, 100),
            listOf(10, 13, 100, 100),
            listOf(10, 14, 100, 100),
            listOf(10, 30, 100, 100)
        )
        val expLevels = levelCases.joinToString(",", "[", "]") { c ->
            val pl = c[0]; val nl = c[1]; val xp = c[2].toLong(); val dmg = c[3]
            "{\"n2p\":${LevelOffsetRules.scaleNpcDamageToPlayer(dmg, pl, nl)}," +
                "\"p2n\":${LevelOffsetRules.scalePlayerDamageToNpc(dmg, pl, nl)}," +
                "\"tier\":\"${LevelOffsetRules.tier(pl, nl).name}\"," +
                "\"xp\":${LevelOffsetRules.scaleXp(xp, pl, nl)}," +
                "\"xpPct\":${LevelOffsetRules.xpPercent(pl, nl)}}"
        }

        val moveCases = listOf(
            Triple(12f to 0f, 150 to true, 100 to 20),
            Triple(12f to 0f, 150 to false, 100 to 20),
            Triple(30f to -30f, null to false, 100 to 20),
            Triple(6f to 8f, 140 to true, 125 to 30)
        )
        val expMove = moveCases.joinToString(",", "[", "]") { (d, sp, bh) ->
            val r = MovementRules.limitStep(d.first, d.second, sp.first, sp.second, bh.first, bh.second)
            "{\"dx\":${(r.first * 1000f).roundToLong()},\"dy\":${(r.second * 1000f).roundToLong()},\"sprinting\":${r.third}}"
        }

        val req = """{"slice8a":{
            "modules":{
              "disabled":[${disabled.joinToString(",") { "\"$it\"" }}],
              "customIds":[${customIds.joinToString(",") { "\"$it\"" }}],
              "genre":"$genre"
            },
            "levelOffset":[${levelCases.joinToString(",") { "[${it.joinToString(",")}]" }}],
            "movement":[${moveCases.joinToString(",") { (d, sp, bh) ->
                "{\"dx\":${d.first},\"dy\":${d.second},\"sprint\":${sp.first ?: "null"},\"stamina\":${sp.second},\"basePct\":${bh.first},\"hz\":${bh.second}}"
            }}]
        }}""".replace("\n", "")

        val actual = runOracle(oracle!!, req)
        val expected = "{\"slice8a\":{" +
            "\"levelOffset\":$expLevels," +
            "\"modules\":{\"customIds\":$expCustom,\"disabledKeys\":$expDisabled,\"genreOff\":$expGenreOff,\"keys\":$expKeys,\"unmet\":$expUnmet}," +
            "\"movement\":$expMove}}"
        assertEquals(expected, actual)
    }
}
