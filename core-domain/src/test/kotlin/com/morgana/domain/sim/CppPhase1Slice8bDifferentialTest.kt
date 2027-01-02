package com.morgana.domain.sim

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.BlankGame
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapNeighborLinks
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import java.io.File
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test

class CppPhase1Slice8bDifferentialTest {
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

    private fun mapJson(m: MapDefinition): String {
        val cells = m.cells.joinToString(",", "[", "]") { c ->
            val attr = when (val a = c.attribute) {
                TileAttribute.Blocked -> """{"_type":"blocked"}"""
                is TileAttribute.Warp -> """{"_type":"warp","targetMapId":${a.targetMapId},"targetX":${a.targetX},"targetY":${a.targetY}}"""
                else -> """{"_type":"none"}"""
            }
            """{"attribute":$attr}"""
        }
        return """{"id":${m.id},"name":"${m.name}","width":${m.width},"height":${m.height},"tileSize":${m.tileSize},"neighbors":{"northMapId":${m.neighbors.northMapId},"southMapId":${m.neighbors.southMapId},"eastMapId":${m.neighbors.eastMapId},"westMapId":${m.neighbors.westMapId}},"cells":$cells}"""
    }

    @Test
    fun `WorldSimulation core movement, collision, warp, border crossing, and tile edits match Kotlin`() {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        val m1Cells = MutableList(36) { MapCell() }
        m1Cells[4 * 6 + 4] = MapCell(attribute = TileAttribute.Warp(2, 2, 2))
        val m1 = MapDefinition(id = 1, name = "M1", width = 6, height = 6, cells = m1Cells, neighbors = MapNeighborLinks(eastMapId = 2))
        val m2 = MapDefinition(id = 2, name = "M2", width = 6, height = 6, cells = List(36) { MapCell() }, neighbors = MapNeighborLinks(westMapId = 1))

        val sim = WorldSimulation(game = CompiledGame.compile(BlankGame.definition))
        sim.registerMap(m1)
        sim.registerMap(m2)
        sim.spawnOrUpdatePlayer(CharacterState(id = "p1", accountId = "acc1", name = "Hero", position = WorldPosition.fromTile(1, 1, 1, Direction.DOWN, 32)))

        val steps = listOf(
            """{"kind":"block","mapId":1,"x":2,"y":1}""",
            """{"kind":"move","id":"p1","dir":"RIGHT"}""",
            """{"kind":"restore","mapId":1,"x":2,"y":1}""",
            """{"kind":"tick","deltaMs":50}""",
            """{"kind":"tick","deltaMs":50}""",
            """{"kind":"move","id":"p1","dir":"RIGHT"}""",
            """{"kind":"tick","deltaMs":50}""",
            """{"kind":"tick","deltaMs":50}""",
            """{"kind":"move","id":"p1","dir":"RIGHT"}""",
            """{"kind":"tick","deltaMs":50}""",
            """{"kind":"tick","deltaMs":50}""",
            """{"kind":"move","id":"p1","dir":"RIGHT"}""",
            """{"kind":"tick","deltaMs":50}""",
            """{"kind":"tick","deltaMs":50}""",
            """{"kind":"move","id":"p1","dir":"RIGHT"}""",
            """{"kind":"tick","deltaMs":50}""",
            """{"kind":"tick","deltaMs":50}""",
            """{"kind":"move","id":"p1","dir":"RIGHT"}"""
        )

        val expectedTrace = mutableListOf<String>()
        for (st in steps) {
            when {
                st.contains("\"block\"") -> sim.setTileCell(1, 2, 1, MapCell(attribute = TileAttribute.Blocked))
                st.contains("\"restore\"") -> sim.restoreTile(1, 2, 1)
                st.contains("\"tick\"") -> sim.stepTick(50)
                st.contains("\"move\"") -> sim.movePlayer("p1", Direction.RIGHT)
            }
            val p = sim.players.getValue("p1")
            expectedTrace += "{\"dir\":\"${p.position.direction.name}\",\"edited\":${sim.isTileEdited(1, 2, 1)},\"mapId\":${p.position.mapId},\"tick\":${sim.currentTick},\"x\":${p.position.tileX},\"y\":${p.position.tileY}}"
        }

        val req = """{"slice8b":{"maps":[${mapJson(m1)},${mapJson(m2)}],"hero":{"id":"p1","name":"Hero","mapId":1,"x":1,"y":1},"steps":[${steps.joinToString(",")}]}}"""
        val actual = runOracle(oracle!!, req)
        val expected = "{\"slice8b\":{\"trace\":[${expectedTrace.joinToString(",")}]}}"
        assertEquals(expected, actual)
    }
}
