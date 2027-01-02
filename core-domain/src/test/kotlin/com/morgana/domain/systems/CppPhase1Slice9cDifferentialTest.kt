package com.morgana.domain.systems

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.BlankGame
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.PhysicsDefinition
import com.morgana.domain.game.PhysicsMode
import com.morgana.domain.game.RunRulesDefinition
import com.morgana.domain.game.SwarmRulesDefinition
import com.morgana.domain.game.TurnRulesDefinition
import com.morgana.domain.game.WorldObjectKind
import com.morgana.domain.game.WorldObjectsDefinition
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.sim.MapInstances
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.sim.requestKinematicJump
import com.morgana.domain.sim.routedMap
import com.morgana.domain.sim.runChatCommand
import com.morgana.domain.sim.setKinematicInput
import com.morgana.domain.sim.spawnSwarm
import com.morgana.domain.sim.systemStatus
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import java.io.File
import kotlin.math.roundToInt
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test

class CppPhase1Slice9cDifferentialTest {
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
    fun `full built-in system stack, auto-tick physics and swarm, world objects, turns, instancing and runs match Kotlin`() {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        val seed = 42L
        val def = BlankGame.definition.copy(
            physics = PhysicsDefinition(
                mode = PhysicsMode.SIDE_VIEW,
                jumpVelocityPxPerSec = 300f,
                gravityPxPerSec2 = 800f,
                maxRunSpeedPxPerSec = 180f
            ),
            swarm = SwarmRulesDefinition(enabled = true, maxEntitiesPerMap = 64, contactDamageCooldownTicks = 5),
            worldObjects = WorldObjectsDefinition(kinds = listOf(WorldObjectKind(id = "crate", name = "Crate", maxHp = 50, attackable = true))),
            turns = TurnRulesDefinition(enabled = true, phases = listOf("player", "enemy"), turnDurationTicks = 20),
            runs = RunRulesDefinition(enabled = true, allowCustomSeed = true)
        )

        val sim = WorldSimulation(rng = SeededRandomSource(seed), game = CompiledGame.compile(def))
        val cells = MutableList(144) { MapCell() }
        for (x in 0 until 12) cells[10 * 12 + x] = MapCell(attribute = TileAttribute.Blocked)
        sim.registerMap(MapDefinition(id = 1, name = "Stage1", width = 12, height = 12, cells = cells))
        sim.registerMap(MapDefinition(id = 2, name = "Dungeon", width = 12, height = 12, instanced = true, cells = List(144) { MapCell() }))

        sim.spawnOrUpdatePlayer(
            CharacterState(
                id = "p1", accountId = "acc1", name = "Hero", classId = 1, level = 1,
                position = WorldPosition.fromTile(1, 4, 9, Direction.RIGHT, 32)
            )
        )

        val out = mutableListOf<WorldSimulationEvent>()
        sim.setKinematicInput("p1", 1f, 0f)
        sim.requestKinematicJump("p1", false)
        sim.spawnSwarm(1, "bat", 1, 5f, 9f, 4, 0.5f, 10, 4f, 2, 0.4f, out)
        sim.stepTick(50)

        val placed = WorldStateSystem.place(sim, "crate", 1, 6, 9, "p1", null, emptyMap(), out) as WorldObjectResult.Placed
        val oid = placed.obj.id
        WorldStateSystem.damage(sim, oid, 15, out)

        TurnSystem.startTurns(sim, 1, listOf("p1", "p2"), "", out)
        val adv = TurnSystem.advanceTurn(sim, 1, out)
        val routed = sim.routedMap(sim.players.getValue("p1"), sim.maps.getValue(2), 1, 1, out)
        val instId = routed?.id ?: 0
        sim.runChatCommand(sim.players.getValue("p1"), listOf("seed", "777"), out)

        val statuses = sim.systemStatus()
        val p = sim.players.getValue("p1")
        val objHp = sim.worldObjects[1]?.get(oid)?.hp ?: 0
        val expected = """{"slice9c":{"customSeed":${sim.customRunSeeds["p1"] ?: 0},"firstKey":"${statuses.first().key}","isInstance":${MapInstances.isInstanceId(instId)},"lastKey":"${statuses.last().key}","objHp":$objHp,"px":${p.position.pixelX.roundToInt()},"py":${p.position.pixelY.roundToInt()},"systemCount":${statuses.size},"turnActive":"${adv?.activeParticipantId ?: ""}","turnPhase":"${adv?.phase ?: ""}","turnRound":${adv?.round ?: 0}}}"""
        val actual = runOracle(oracle!!, """{"slice9c":{"seed":$seed}}""")
        assertEquals(expected, actual)
    }
}
