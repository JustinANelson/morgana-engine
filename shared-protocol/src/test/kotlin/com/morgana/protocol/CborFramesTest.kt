package com.morgana.protocol

import com.morgana.domain.map.MapDefinition
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonElement
import org.junit.jupiter.api.Assertions.assertArrayEquals
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** `cbor_frames`: the JSON wire tree written as CBOR, so any CBOR reader (the C++ client's) reads the same packet. */
class CborFramesTest {
    private fun roundTrip(p: ServerPacket): ServerPacket = PacketCodec.decodeServerCborFrame(PacketCodec.encodeServerCborFrame(p))

    @Test
    fun `packets survive a CBOR frame unchanged`() {
        val packets = listOf(
            ServerPacket.EntityMoves(
                npcs = listOf(ServerPacket.NpcMoved("npc-3-7", 4, 5, Direction.DOWN, subPixel = true, pixelX = 128f, pixelY = 155.7f, wanderX = -4, wanderY = 5)),
                players = listOf(ServerPacket.PlayerMoved("char-1", WorldPosition(3, 20, 38, direction = Direction.UP_LEFT)))
            ),
            ServerPacket.Pong(clientTimestampMs = 1_734_000_000_123L, serverTick = 99),
            ServerPacket.AuthResult(false, "Protocol mismatch: ünïcode ✓", serverProtocolVersion = PROTOCOL_VERSION),
            ServerPacket.MapDefinitionUpdated(MapDefinition(id = 7, name = "Field", width = 40, height = 30))
        )
        for (p in packets) assertEquals(p, roundTrip(p))
    }

    @Test
    fun `the CBOR tree is exactly the JSON tree`() {
        val p = ServerPacket.MapDefinitionUpdated(MapDefinition(id = 7, name = "Field", width = 40, height = 30))
        val fromJson: JsonElement = Json.parseToJsonElement(PacketCodec.encodeServerJson(p))
        assertEquals(fromJson, JsonCbor.decode(PacketCodec.encodeServerCborFrame(p)))
    }

    @Test
    fun `the fast transcoder reads the same tree as the JSON parser`() {
        val texts = listOf(
            """{"pkt":"s_chat","text":"quote \" back\\slash \n tab\t \u00e9 \ud83d\ude00 ✓ ünï","empty":""}""",
            """[0,-1,23,24,255,256,65535,65536,4294967296,-4294967297,9223372036854775807,-9223372036854775808]""",
            """{"f":1.5,"g":-0.25,"h":1.0E10,"i":155.7,"nested":{"a":[],"b":{},"c":[[1],[2,{"d":null}]]},"t":true,"u":false}""",
            """ { "spaced" : [ 1 , 2 ] } """
        )
        for (text in texts) assertEquals(Json.parseToJsonElement(text), JsonCbor.decode(JsonCbor.transcode(text)), text)
        // a definite-length frame and a transcoded one decode alike
        val p = ServerPacket.Pong(clientTimestampMs = 5L, serverTick = 9)
        val text = PacketCodec.encodeServerJson(p)
        assertEquals(JsonCbor.decode(JsonCbor.encode(Json.parseToJsonElement(text))), JsonCbor.decode(PacketCodec.cborFrameOf(text)))
    }

    @Test
    fun `known encodings match RFC 8949`() {
        fun enc(json: String) = JsonCbor.encode(Json.parseToJsonElement(json)).joinToString(" ") { "%02x".format(it) }
        assertEquals("a1 61 61 01", enc("""{"a":1}"""))
        assertEquals("83 00 20 18 64", enc("[0,-1,100]"))
        assertEquals("19 03 e8", enc("1000"))
        assertEquals("f5 f4 f6".split(" ").size, enc("[true,false,null]").split(" ").size - 1)
        assertEquals("fb 3f f8 00 00 00 00 00 00", enc("1.5"))
        assertArrayEquals(byteArrayOf(0x63, 'p'.code.toByte(), 'k'.code.toByte(), 't'.code.toByte()), JsonCbor.encode(Json.parseToJsonElement("\"pkt\"")))
    }

    @Test
    fun `a busy tick's move batch is smaller as CBOR than as JSON`() {
        val p = ServerPacket.EntityMoves(
            npcs = List(40) { ServerPacket.NpcMoved("npc-3-$it", 10 + it, 20 + it % 7, Direction.entries[it % 8], subPixel = true, pixelX = 320f + it * 1.25f, pixelY = 640.5f - it) },
            players = List(25) { ServerPacket.PlayerMoved("char-$it", WorldPosition(3, 30 + it, 40 - it % 5, direction = Direction.entries[it % 8])) }
        )
        val json = PacketCodec.encodeServerJson(p).toByteArray(Charsets.UTF_8).size
        val cbor = PacketCodec.encodeServerCborFrame(p).size
        println("move batch: JSON $json bytes, CBOR $cbor bytes")
        assertTrue(cbor * 10 < json * 9, "CBOR $cbor bytes vs JSON $json bytes")
    }
}
