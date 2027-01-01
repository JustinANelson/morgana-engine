package com.morgana.domain.game

import com.morgana.domain.chat.ChatStyle
import com.morgana.domain.chat.Listener
import com.morgana.domain.chat.RolePlayChat
import com.morgana.domain.chat.RolePlayChatSettings
import com.morgana.domain.explore.Exploration
import com.morgana.domain.explore.ExploredMap
import com.morgana.domain.map.MapProjection
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.GridPathfinder
import com.morgana.domain.spatial.GridVisibility
import com.morgana.domain.spatial.TileCoord
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test
import java.nio.charset.StandardCharsets
import java.nio.file.Files
import java.nio.file.Path
import java.nio.file.Paths

/**
 * Differential verification oracle comparing Phase 1 Slice 1 C++20 `engine-domain` against Kotlin:
 * `SeededRandomSource`, `GridPathfinder` (A*, reachable, flow field), `GridVisibility`, `Exploration`, and `RolePlayChat`.
 */
class CppPhase1Slice1DifferentialTest {

    private fun findOracleBinary(): Path? {
        val repoRoot = Paths.get("..").toAbsolutePath().normalize()
        return listOf(
            repoRoot.resolve("build/cpp/tests/cpp/morgana_diff_oracle.exe"),
            repoRoot.resolve("build/cpp/tests/cpp/morgana_diff_oracle"),
            repoRoot.resolve("build/cpp/tests/cpp/Release/morgana_diff_oracle.exe"),
        ).firstOrNull { Files.isRegularFile(it) }
    }

    private fun runOracle(binary: Path, payload: String): String {
        val proc = ProcessBuilder(binary.toString()).redirectErrorStream(false).start()
        proc.outputStream.use { it.write(payload.toByteArray(StandardCharsets.UTF_8)) }
        val stdout = proc.inputStream.readBytes().toString(StandardCharsets.UTF_8).trim()
        val stderr = proc.errorStream.readBytes().toString(StandardCharsets.UTF_8).trim()
        assertEquals(0, proc.waitFor(), "morgana_diff_oracle exited non-zero: $stderr")
        return stdout
    }

    @Test
    fun `RNG, pathfinding, reachable, flow field, visibility, exploration, and rpChat match Kotlin`() {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        // 1. SeededRandomSource
        val seed = 133742L
        val rng = SeededRandomSource(seed)
        val ktRngValues = listOf(
            rng.nextInt(1000).toString(),
            rng.nextIntInclusive(-5, 25).toString(),
            rng.rollBasisPoints(3750).toString(),
            rng.rollPerMillion(500_000L).toString(),
            rng.nextInt(17).toString(),
        )
        val ktRngFp = rng.stateFingerprint.toString()

        // 2. GridPathfinder A*
        val walls = setOf(TileCoord(2, 0), TileCoord(2, 1), TileCoord(2, 2), TileCoord(2, 3))
        val ktPath = GridPathfinder.findPath(
            width = 6, height = 6, start = TileCoord(0, 1), goal = TileCoord(4, 1),
            maxNodes = 256, allowDiagonal = false, stopDistance = 0,
            canStep = { _, to, _ -> to !in walls },
            tileCost = { if (it.y == 4) 3 else 1 },
            projection = MapProjection.ORTHOGONAL
        )
        val ktPathJson = ktPath.path.joinToString(",", "[", "]") { "[${it.x},${it.y}]" }

        // 3. Reachable tiles (weighted)
        val ktReach = GridPathfinder.reachableTiles(
            width = 5, height = 5, start = TileCoord(0, 0), maxSteps = 3,
            projection = MapProjection.ORTHOGONAL, allowDiagonal = false,
            canStep = { _, to, _ -> to != TileCoord(1, 0) },
            tileCost = { if (it.y == 1) 2 else 1 }
        )
        val ktReachJson = ktReach.entries.joinToString(",", "[", "]") { (c, cost) -> "[${c.x},${c.y},$cost]" }

        // 4. Flow field
        val ff = GridPathfinder.buildFlowField(
            mapId = 1, width = 4, height = 3, goals = listOf(TileCoord(3, 1), TileCoord(0, 2)),
            maxRange = 16, canStepToGoal = { _, to, _ -> to != TileCoord(2, 1) }
        )
        val ktFfDist = ff.distance.joinToString(",", "[", "]")
        val ktFfDirs = ff.nextDir.joinToString(",", "[", "]") { if (it == null) "null" else "\"${it.name}\"" }

        // 5. Visibility (raycast, LOS, FOV with vision cone)
        val opaque = setOf(TileCoord(3, 1), TileCoord(3, 2), TileCoord(3, 3))
        val isOpaque: (Int, Int) -> Boolean = { x, y -> TileCoord(x, y) in opaque }
        val ktRay = GridVisibility.raycast(8, 8, 1, 2, 6, 2, 32, isOpaque)
        val ktLos = GridVisibility.hasLineOfSight(8, 8, 1, 2, 6, 2, isOpaque)
        val ktVis = GridVisibility.visibleTiles(8, 8, 1, 2, 4, isOpaque, Direction.RIGHT, 60)
        val ktVisJson = ktVis.joinToString(",", "[", "]") { "[${it.x},${it.y}]" }

        // 6. Exploration
        var explored: ExploredMap? = null
        explored = Exploration.reveal(explored, 20, 20, 1, 1, 7) ?: explored
        explored = Exploration.revealRect(explored, 20, 20, 12, 12, 8, 8) ?: explored
        val ktBits = explored!!.chunkBits.joinToString(",", "[", "]") { "\"$it\"" }
        val ktExpCount = Exploration.exploredChunks(explored)
        val ktExpPct = Exploration.percent(explored, 20, 20)

        // 7. RolePlayChat
        val rpSettings = RolePlayChatSettings(sayRadius = 4, quietRadius = 2, shoutReachesNeighbors = true)
        val listeners = listOf(
            Listener("a", 1, 5, 5),
            Listener("near", 1, 7, 5),
            Listener("far", 1, 20, 5),
            Listener("neighbor", 2, 0, 0),
        )
        val cmds = listOf("/ME waves", "/ooc ((brb))", "/bad hello")
        val ktParsed = cmds.joinToString(",", "[", "]") { cmd ->
            val r = RolePlayChat.parseCommand(cmd)
            if (r == null) "null" else "{\"command\":\"${r.command}\",\"style\":\"${r.style.name}\",\"text\":\"${r.text}\"}"
        }
        val styles = listOf(ChatStyle.QUIET, ChatStyle.NORMAL, ChatStyle.SHOUT)
        val ktRecips = styles.joinToString(",", "[", "]") { st ->
            RolePlayChat.recipients(listeners[0], listeners, st, rpSettings) { if (it == 1) setOf(2) else emptySet() }
                .joinToString(",", "[", "]") { "\"$it\"" }
        }

        val payload = """
            {
              "rng":{"seed":$seed,"steps":[
                {"op":"nextInt","bound":1000},
                {"op":"nextIntInclusive","min":-5,"max":25},
                {"op":"rollBp","bp":3750},
                {"op":"rollPpm","ppm":500000},
                {"op":"nextInt","bound":17}
              ]},
              "pathfind":{"width":6,"height":6,"blocked":[[2,0],[2,1],[2,2],[2,3]],"weights":[[0,4,3],[1,4,3],[2,4,3],[3,4,3],[4,4,3],[5,4,3]],"start":[0,1],"goal":[4,1],"maxNodes":256,"allowDiagonal":false,"stopDistance":0,"projection":"orthogonal"},
              "reachable":{"width":5,"height":5,"blocked":[[1,0]],"weights":[[0,1,2],[1,1,2],[2,1,2],[3,1,2],[4,1,2]],"start":[0,0],"maxSteps":3,"projection":"orthogonal","allowDiagonal":false},
              "flowField":{"width":4,"height":3,"blocked":[[2,1]],"goals":[[3,1],[0,2]],"maxRange":16},
              "visibility":{"width":8,"height":8,"opaque":[[3,1],[3,2],[3,3]],"x0":1,"y0":2,"x1":6,"y1":2,"maxSteps":32,"radius":4,"facing":"RIGHT","coneHalfAngleDeg":60},
              "explore":{"width":20,"height":20,"ops":[{"kind":"reveal","x":1,"y":1,"radius":7},{"kind":"revealRect","x":12,"y":12,"w":8,"h":8}]},
              "rpChat":{"settings":{"sayRadius":4,"quietRadius":2,"shoutReachesNeighbors":true},"listeners":[{"id":"a","mapId":1,"x":5,"y":5},{"id":"near","mapId":1,"x":7,"y":5},{"id":"far","mapId":1,"x":20,"y":5},{"id":"neighbor","mapId":2,"x":0,"y":0}],"commands":["/ME waves","/ooc ((brb))","/bad hello"],"recipientStyles":["QUIET","NORMAL","SHOUT"]}
            }
        """.trimIndent().replace("\n", "")

        val response = runOracle(oracle!!, payload)

        // Check exact canonical substrings (nlohmann::json sorts object keys alphabetically).
        val expectedRng = "\"rng\":{\"fingerprint\":\"$ktRngFp\",\"values\":[${ktRngValues.joinToString(",")}]}"
        val expectedPath = "\"pathfind\":{\"expandedNodes\":${ktPath.expandedNodes},\"path\":$ktPathJson,\"reachedGoal\":${ktPath.reachedGoal}}"
        val expectedReach = "\"reachable\":$ktReachJson"
        val expectedFf = "\"flowField\":{\"distance\":$ktFfDist,\"nextDir\":$ktFfDirs}"
        val expectedVis = "\"visibility\":{\"los\":$ktLos,\"raycast\":{\"hit\":${ktRay.hit},\"lastOpenX\":${ktRay.lastOpenX},\"lastOpenY\":${ktRay.lastOpenY},\"steps\":${ktRay.steps},\"tileX\":${ktRay.tileX},\"tileY\":${ktRay.tileY}},\"visible\":$ktVisJson}"
        val expectedExplore = "\"explore\":{\"chunkBits\":$ktBits,\"explored\":$ktExpCount,\"percent\":$ktExpPct}"
        val expectedRpChat = "\"rpChat\":{\"parsed\":$ktParsed,\"recipients\":$ktRecips}"

        for ((label, snippet) in listOf(
            "rng" to expectedRng,
            "pathfind" to expectedPath,
            "reachable" to expectedReach,
            "flowField" to expectedFf,
            "visibility" to expectedVis,
            "explore" to expectedExplore,
            "rpChat" to expectedRpChat,
        )) {
            assertEquals(true, response.contains(snippet), "$label mismatch!\nExpected snippet: $snippet\nFull oracle output: $response")
        }
    }
}
