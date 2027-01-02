package com.morgana.server

import com.morgana.persistence.ContentLoader
import com.morgana.persistence.GameDefinitionLoader
import com.morgana.persistence.MorganaDataStore
import com.morgana.persistence.GameScaffolder
import com.morgana.server.admin.AdminApi
import com.morgana.server.admin.CoordinatorAdminBackend
import com.morgana.server.tools.StressStageResult
import com.morgana.server.tools.parseOptions
import com.morgana.server.tools.parseStressArgs
import com.morgana.server.tools.stressCapacityLine
import com.morgana.server.tools.validate
import com.morgana.server.tools.playabilityCommand
import com.morgana.server.tools.wiki.GameWiki
import java.io.ByteArrayInputStream
import java.io.File
import java.nio.file.Path
import java.time.Clock
import java.time.Instant
import java.time.ZoneOffset
import javax.imageio.ImageIO
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.boolean
import kotlinx.serialization.json.buildJsonArray
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.int
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlinx.serialization.json.put
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir

class CppPhase4a3DifferentialTest {
    private val json = Json { ignoreUnknownKeys = true }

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
    fun `Slice 4A3 AdminApi, GameWiki, ContentTool, and ServerStressTool match C++20`(
        @TempDir tmp: Path
    ) {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        val ktDir = tmp.resolve("ktAdmin")
        val cppDir = tmp.resolve("cppAdmin")
        val wikiDir = tmp.resolve("wikiGame")
        GameScaffolder.scaffold(ktDir, "AdminParity")
        GameScaffolder.scaffold(cppDir, "AdminParity")
        GameScaffolder.scaffold(wikiDir, "WikiParity")

        val nowMs = 1_700_000_000_000L
        val token = "parity-admin-token-0123456789abcdef"
        val auth = "Bearer $token"

        val ktStore = MorganaDataStore(ktDir)
        val ktCoord = MorganaWorldCoordinator(ktStore, wallClock = Clock.fixed(Instant.ofEpochMilli(nowMs), ZoneOffset.UTC))
        val ktApi = AdminApi(CoordinatorAdminBackend(ktCoord), token, clock = { nowMs })

        val ktUnauth = ktApi.handle("GET", "/api/status", "", "Bearer bad", "10.0.0.1").status
        repeat(AdminApi.MAX_AUTH_FAILURES - 1) { ktApi.handle("GET", "/api/status", "", "Bearer bad", "10.0.0.1") }
        val ktLockout = ktApi.handle("GET", "/api/status", "", auth, "10.0.0.1").status

        val ktStatusResp = ktApi.handle("GET", "/api/status", "", auth, "127.0.0.1")
        val ktStatusJson = json.parseToJsonElement(ktStatusResp.body.toString(Charsets.UTF_8)).jsonObject
        val ktCreateAcc = ktApi.handle("POST", "/api/accounts", """{"username":"ParityUser","password":"pw1234"}""", auth, "127.0.0.1").status
        val ktCreateChar = ktApi.handle("POST", "/api/characters", """{"account":"ParityUser","name":"ParityHero","classId":1}""", auth, "127.0.0.1").status
        val ktBadPut = ktApi.handle("PUT", "/api/content/items/1", "{not json", auth, "127.0.0.1").status
        val ktModsJson = json.parseToJsonElement(ktApi.handle("GET", "/api/modules", "", auth, "127.0.0.1").body.toString(Charsets.UTF_8)).jsonObject
        val ktSchemaStatus = ktApi.handle("GET", "/api/schemas/game", "", auth, "127.0.0.1").status
        val ktLintStatus = ktApi.handle("GET", "/api/lint/playability", "", auth, "127.0.0.1").status
        val ktConJson = json.parseToJsonElement(ktApi.handle("POST", "/api/console", """{"command":"accounts"}""", auth, "127.0.0.1").body.toString(Charsets.UTF_8)).jsonObject
        val ktPatchBody = """{"dryRun":false,"patch":{"description":"parity block","ops":[{"_type":"set_attribute","mapId":1,"x":2,"y":2,"w":1,"h":1,"attribute":{"_type":"blocked"}}]}}"""
        val ktPatchJson = json.parseToJsonElement(ktApi.handle("POST", "/api/maps/patch", ktPatchBody, auth, "127.0.0.1").body.toString(Charsets.UTF_8)).jsonObject
        val ktUndoJson = json.parseToJsonElement(ktApi.handle("POST", "/api/maps/undo", """{"undoId":"${ktPatchJson["undoId"]!!.jsonPrimitive.content}"}""", auth, "127.0.0.1").body.toString(Charsets.UTF_8)).jsonObject
        ktCoord.close()
        ktStore.close()

        val ktGame = GameDefinitionLoader.load(wikiDir).game
        val ktCatalog = ContentLoader.load(wikiDir.resolve("data")).catalog
        val ktPages = GameWiki(ktGame, ktCatalog).pages()
        val ktImg = ImageIO.read(ByteArrayInputStream(ktPages.getValue("map-1.png")))
        val ktSearchIdx = ktPages.getValue("search-index.js").toString(Charsets.UTF_8)

        val stressArgs = arrayOf("--counts", "10,20", "--ticks", "5", "--aoi", "--cap", "8")
        val ktStressOpts = parseStressArgs(stressArgs)
        val ktCapLine = stressCapacityLine(listOf(StressStageResult(10, 4.0, 8.0, 12.0, 0, 20, 2048)))

        val ktValCode = validate(wikiDir.resolve("data"), false)
        val ktPlayCode = playabilityCommand(listOf(wikiDir), false, false)
        val ktParsedOpts = parseOptions(listOf("--game", "g", "--json", "--map", "1,2"))

        val req = buildJsonObject {
            put("phase4a3", buildJsonObject {
                put("adminDir", cppDir.toString())
                put("wikiDir", wikiDir.toString())
                put("toolDir", wikiDir.toString())
                put("stressArgs", buildJsonArray { stressArgs.forEach { add(kotlinx.serialization.json.JsonPrimitive(it)) } })
            })
        }

        val resp = json.parseToJsonElement(runOracle(oracle!!, req.toString())).jsonObject["phase4a3"]!!.jsonObject

        val cAdmin = resp["admin"]!!.jsonObject
        val cSt = cAdmin["statuses"]!!.jsonObject
        assertEquals(ktUnauth, cSt["unauth"]!!.jsonPrimitive.int)
        assertEquals(ktLockout, cSt["lockout"]!!.jsonPrimitive.int)
        assertEquals(ktStatusResp.status, cSt["status"]!!.jsonPrimitive.int)
        assertEquals(ktCreateAcc, cSt["createAcc"]!!.jsonPrimitive.int)
        assertEquals(ktCreateChar, cSt["createChar"]!!.jsonPrimitive.int)
        assertEquals(ktBadPut, cSt["badPut"]!!.jsonPrimitive.int)
        assertEquals(ktStatusJson["protocolVersion"]!!.jsonPrimitive.int, cAdmin["protocolVersion"]!!.jsonPrimitive.int)
        assertEquals(ktStatusJson["maps"]!!.jsonPrimitive.int, cAdmin["maps"]!!.jsonPrimitive.int)
        assertEquals(ktStatusJson["accounts"]!!.jsonPrimitive.int, cAdmin["accounts"]!!.jsonPrimitive.int)
        assertEquals(ktModsJson["modules"]!!.jsonArray.size, cAdmin["moduleCount"]!!.jsonPrimitive.int)
        assertEquals(ktSchemaStatus, cAdmin["schemaStatus"]!!.jsonPrimitive.int)
        assertEquals(ktLintStatus, cAdmin["lintStatus"]!!.jsonPrimitive.int)
        assertEquals(ktConJson["ok"]!!.jsonPrimitive.boolean, cAdmin["consoleOk"]!!.jsonPrimitive.boolean)
        assertEquals(ktPatchJson["applied"]!!.jsonPrimitive.boolean, cAdmin["patchApplied"]!!.jsonPrimitive.boolean)
        assertEquals(ktUndoJson["applied"]!!.jsonPrimitive.boolean, cAdmin["undoApplied"]!!.jsonPrimitive.boolean)

        val cWiki = resp["wiki"]!!.jsonObject
        assertEquals(ktPages.keys.sorted(), cWiki["files"]!!.jsonArray.map { it.jsonPrimitive.content }.sorted())
        assertEquals(ktImg.width, cWiki["mapW"]!!.jsonPrimitive.int)
        assertEquals(ktImg.height, cWiki["mapH"]!!.jsonPrimitive.int)
        assertEquals(ktSearchIdx, cWiki["searchIndex"]!!.jsonPrimitive.content)

        val cStress = resp["stress"]!!.jsonObject
        assertEquals(ktStressOpts.counts, cStress["counts"]!!.jsonArray.map { it.jsonPrimitive.int })
        assertEquals(ktStressOpts.ticksPerStage, cStress["ticks"]!!.jsonPrimitive.int)
        assertEquals(ktStressOpts.aoi, cStress["aoi"]!!.jsonPrimitive.boolean)
        assertEquals(ktStressOpts.maxVisiblePlayers, cStress["cap"]!!.jsonPrimitive.int)
        assertEquals(ktCapLine, cStress["capacityLine"]!!.jsonPrimitive.content)

        val cTool = resp["tool"]!!.jsonObject
        assertEquals(ktValCode, cTool["validateCode"]!!.jsonPrimitive.int)
        assertEquals(ktPlayCode, cTool["playabilityCode"]!!.jsonPrimitive.int)
        assertTrue(ktParsedOpts.keys == cTool["options"]!!.jsonObject.keys)
        ktParsedOpts.forEach { (k, v) -> assertEquals(v, cTool["options"]!!.jsonObject[k]!!.jsonPrimitive.content) }
    }
}
