package com.morgana.protocol

import com.morgana.domain.event.EventCommand
import com.morgana.domain.event.EventDefinition
import com.morgana.domain.event.EventPage
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.MovementMode
import com.morgana.domain.spatial.WorldPosition
import java.io.File
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.boolean
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test

class CppPhase3a2DifferentialTest {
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

    private fun ByteArray.toHex(): String = joinToString("") { "%02x".format(it) }

    @Test
    fun `ClientPacket and ServerPacket JSON and CBOR frames match C++20 PacketCodec`() {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        val sampleMap = MapDefinition(
            id = 5,
            name = "Wire Test",
            width = 6,
            height = 5,
            cells = List(30) { if (it in 7..9) MapCell(attribute = TileAttribute.Blocked) else MapCell() }
        )

        val clientPackets: List<ClientPacket> = listOf(
            ClientPacket.Authenticate(
                username = "aria",
                password = "pw",
                protocolVersion = PROTOCOL_VERSION
            ),
            ClientPacket.MoveInput(
                direction = Direction.RIGHT,
                mode = MovementMode.SUB_TILE,
                deltaPixelsX = 4.5f,
                deltaPixelsY = -2.0f,
                seq = 7
            ),
            ClientPacket.SaveMapDefinition(sampleMap),
            ClientPacket.SaveEventDefinition(
                EventDefinition(
                    id = 3,
                    name = "Greet",
                    pages = listOf(EventPage(commands = listOf(EventCommand.ShowMessage(text = "Hello"))))
                )
            ),
            ClientPacket.CreateCharacter(name = "Aria", classId = 1, spriteId = 2)
        )

        val serverPackets: List<ServerPacket> = listOf(
            ServerPacket.AuthResult(success = true, message = "OK", serverTick = 123L),
            ServerPacket.MapStateSnapshot(activeMap = sampleMap, serverTick = 99L),
            ServerPacket.EntityMoves(
                npcs = listOf(ServerPacket.NpcMoved(instanceId = "n1", tileX = 3, tileY = 4, direction = Direction.LEFT)),
                players = listOf(ServerPacket.PlayerMoved(characterId = "p1", position = WorldPosition(mapId = 5, tileX = 2, tileY = 2)))
            ),
            ServerPacket.ChatBroadcast(channel = ChatChannel.GLOBAL, senderName = "Aria", message = "Hi!"),
            ServerPacket.FloatingText(mapId = 5, tileX = 1, tileY = 2, text = "+25", category = FloatingTextCategory.HEAL),
            ServerPacket.ContentCatalogUpdated(catalog = WorldContentCatalogDto()),
            ServerPacket.SwarmSnapshotPacket(
                mapId = 5,
                entities = listOf(ServerPacket.SwarmEntityDto(id = 1, kind = "bat", spriteId = 9, x = 1.5f, y = 2.5f, hp = 10, maxHp = 12))
            )
        )

        val clientJsonList = clientPackets.map { PacketCodec.encodeClientJson(it) } +
            """{"pkt":"c_future_pkt","x":1}"""
        val serverJsonList = serverPackets.map { PacketCodec.encodeServerJson(it) } +
            """{"pkt":"s_future_pkt","y":2}"""

        val payload = buildJsonObject {
            put("phase3a2", buildJsonObject {
                put("clientPackets", JsonArray(clientJsonList.map { JsonPrimitive(it) }))
                put("serverPackets", JsonArray(serverJsonList.map { JsonPrimitive(it) }))
            })
        }.toString()

        val result = json.parseToJsonElement(runOracle(oracle!!, payload)).jsonObject["phase3a2"]!!.jsonObject
        val cRes = result["clientPackets"]!!.jsonArray
        val sRes = result["serverPackets"]!!.jsonArray

        assertEquals(clientJsonList.size, cRes.size)
        for (i in clientPackets.indices) {
            val entry = cRes[i].jsonObject
            assertTrue(entry["cborRoundTripOk"]!!.jsonPrimitive.boolean, "client CBOR round-trip failed at $i")
            val redecoded = PacketCodec.decodeClientJson(entry["json"]!!.jsonPrimitive.content)
            assertEquals(clientPackets[i], redecoded, "client packet mismatch at $i")
        }
        val cUnknown = cRes.last().jsonObject
        assertEquals("c_unknown", cUnknown["pktType"]!!.jsonPrimitive.content)
        assertTrue(cUnknown["cborRoundTripOk"]!!.jsonPrimitive.boolean)

        assertEquals(serverJsonList.size, sRes.size)
        for (i in serverPackets.indices) {
            val entry = sRes[i].jsonObject
            assertTrue(entry["cborFrameRoundTripOk"]!!.jsonPrimitive.boolean, "server CBOR frame round-trip failed at $i")
            val cppJson = entry["json"]!!.jsonPrimitive.content
            val redecoded = PacketCodec.decodeServerJson(cppJson)
            assertEquals(serverPackets[i], redecoded, "server packet mismatch at $i")
            // Check CBOR frame decoded by Kotlin produces the exact same packet.
            val frameHex = entry["cborFrameHex"]!!.jsonPrimitive.content
            val frameBytes = frameHex.chunked(2).map { it.toInt(16).toByte() }.toByteArray()
            assertEquals(serverPackets[i], PacketCodec.decodeServerCborFrame(frameBytes), "server CBOR frame mismatch at $i")
            // Confirm default omission parity for gameplay packets vs AuthResult / ContentCatalogUpdated.
            val kotlinTree = json.parseToJsonElement(PacketCodec.encodeServerJson(serverPackets[i])).jsonObject
            val cppTree = json.parseToJsonElement(cppJson).jsonObject
            assertEquals(kotlinTree.keys, cppTree.keys, "server wire keys mismatch at $i")
        }
        val sUnknown = sRes.last().jsonObject
        val sUnknownDec = PacketCodec.decodeServerJson(sUnknown["json"]!!.jsonPrimitive.content)
        assertTrue(sUnknownDec is ServerPacket.Unknown)
        assertEquals("s_future_pkt", (sUnknownDec as ServerPacket.Unknown).rawType)
        assertEquals(
            JsonCbor.decode(sUnknown["cborFrameHex"]!!.jsonPrimitive.content.chunked(2).map { it.toInt(16).toByte() }.toByteArray()),
            json.parseToJsonElement(sUnknown["json"]!!.jsonPrimitive.content)
        )
    }
}
