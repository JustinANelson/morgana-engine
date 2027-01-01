package com.morgana.domain.script

import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.map.VitalType
import com.morgana.domain.spatial.Direction
import java.io.File
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test

class CppPhase1Slice7DifferentialTest {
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
    fun `ScriptWindow, ScriptTiles, ScriptCapability, and SimInput match Kotlin`() {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        // 1. ScriptWindow sanitizers
        val names = listOf("", "hello world!", "abc-123_Z", "a".repeat(50))
        val colors = listOf("#1a2B3c", "#12345", "123456", "#GGGGGG")
        val pics = listOf("ui/banner_1.png", "/abs.png", "a/../b.png", "a\\b.png", "a b.png")

        val expNames = names.joinToString(",", "[", "]") { "\"${ScriptWindow.safeName(it)}\"" }
        val expColors = colors.joinToString(",", "[", "]") { "\"${ScriptWindow.safeColor(it)}\"" }
        val expPics = pics.joinToString(",", "[", "]") { "\"${ScriptWindow.safePicturePath(it)}\"" }

        // 2. ScriptTiles
        val blocked = listOf(2 to 1, 2 to 2)
        val cells = MutableList(36) { MapCell() }
        for ((bx, by) in blocked) cells[by * 6 + bx] = MapCell(attribute = TileAttribute.Blocked)
        val m = MapDefinition(id = 1, name = "Grid", width = 6, height = 6, cells = cells)
        val pathQueries = listOf(
            listOf(0, 1, 4, 1, 100),
            listOf(1, 1, 1, 1, 10),
            listOf(0, 0, 5, 5, 2)
        )
        val losQueries = listOf(
            listOf(0, 1, 4, 1),
            listOf(4, 1, 0, 1),
            listOf(0, 4, 5, 4)
        )
        val expPaths = pathQueries.joinToString(",", "[", "]") { q ->
            val p = ScriptTileQueries.findPath(m, q[0], q[1], q[2], q[3], q[4]) { _, to, _ ->
                m.getCell(to)?.attribute != TileAttribute.Blocked
            }
            if (p == null) "null" else p.joinToString(",", "[", "]") { "[${it.x},${it.y}]" }
        }
        val expLos = losQueries.joinToString(",", "[", "]") { q ->
            ScriptTileQueries.lineOfSight(m, q[0], q[1], q[2], q[3]) { x, y ->
                m.getCell(x, y)?.attribute == TileAttribute.Blocked
            }.toString()
        }

        val attrInputs = """["blocked",{"type":"warp","targetMapId":2,"targetX":4,"targetY":7,"targetDirection":"UP"},{"type":"heal_trap","vitalType":"MP","amount":15,"isTrapDamage":true,"intervalTicks":10,"animationId":4},{"type":"slide","direction":"RIGHT"}]"""
        val expAttrs = """[{"type":"blocked"},{"targetDirection":"UP","targetMapId":2,"targetX":4,"targetY":7,"type":"warp"},{"amount":15,"animationId":4,"intervalTicks":10,"isTrapDamage":true,"type":"heal_trap","vitalType":"MP"},{"direction":"RIGHT","type":"slide"}]"""

        // 3. ScriptCapability across all 13 categories
        val capEffects: List<Pair<String, ScriptEffect>> = listOf(
            """{"type":"DamagePlayer","targetId":"p1","amount":5}""" to ScriptEffect.DamagePlayer("p1", 5),
            """{"type":"HealNpc","mapId":1,"npcInstanceId":"n1","amount":3}""" to ScriptEffect.HealNpc(1, "n1", 3),
            """{"type":"GiveGift","playerId":"p1","npcId":2,"itemId":3}""" to ScriptEffect.GiveGift("p1", 2, 3),
            """{"type":"EnterHome","playerId":"p1","ownerId":"p2"}""" to ScriptEffect.EnterHome("p1", "p2"),
            """{"type":"StunNpc","mapId":1,"npcInstanceId":"n1","durationTicks":10}""" to ScriptEffect.StunNpc(1, "n1", 10),
            """{"type":"OpenWindow","playerId":"p1","window":{"name":"w"}}""" to ScriptEffect.OpenWindow("p1", ScriptWindow("w")),
            """{"type":"SetTileHighlights","characterId":"p1","mapId":1}""" to ScriptEffect.SetTileHighlights("p1", 1),
            """{"type":"SpawnBulletPattern","mapId":1}""" to ScriptEffect.SpawnBulletPattern(1),
            """{"type":"SetRunSeed","playerId":"p1","seed":7}""" to ScriptEffect.SetRunSeed("p1", 7L),
            """{"type":"ConsumeVital","playerId":"p1","vitalId":"mp","amount":4}""" to ScriptEffect.ConsumeVital("p1", "mp", 4),
            """{"type":"SetTileAttribute","mapId":1,"x":2,"y":3,"attribute":{"_type":"blocked"}}""" to ScriptEffect.SetTileAttribute(1, 2, 3, TileAttribute.Blocked),
            """{"type":"RunEventCommands","playerId":"p1","commands":[]}""" to ScriptEffect.RunEventCommands("p1", emptyList()),
            """{"type":"PhysicsImpulse","entityId":"p:1","vx":2.0,"vy":-3.0}""" to ScriptEffect.PhysicsImpulse("p:1", 2f, -3f)
        )
        val expCaps = capEffects.joinToString(",", "[", "]") { "\"${ScriptCapability.requiredCapability(it.second)}\"" }

        // 4. SimInput type round-trip
        val simInputsJson = """[{"type":"Tick","deltaMs":50},{"type":"WallClock","millis":1234},{"type":"Move","characterId":"p1","direction":"RIGHT"},{"type":"UnitOrder","characterId":"p1","entityIds":["u1"],"action":"move","tileX":2,"tileY":3}]"""
        val expSimInputs = """["com.morgana.domain.replay.SimInput.Tick","com.morgana.domain.replay.SimInput.WallClock","com.morgana.domain.replay.SimInput.Move","com.morgana.domain.replay.SimInput.UnitOrder"]"""

        val req = """{"slice7":{
            "window":{
              "names":[${names.joinToString(",") { "\"$it\"" }}],
              "colors":[${colors.joinToString(",") { "\"$it\"" }}],
              "pictures":[${pics.joinToString(",") { "\"${it.replace("\\", "\\\\")}\"" }}]
            },
            "tiles":{
              "attrs":$attrInputs,
              "width":6,"height":6,
              "blocked":[[2,1],[2,2]],
              "paths":[${pathQueries.joinToString(",") { q -> "[${q.joinToString(",")}]" }}],
              "los":[${losQueries.joinToString(",") { q -> "[${q.joinToString(",")}]" }}]
            },
            "capabilities":[${capEffects.joinToString(",") { it.first }}],
            "simInputs":$simInputsJson
        }}""".replace("\n", "")

        val actual = runOracle(oracle!!, req)
        val expected = "{\"slice7\":{" +
            "\"capabilities\":$expCaps," +
            "\"simInputs\":$expSimInputs," +
            "\"tiles\":{\"attrs\":$expAttrs,\"los\":$expLos,\"paths\":$expPaths}," +
            "\"window\":{\"colors\":$expColors,\"names\":$expNames,\"pictures\":$expPics}}}"
        assertEquals(expected, actual)
    }
}
