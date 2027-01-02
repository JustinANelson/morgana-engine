package com.morgana.domain.sim

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.BlankGame
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.PhysicsDefinition
import com.morgana.domain.game.PhysicsMode
import com.morgana.domain.game.SwarmRulesDefinition
import com.morgana.domain.game.TrainingConfig
import com.morgana.domain.game.WeaponProficiencyConfig
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.replay.StateHasher
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import java.io.File
import kotlin.math.roundToInt
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test

class CppPhase1Slice8c3DifferentialTest {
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

    private fun mapJson(m: MapDefinition): String {
        val cells = m.cells.joinToString(",", "[", "]") { c ->
            when (c.attribute) {
                is TileAttribute.Blocked -> """{"attribute":{"_type":"blocked"}}"""
                else -> """{"attribute":{"_type":"none"}}"""
            }
        }
        return """{"id":${m.id},"name":"${m.name}","width":${m.width},"height":${m.height},"tileSize":${m.tileSize},"cells":$cells}"""
    }

    @Test
    fun `physics, swarm engine, weapon mastery hits and StateHasher FNV match Kotlin`() {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        val seed = 31415L
        val def = BlankGame.definition.copy(
            physics = PhysicsDefinition(
                mode = PhysicsMode.SIDE_VIEW,
                jumpVelocityPxPerSec = 300f,
                gravityPxPerSec2 = 800f,
                maxRunSpeedPxPerSec = 180f
            ),
            swarm = SwarmRulesDefinition(enabled = true, maxEntitiesPerMap = 64, contactDamageCooldownTicks = 5),
            training = TrainingConfig(enabled = true, offlineHitsPerMinute = 10, onlineAfkDailyLimitMinutes = 30, onlineAfkHitsPerMinute = 60, onlineAfkIntervalTicks = 20),
            weaponProficiency = WeaponProficiencyConfig(enabled = true, maxLevel = 20, hitsPerLevel = 5, levelCurveExponent = 1.0)
        )

        val cells = MutableList(144) { MapCell() }
        for (x in 0 until 12) cells[10 * 12 + x] = MapCell(attribute = TileAttribute.Blocked)
        val m1 = MapDefinition(id = 1, name = "Stage1", width = 12, height = 12, cells = cells)

        val sim = WorldSimulation(rng = SeededRandomSource(seed), game = CompiledGame.compile(def))
        sim.registerMap(m1)
        sim.spawnOrUpdatePlayer(
            CharacterState(
                id = "p1", accountId = "acc1", name = "Hero", classId = 1, level = 1,
                position = WorldPosition.fromTile(1, 4, 9, Direction.RIGHT, 32)
            )
        )

        val steps = listOf(
            """{"kind":"moveInput","ix":1.0,"iy":0.0}""",
            """{"kind":"jump","drop":false}""",
            """{"kind":"physTick"}""",
            """{"kind":"physTick"}""",
            """{"kind":"spawnSwarm","mapId":1,"swarmKind":"bat","x":5.0,"y":9.0,"count":4}""",
            """{"kind":"swarmTick"}""",
            """{"kind":"weaponHits","hits":12}"""
        )

        val lifeId = sim.game.lifeVitalId
        val traceRows = mutableListOf<String>()
        for (st in steps) {
            val out = mutableListOf<WorldSimulationEvent>()
            when {
                st.contains("\"moveInput\"") -> sim.setKinematicInput("p1", 1f, 0f)
                st.contains("\"jump\"") -> sim.requestKinematicJump("p1", false)
                st.contains("\"physTick\"") -> sim.stepKinematicPhysics(out)
                st.contains("\"spawnSwarm\"") -> sim.spawnSwarm(1, "bat", 1, 5f, 9f, 4, 0.5f, 10, 4f, 2, 0.4f, out)
                st.contains("\"swarmTick\"") -> sim.tickSwarms(out)
                st.contains("\"weaponHits\"") -> sim.awardWeaponMasteryHits("p1", "sword", 12, out, announce = false)
                st.contains("\"tick\"") -> sim.stepTick(50)
            }
            val p = sim.players.getValue("p1")
            traceRows += """{"hp":${p.vitals.getValue(lifeId).cur},"px":${p.position.pixelX.roundToInt()},"py":${p.position.pixelY.roundToInt()},"swarms":${sim.swarmCount(1)},"tick":${sim.currentTick},"wpHits":${p.weaponProficiencyHitsFor("sword")},"wpLv":${p.weaponProficiencyLevel("sword")}}"""
        }

        val fnv = StateHasher.fnv1a64("morgana-replay-test")
        val req = """{"slice8c3":{"seed":$seed,"maps":[${mapJson(m1)}],"steps":[${steps.joinToString(",")}]}}"""
        val expected = """{"slice8c3":{"fnvTest":"$fnv","trace":[${traceRows.joinToString(",")}]}}"""
        val actual = runOracle(oracle!!, req)
        assertEquals(expected, actual)
    }
}
