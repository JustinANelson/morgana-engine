package com.morgana.server

import com.morgana.domain.explore.WorldMapTerrain
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapLayer
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.map.TilePlacement
import com.morgana.domain.spatial.Direction
import com.morgana.persistence.GameScaffolder
import com.morgana.persistence.MorganaDataStore
import com.morgana.protocol.ClientPacket
import com.morgana.protocol.PROTOCOL_VERSION
import com.morgana.protocol.ProtocolCapabilities
import com.morgana.protocol.ServerPacket
import com.morgana.protocol.realms.AssetKind
import com.morgana.server.assets.ArtCheck
import com.morgana.server.assets.GameAssets
import com.morgana.server.moderation.SanctionKind
import java.io.File
import java.nio.file.Files
import java.nio.file.Path
import java.time.Clock
import java.time.Instant
import java.time.ZoneOffset
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonNull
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
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir

class CppPhase4a2DifferentialTest {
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

    private fun minimalPng(w: Int, h: Int): ByteArray {
        val out = java.io.ByteArrayOutputStream()
        fun be32(v: Int) {
            out.write((v ushr 24) and 0xFF); out.write((v ushr 16) and 0xFF)
            out.write((v ushr 8) and 0xFF); out.write(v and 0xFF)
        }
        fun chunk(tag: String, data: ByteArray) {
            be32(data.size); out.write(tag.toByteArray(Charsets.US_ASCII)); out.write(data); be32(0)
        }
        out.write(byteArrayOf(0x89.toByte(), 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A))
        val ihdr = java.io.ByteArrayOutputStream()
        ihdr.write((w ushr 24) and 0xFF); ihdr.write((w ushr 16) and 0xFF); ihdr.write((w ushr 8) and 0xFF); ihdr.write(w and 0xFF)
        ihdr.write((h ushr 24) and 0xFF); ihdr.write((h ushr 16) and 0xFF); ihdr.write((h ushr 8) and 0xFF); ihdr.write(h and 0xFF)
        ihdr.write(byteArrayOf(8, 6, 0, 0, 0))
        chunk("IHDR", ihdr.toByteArray())
        chunk("IDAT", byteArrayOf(0x78, 0x9C.toByte(), 0x03, 0x00, 0x00, 0x00, 0x00, 0x01))
        chunk("IEND", ByteArray(0))
        return out.toByteArray()
    }

    private class FakeSession(override val sessionId: String, override val isLoopback: Boolean) : ClientSession {
        override var characterId: String? = null
        val sent = mutableListOf<ServerPacket>()
        override fun send(packet: ServerPacket) { sent += packet }
        override fun close(reason: String) {}
    }

    @Test
    fun `Slice 4A2 WorldMapTerrain, GameAssets, ArtCheck, and MorganaWorldCoordinator match C++20`(
        @TempDir tmp: Path
    ) {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        val map = MapDefinition(
            id = 1,
            name = "Terrain",
            width = 5,
            height = 5,
            cells = List(25) { i ->
                when (i) {
                    0 -> MapCell(layers = mapOf(MapLayer.GROUND to TilePlacement(1, 3, 0)))
                    1 -> MapCell(attribute = TileAttribute.Blocked)
                    2 -> MapCell(attribute = TileAttribute.Warp(1, 1, 1))
                    else -> MapCell()
                }
            }
        )
        val ktThumb = WorldMapTerrain.thumbnail(map)

        val shapeCases = listOf(
            Triple(AssetKind.TILESET, 64, 64),
            Triple(AssetKind.TILESET, 30, 32),
            Triple(AssetKind.SPRITE, 96, 128),
            Triple(AssetKind.ICON, 32, 32),
            Triple(AssetKind.ICON, 32, 16)
        )

        val assetGame = tmp.resolve("assetGame")
        GameScaffolder.scaffold(assetGame, "AssetsParity")
        val iconFile = assetGame.resolve("assets/icons/99.png")
        Files.createDirectories(iconFile.parent)
        Files.write(iconFile, minimalPng(32, 32))
        val ktScan = GameAssets.scan(assetGame, "assetsparity")
        val ktArtCheck = ArtCheck.check(assetGame, "assetsparity")

        val ktCoordDir = tmp.resolve("ktCoord")
        val cppCoordDir = tmp.resolve("cppCoord")
        GameScaffolder.scaffold(ktCoordDir, "CoordParity")
        GameScaffolder.scaffold(cppCoordDir, "CoordParity")

        val fixedClock = Clock.fixed(Instant.ofEpochMilli(1_700_000_000_000L), ZoneOffset.UTC)
        val ktStore = MorganaDataStore(ktCoordDir)
        val ktCoord = MorganaWorldCoordinator(ktStore, wallClock = fixedClock)
        val s1 = FakeSession("s1", true)
        val s2 = FakeSession("s2", false)
        ktCoord.onSessionConnected(s1)
        ktCoord.onSessionConnected(s2)
        ktCoord.handleClientPacket(s1, ClientPacket.Authenticate("Alice", "pw1234", protocolVersion = PROTOCOL_VERSION, capabilities = ProtocolCapabilities.DEFAULT_CLIENT_CAPABILITIES))
        ktCoord.handleClientPacket(s2, ClientPacket.Authenticate("Bob", "pw1234", protocolVersion = PROTOCOL_VERSION, capabilities = ProtocolCapabilities.DEFAULT_CLIENT_CAPABILITIES))
        ktCoord.handleClientPacket(s1, ClientPacket.MoveInput(Direction.RIGHT, seq = 1))
        ktCoord.stepServerTick()
        ktCoord.stepServerTick()
        ktCoord.handleClientPacket(s1, ClientPacket.AdminSlashCommand("/w Bob hi"))
        ktCoord.handleClientPacket(s1, ClientPacket.AdminSlashCommand("/mute Bob 5m test"))
        val ktCatalog = ktCoord.buildCatalogDto()
        val ktAlice = ktCoord.simulation.players.getValue(s1.characterId!!)
        val ktBob = ktCoord.simulation.players.getValue(s2.characterId!!)
        val ktBobMuted = ktCoord.moderation.active(SanctionKind.MUTE, ktBob.accountId) != null
        val ktTick = ktCoord.simulation.currentTick
        val ktOnline = ktCoord.onlineCount
        ktCoord.close()
        ktStore.close()

        val req = buildJsonObject {
            put("phase4a2", buildJsonObject {
                put("terrain", json.encodeToJsonElement(MapDefinition.serializer(), map))
                put("shapeChecks", buildJsonArray {
                    shapeCases.forEach { (k, w, h) ->
                        add(buildJsonObject {
                            put("kind", k.name)
                            put("w", w)
                            put("h", h)
                            put("tileArtSize", 32)
                        })
                    }
                })
                put("assetScanDir", assetGame.toString())
                put("gameId", "assetsparity")
                put("coordDir", cppCoordDir.toString())
            })
        }

        val resp = json.parseToJsonElement(runOracle(oracle!!, req.toString())).jsonObject["phase4a2"]!!.jsonObject

        val cppThumb = resp["terrain"]!!.jsonObject
        assertEquals(ktThumb.scale, cppThumb["scale"]!!.jsonPrimitive.int)
        assertEquals(ktThumb.cols, cppThumb["cols"]!!.jsonPrimitive.int)
        assertEquals(ktThumb.rows, cppThumb["rows"]!!.jsonPrimitive.int)
        assertEquals(ktThumb.cells, cppThumb["cells"]!!.jsonPrimitive.content)

        val cppShapes = resp["shapeChecks"]!!.jsonArray
        shapeCases.forEachIndexed { idx, (k, w, h) ->
            val ktProb = GameAssets.shapeProblem(k, w, h, null, 32)
            if (ktProb == null) assertTrue(cppShapes[idx] is JsonNull)
            else assertEquals(ktProb, cppShapes[idx].jsonPrimitive.content)
        }

        val cppScan = resp["assetScan"]!!.jsonObject
        assertEquals(ktScan.manifest.assets.keys.toList(), cppScan["paths"]!!.jsonArray.map { it.jsonPrimitive.content })
        assertEquals(ktScan.errors.size, cppScan["errorCount"]!!.jsonPrimitive.int)
        assertEquals(ktArtCheck.isClean, cppScan["artClean"]!!.jsonPrimitive.boolean)
        assertEquals(ktArtCheck.warnings.size, cppScan["warningCount"]!!.jsonPrimitive.int)

        val cppCoord = resp["coord"]!!.jsonObject
        assertEquals(ktOnline, cppCoord["onlineCount"]!!.jsonPrimitive.int)
        assertEquals(ktCatalog.maps.size, cppCoord["maps"]!!.jsonPrimitive.int)
        assertEquals(ktCatalog.classes.size, cppCoord["classes"]!!.jsonPrimitive.int)
        assertEquals(ktCatalog.items.size, cppCoord["items"]!!.jsonPrimitive.int)
        assertEquals(ktAlice.position.mapId, cppCoord["aliceMap"]!!.jsonPrimitive.int)
        assertEquals(ktAlice.position.tileX, cppCoord["aliceX"]!!.jsonPrimitive.int)
        assertEquals(ktAlice.position.tileY, cppCoord["aliceY"]!!.jsonPrimitive.int)
        assertEquals(ktBobMuted, cppCoord["bobMuted"]!!.jsonPrimitive.boolean)
        assertEquals(ktTick, cppCoord["tick"]!!.jsonPrimitive.long)
    }
}
