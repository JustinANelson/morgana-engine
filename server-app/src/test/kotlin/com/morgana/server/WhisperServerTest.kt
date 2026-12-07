package com.morgana.server

import com.morgana.persistence.MorganaDataStore
import com.morgana.protocol.ChatChannel
import com.morgana.protocol.ClientPacket
import com.morgana.protocol.IgnoreActionType
import com.morgana.protocol.PROTOCOL_VERSION
import com.morgana.protocol.ServerPacket
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Path

/** `/w <name> <text>` and `/r <text>`: whispers between online characters. */
class WhisperServerTest {
    private class FakeSession(override val sessionId: String) : ClientSession {
        override var characterId: String? = null
        val outbox = mutableListOf<ServerPacket>()
        override fun send(packet: ServerPacket) { outbox += packet }
        override fun close(reason: String) {}
        fun whispers() = outbox.filterIsInstance<ServerPacket.ChatBroadcast>().filter { it.channel == ChatChannel.WHISPER }.map { it.senderName + ": " + it.message }
        fun system() = outbox.filterIsInstance<ServerPacket.ChatBroadcast>().filter { it.channel == ChatChannel.SYSTEM }.map { it.message }
    }

    private fun login(c: MorganaWorldCoordinator, name: String): FakeSession {
        val s = FakeSession("s-$name")
        c.onSessionConnected(s)
        c.handleClientPacket(s, ClientPacket.Authenticate(name, "pw", true, 1, protocolVersion = PROTOCOL_VERSION))
        return s
    }

    private fun MorganaWorldCoordinator.say(s: FakeSession, line: String) = handleClientPacket(s, ClientPacket.SendChat(ChatChannel.MAP, line))

    @Test
    fun `a whisper reaches only its target, and a reply goes back to the last whisperer`(@TempDir dir: Path) {
        val c = MorganaWorldCoordinator(MorganaDataStore(dir), ownerPolicy = OwnerPolicy(dir) { null })
        val a = login(c, "Alpha")
        val b = login(c, "Bravo")
        val d = login(c, "Delta")

        c.say(a, "/w bravo meet at the gate")
        assertEquals(listOf("From Alpha: meet at the gate"), b.whispers())
        assertEquals(listOf("To Bravo: meet at the gate"), a.whispers())
        assertTrue(d.whispers().isEmpty(), "nobody else hears it")

        c.say(b, "/r on my way")
        assertEquals(listOf("From Alpha: meet at the gate", "To Alpha: on my way"), b.whispers())
        assertEquals("From Bravo: on my way", a.whispers().last())

        c.say(d, "/r hello?")
        assertTrue(d.system().any { it.contains("Nobody has whispered") })
        c.say(d, "/tell Zulu hi")
        assertTrue(d.system().any { it.contains("No player named \"Zulu\"") })
        c.say(d, "/w Bravo")
        assertTrue(d.system().any { it.contains("Usage: /w") })

        c.handleClientPacket(b, ClientPacket.IgnoreAction(IgnoreActionType.ADD, "Delta"))
        c.say(d, "/w Bravo psst")
        assertTrue(b.whispers().none { it.startsWith("From Delta") }, "an ignored sender is not delivered")
    }
}
