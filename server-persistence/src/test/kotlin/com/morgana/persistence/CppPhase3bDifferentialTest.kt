package com.morgana.persistence

import com.morgana.domain.entity.AccountDocument
import com.morgana.domain.game.ScheduleDefinition
import com.morgana.domain.game.ScheduleKind
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapLayer
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.map.TilePlacement
import java.io.File
import java.nio.file.Files
import java.nio.file.Path
import java.security.MessageDigest
import java.time.Instant
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.boolean
import kotlinx.serialization.json.buildJsonArray
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.int
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlinx.serialization.json.long
import kotlinx.serialization.json.put
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir

class CppPhase3bDifferentialTest {
    private val json = Json { encodeDefaults = true; ignoreUnknownKeys = true; classDiscriminator = "_type" }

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

    private fun sha256Hex(raw: String): String =
        MessageDigest.getInstance("SHA-256").digest(raw.toByteArray(Charsets.UTF_8))
            .joinToString("") { "%02x".format(it) }

    @Test
    fun `PasswordHasher, AddressRange, MapFile, Tiled, ScheduleCalendar, BlankGame, WorldPack, SQLite, and ServerConfig match C++20`(
        @TempDir tmp: Path
    ) {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        val ktHash = PasswordHasher.hash("hunter2")
        val legacyHash = sha256Hex("hunter2")

        val addrCases = listOf(
            Triple("10.0.0.0/8", "10.12.34.56", true),
            Triple("10.0.0.0/8", "192.168.1.1", false),
            Triple("10.0.0.0/8", "::ffff:10.1.2.3", true),
            Triple("2001:db8::/32", "2001:db8:abcd::1", true),
            Triple("2001:db8::/32", "2001:db9::1", false),
            Triple("example.com", "10.0.0.1", null)
        )

        val map = MapDefinition(
            id = 4,
            name = "Parity Map",
            width = 6,
            height = 5,
            cells = List(30) { idx ->
                when (idx) {
                    1 -> MapCell(layers = mapOf(MapLayer.GROUND to TilePlacement(tilesetId = 1, srcTileX = 2, srcTileY = 3)))
                    2 -> MapCell(attribute = TileAttribute.Blocked, extraAttributes = listOf(TileAttribute.BankTile))
                    else -> MapCell()
                }
            }
        )
        val compactMapText = json.encodeToString(MapFileSerializer, map)

        val nySchedule = ScheduleDefinition(
            id = "raid",
            kind = ScheduleKind.WEEKLY,
            timezone = "America/New_York",
            dayOfWeek = "SATURDAY",
            time = "10:00"
        )
        val afterMs = Instant.parse("2026-03-01T00:00:00Z").toEpochMilli()
        val upToMs = Instant.parse("2026-03-20T00:00:00Z").toEpochMilli()

        val blankDir = listOf(File("../games/blank"), File("games/blank")).firstOrNull { it.isDirectory }
        require(blankDir != null) { "games/blank not found" }

        // Export a WorldPack zip from a scaffolded temp game (never mutating games/)
        val scaffoldDir = tmp.resolve("scaffold")
        GameScaffolder.scaffold(scaffoldDir, "Pack Test")
        val zipPath = tmp.resolve("pack.zip")
        val ktManifest = WorldPack.export(scaffoldDir.resolve("data"), zipPath, "Pack Test", "Parity", "Test")

        // Populate a SQLite DB via Kotlin JDBC and let C++ SQLite3 read it and query ix_username
        val dataDir = tmp.resolve("sqlite_data")
        MorganaDataStore(dataDir, PlayerDataBackend.SQLITE).use { store ->
            store.accounts.save(AccountDocument(id = "a1", username = "Aria", passwordHash = ktHash))
            store.accounts.save(AccountDocument(id = "a2", username = "Bob", passwordHash = ktHash))
        }
        val dbPath = dataDir.resolve(MorganaDataStore.PLAYER_DB_FILE)

        val cfgDir = tmp.resolve("cfg_bad")
        Files.createDirectories(cfgDir)
        Files.writeString(cfgDir.resolve(ServerConfig.FILE_NAME), """{"schemaVersion":1,"modules":{"bogus":false}}""")

        val payload = buildJsonObject {
            put("phase3b", buildJsonObject {
                put("passwordChecks", buildJsonArray {
                    add(buildJsonObject { put("raw", "hunter2"); put("stored", ktHash) })
                    add(buildJsonObject { put("raw", "wrong"); put("stored", ktHash) })
                    add(buildJsonObject { put("raw", "hunter2"); put("stored", legacyHash) })
                })
                put("hashForKotlin", "correct horse battery staple")
                put("addressChecks", buildJsonArray {
                    for ((range, addr, _) in addrCases) {
                        add(buildJsonObject { put("range", range); put("addr", addr) })
                    }
                })
                put("compactMapText", compactMapText)
                put("schedule", buildJsonObject {
                    put("def", json.encodeToJsonElement(ScheduleDefinition.serializer(), nySchedule))
                    put("afterMillis", afterMs)
                    put("upToMillis", upToMs)
                })
                put("blankGameDir", blankDir.absolutePath)
                put("worldPackZip", zipPath.toAbsolutePath().toString())
                put("sqlitePath", dbPath.toAbsolutePath().toString())
                put("serverConfigDir", cfgDir.toAbsolutePath().toString())
            })
        }.toString()

        val res = json.parseToJsonElement(runOracle(oracle!!, payload)).jsonObject["phase3b"]!!.jsonObject

        // PasswordHasher cross-verify
        val pwChecks = res["passwordChecks"]!!.jsonArray
        assertTrue(pwChecks[0].jsonObject["verified"]!!.jsonPrimitive.boolean)
        assertFalse(pwChecks[0].jsonObject["needsUpgrade"]!!.jsonPrimitive.boolean)
        assertFalse(pwChecks[1].jsonObject["verified"]!!.jsonPrimitive.boolean)
        assertTrue(pwChecks[2].jsonObject["verified"]!!.jsonPrimitive.boolean)
        assertTrue(pwChecks[2].jsonObject["needsUpgrade"]!!.jsonPrimitive.boolean)
        val cppHash = res["cppHash"]!!.jsonPrimitive.content
        assertTrue(PasswordHasher.verify("correct horse battery staple", cppHash))
        assertFalse(PasswordHasher.verify("nope", cppHash))
        assertFalse(PasswordHasher.needsUpgrade(cppHash))

        // AddressRange parity
        val addrRes = res["addressChecks"]!!.jsonArray
        for (i in addrCases.indices) {
            val expected = addrCases[i].third
            if (expected == null) {
                assertTrue(addrRes[i] is JsonNull, "expected null for ${addrCases[i].first}")
            } else {
                assertEquals(expected, addrRes[i].jsonPrimitive.boolean, "mismatch for ${addrCases[i]}")
            }
        }

        // MapFileSerializer + TiledMapConverter parity
        // Note: Tiled's morganaAttributes property carries only each cell's primary attribute (not extraAttributes).
        val redecodedMap = json.decodeFromString(MapFileSerializer, res["compactMapReencoded"]!!.jsonPrimitive.content)
        assertEquals(map, redecodedMap)
        val tiledExpected = map.copy(cells = map.cells.map { it.copy(extraAttributes = emptyList()) })
        assertEquals(tiledExpected, TiledMapConverter.importFromTiledJson(res["tiledJson"]!!.jsonPrimitive.content))

        // JavaTimeScheduleCalendar vs SystemScheduleCalendar DST parity
        val expectedOcc = JavaTimeScheduleCalendar.occurrences(nySchedule, afterMs, upToMs)
        val actualOcc = res["scheduleOccurrences"]!!.jsonArray.map { it.jsonPrimitive.long }
        assertEquals(expectedOcc, actualOcc)

        // games/blank loader parity
        assertEquals("blank", res["blankGameId"]!!.jsonPrimitive.content)
        assertEquals(1, res["blankMapCount"]!!.jsonPrimitive.int)
        assertTrue(res["blankValid"]!!.jsonPrimitive.boolean)

        // WorldPack zip cross-read
        val cppManifest = json.decodeFromJsonElement(WorldPackManifest.serializer(), res["worldPackManifest"]!!)
        assertEquals(ktManifest, cppManifest)

        // SQLite cross-read (Kotlin JDBC -> C++ SQLite3)
        assertEquals(listOf("Aria", "Bob"), res["sqliteAccounts"]!!.jsonArray.map { it.jsonPrimitive.content })
        assertEquals(1, res["sqliteIndexedCount"]!!.jsonPrimitive.int)

        // ServerConfig invalid module rejection
        assertFalse(res["serverConfigOk"]!!.jsonPrimitive.boolean)
    }
}
