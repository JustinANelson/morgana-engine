package com.morgana.server

import com.morgana.protocol.ClientPacket
import com.morgana.protocol.PROTOCOL_VERSION
import com.morgana.protocol.PacketCodec
import com.morgana.protocol.ServerPacket
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNotNull
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.net.URI
import java.net.http.HttpClient
import java.net.http.WebSocket
import java.nio.file.Path
import java.util.concurrent.CompletionStage
import java.util.concurrent.LinkedBlockingQueue
import java.util.concurrent.TimeUnit

/** The browser transport: the same JSON packets as raw TCP, carried one per WebSocket text frame. */
class WebSocketTransportTest {

    private class Collector : WebSocket.Listener {
        val messages = LinkedBlockingQueue<String>()
        private val partial = StringBuilder()

        override fun onText(ws: WebSocket, data: CharSequence, last: Boolean): CompletionStage<*>? {
            partial.append(data)
            if (last) {
                messages.add(partial.toString())
                partial.setLength(0)
            }
            ws.request(1)
            return null
        }
    }

    private fun connect(port: Int, collector: Collector): WebSocket =
        HttpClient.newHttpClient().newWebSocketBuilder()
            .buildAsync(URI.create("ws://127.0.0.1:$port/"), collector)
            .get(5, TimeUnit.SECONDS)

    @Test
    fun `a WebSocket client can log in and receive server packets`(@TempDir dir: Path) {
        MorganaServerRuntime.start(dir, port = 0, watchContent = false, webSocketPort = 0).use { server ->
            val wsPort = server.webSocketPort!!
            val collector = Collector()
            val ws = connect(wsPort, collector)
            ws.sendText(
                PacketCodec.encodeClientJson(ClientPacket.Authenticate("WebPlayer", "pw", true, 1, protocolVersion = PROTOCOL_VERSION)),
                true
            ).get(5, TimeUnit.SECONDS)

            var auth: ServerPacket.AuthResult? = null
            val deadline = System.currentTimeMillis() + 5000
            while (auth == null && System.currentTimeMillis() < deadline) {
                val msg = collector.messages.poll(100, TimeUnit.MILLISECONDS) ?: continue
                auth = PacketCodec.decodeServerJson(msg) as? ServerPacket.AuthResult
            }
            assertNotNull(auth, "login answered over WebSocket")
            assertTrue(auth!!.success)
            ws.sendClose(WebSocket.NORMAL_CLOSURE, "done").get(5, TimeUnit.SECONDS)
        }
    }

    /** Collects binary frames (CBOR) and counts text frames, which a CBOR session must no longer get after login. */
    private class BinaryCollector : WebSocket.Listener {
        val frames = LinkedBlockingQueue<ByteArray>()
        @Volatile var textFrames = 0
        private val partial = java.io.ByteArrayOutputStream()
        override fun onBinary(ws: WebSocket, data: java.nio.ByteBuffer, last: Boolean): CompletionStage<*>? {
            val chunk = ByteArray(data.remaining()).also { data.get(it) }
            partial.write(chunk)
            if (last) {
                frames.add(partial.toByteArray())
                partial.reset()
            }
            ws.request(1)
            return null
        }
        override fun onText(ws: WebSocket, data: CharSequence, last: Boolean): CompletionStage<*>? {
            if (last) textFrames++
            ws.request(1)
            return null
        }
    }

    @Test
    fun `a client that asks for cbor_frames gets binary CBOR frames after login`(@TempDir dir: Path) {
        MorganaServerRuntime.start(dir, port = 0, watchContent = false, webSocketPort = 0).use { server ->
            val collector = BinaryCollector()
            val ws = HttpClient.newHttpClient().newWebSocketBuilder()
                .buildAsync(URI.create("ws://127.0.0.1:${server.webSocketPort}/"), collector)
                .get(5, TimeUnit.SECONDS)
            ws.sendText(
                PacketCodec.encodeClientJson(
                    ClientPacket.Authenticate(
                        "CborPlayer", "pw", true, 1, protocolVersion = PROTOCOL_VERSION,
                        capabilities = com.morgana.protocol.ProtocolCapabilities.DEFAULT_CLIENT_CAPABILITIES + com.morgana.protocol.ProtocolCapabilities.CBOR_FRAMES
                    )
                ),
                true
            ).get(5, TimeUnit.SECONDS)
            val packets = mutableListOf<ServerPacket>()
            val deadline = System.currentTimeMillis() + 5000
            while (packets.none { it is ServerPacket.MapStateSnapshot } && System.currentTimeMillis() < deadline) {
                val frame = collector.frames.poll(100, TimeUnit.MILLISECONDS) ?: continue
                packets += PacketCodec.decodeServerCborFrame(frame)
            }
            val auth = packets.filterIsInstance<ServerPacket.AuthResult>().firstOrNull()
            assertNotNull(auth, "login answered in a CBOR frame")
            assertTrue(auth!!.success)
            assertTrue(packets.any { it is ServerPacket.MapStateSnapshot }, "the map snapshot arrives as CBOR too")
            assertEquals(0, collector.textFrames, "no JSON text once the client asked for CBOR")
            ws.sendClose(WebSocket.NORMAL_CLOSURE, "done").get(5, TimeUnit.SECONDS)
        }
    }

    @Test
    fun `WebSocket is off unless a port is given`(@TempDir dir: Path) {
        MorganaServerRuntime.start(dir, port = 0, watchContent = false, webSocketPort = null).use { server ->
            assertNull(server.webSocketPort)
            assertEquals(true, server.port > 0)
        }
    }
}
