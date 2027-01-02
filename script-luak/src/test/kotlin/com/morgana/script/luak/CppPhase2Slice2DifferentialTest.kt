package com.morgana.script.luak

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.BlankGame
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.script.ScriptCompilationResult
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.stats.VitalState
import java.io.File
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonArray
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.put
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test

class CppPhase2Slice2DifferentialTest {
    private fun findOracleBinary(): File? {
        val candidates = listOf(
            File("../build/cpp/tests/cpp/morgana_diff_oracle.exe"),
            File("build/cpp/tests/cpp/morgana_diff_oracle.exe"),
            File("../build/cpp/tests/cpp/morgana_diff_oracle"),
            File("build/cpp/tests/cpp/morgana_diff_oracle")
        )
        return candidates.firstOrNull { it.isFile && it.canExecute() }
    }

    private fun runOracle(binary: File, payload: String): String {
        val proc = ProcessBuilder(binary.absolutePath)
            .redirectErrorStream(false)
            .start()
        proc.outputStream.use { it.write(payload.toByteArray(Charsets.UTF_8)) }
        val stdout = proc.inputStream.bufferedReader(Charsets.UTF_8).readText().trim()
        val stderr = proc.errorStream.bufferedReader(Charsets.UTF_8).readText().trim()
        val code = proc.waitFor()
        require(code == 0) { "morgana_diff_oracle exited $code: $stderr" }
        return stdout
    }

    @Test
    fun `LuakScriptValidator, LuakScriptRuntime, hooks, evalSnippet, and circuit breaker match C++20 engine-script`() {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        val validatorCases = listOf(
            "ok_mod" to "return 1 + 2",
            "bad_io" to "io.open('x')",
            "bad_syntax" to "local a = 1\nif then end",
            "bad_pattern" to "local x = string.match(s, 'a+b+c+d+')"
        )

        val scriptSource = """
            register.formula("score", function(p, w) return p.base * 3 + w.tick end)
            register.event_condition("lvl_ok", function(player, evId, params, w) return player.level == 5 end)
            register.command("greet", "Say hi", 0, function(player, args, w)
                w.send_message(player.id, "hi")
                return "hello " .. (args[1] or "")
            end)
            register.formula("boom", function(p, w) error("kaboom") end)
        """.trimIndent()

        // Kotlin reference
        val expectedValidator = buildJsonArray {
            for ((id, src) in validatorCases) {
                when (val res = LuakScriptValidator.validate(id, src)) {
                    is ScriptValidationResult.Valid -> add(buildJsonObject {
                        put("id", res.moduleId)
                        put("valid", true)
                    })
                    is ScriptValidationResult.Invalid -> add(buildJsonObject {
                        put("hasForbidden", res.message.contains("Forbidden sandbox symbol"))
                        put("hasLine", res.line != null)
                        put("id", res.moduleId)
                        put("line", res.line ?: -1)
                        put("valid", false)
                    })
                }
            }
        }

        val seed = 42L
        val rt = LuakScriptRuntime()
        val sim = WorldSimulation(rng = SeededRandomSource(seed), game = CompiledGame.compile(BlankGame.definition), scripts = rt)
        sim.registerMap(MapDefinition(id = 1, name = "Stage1", width = 10, height = 10, cells = List(100) { MapCell() }))
        sim.spawnOrUpdatePlayer(
            CharacterState(
                id = "p1", accountId = "acc1", name = "Aria", classId = 1, level = 5,
                position = WorldPosition.fromTile(1, 2, 2, Direction.DOWN, 32),
                vitals = mapOf("hp" to VitalState(100, 100))
            )
        )
        val view = sim.asScriptWorldView()
        val loadedOk = rt.loadModule("mod", scriptSource, view) is ScriptCompilationResult.Success
        val pSnap = view.getPlayer("p1")!!
        val formulaVal = rt.registry.evaluateFormula("score", mapOf("base" to 10L), view) ?: 0L
        val condVal = rt.registry.checkEventCondition("lvl_ok", pSnap, 1, emptyMap(), view) ?: false
        val cmdRes = rt.registry.getCommand("greet")!!.handler(pSnap, listOf("world"), view)
        val evalRes = rt.evalSnippet("world.set_flag('f', true); return 2 + 3", view)
        repeat(LuakScriptRuntime.MAX_CONSECUTIVE_FAILURES) {
            rt.registry.evaluateFormula("boom", emptyMap(), view)
        }
        val healthBad = rt.probeHealth()
        rt.reset()
        val healthGood = rt.probeHealth()

        val expected = buildJsonObject {
            put("phase2b", buildJsonObject {
                put("runtime", buildJsonObject {
                    put("cmdEffects", cmdRes.effects.size)
                    put("cmdFeedback", cmdRes.feedbackMessage.orEmpty())
                    put("condVal", condVal)
                    put("evalOk", evalRes.ok)
                    put("evalRet", evalRes.returnValue)
                    put("formulaVal", formulaVal)
                    put("healthAfterReset", healthGood.healthy)
                    put("healthWhenTripped", healthBad.healthy)
                    put("loadedOk", loadedOk)
                    put("trippedDisabled", JsonArray(healthBad.disabledModules.map { JsonPrimitive(it) }))
                })
                put("validator", expectedValidator)
            })
        }.toString()

        val payload = buildJsonObject {
            put("phase2b", buildJsonObject {
                put("validator", buildJsonArray {
                    for ((id, src) in validatorCases) {
                        add(buildJsonObject {
                            put("id", id)
                            put("source", src)
                        })
                    }
                })
                put("runtime", buildJsonObject {
                    put("seed", seed)
                    put("source", scriptSource)
                })
            })
        }.toString()

        val actual = runOracle(oracle!!, payload)
        assertEquals(expected, actual)
    }
}
