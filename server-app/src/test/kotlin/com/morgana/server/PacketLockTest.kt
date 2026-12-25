package com.morgana.server

import com.morgana.domain.game.CompiledGame
import com.morgana.domain.sim.WorldSimulation
import com.morgana.persistence.GameDefinitionLoader
import com.morgana.persistence.GameScaffolder
import com.morgana.persistence.MorganaDataStore
import com.morgana.protocol.ClientPacket
import com.morgana.protocol.PROTOCOL_VERSION
import com.morgana.protocol.PartyActionType
import com.morgana.protocol.ProtocolCapabilities
import com.morgana.protocol.ServerPacket
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertNotNull
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Path

/**
 * Packets arrive on Netty's I/O threads while the tick thread steps the same simulation, so they must wait for the coordinator
 * lock. The lock was once lost in a refactor, and two players joining the arena queue together then broke every later tick.
 */
class PacketLockTest {
    private class Fake(override val sessionId: String) : ClientSession {
        @Volatile override var characterId: String? = null
        override fun send(packet: ServerPacket) {}
        override fun close(reason: String) {}
    }

    private fun coordinator(dir: Path): MorganaWorldCoordinator {
        GameScaffolder.scaffold(dir, "Lock Test")
        return MorganaWorldCoordinator(
            MorganaDataStore(dir), simulation = WorldSimulation(game = CompiledGame.compile(GameDefinitionLoader.load(dir).game.definition)),
            ownerPolicy = OwnerPolicy(dir) { null }, packetLimits = PacketLimitSettings(enabled = false)
        )
    }

    private fun login(name: String) =
        ClientPacket.Authenticate(name, "pw", true, 1, protocolVersion = PROTOCOL_VERSION, capabilities = ProtocolCapabilities.DEFAULT_CLIENT_CAPABILITIES)

    private fun join(c: MorganaWorldCoordinator, name: String): Fake =
        Fake("s-$name").also { c.onSessionConnected(it); c.handleClientPacketOffLock(it, login(name)) }

    /** Runs [send] on another thread while this one holds the lock; [whileHeld] checks the world once that thread is stuck on it. */
    private fun sendWhileLocked(c: MorganaWorldCoordinator, send: () -> Unit, whileHeld: () -> Unit) {
        val network = Thread(send, "fake-netty").apply { isDaemon = true }
        synchronized(c) {
            network.start()
            val deadline = System.nanoTime() + 10_000_000_000L
            while (network.state != Thread.State.BLOCKED && network.isAlive && System.nanoTime() < deadline) Thread.sleep(1)
            assertEquals(Thread.State.BLOCKED, network.state, "the packet waits for the lock")
            whileHeld()
        }
        network.join(10_000)
        assertFalse(network.isAlive, "the packet is applied once the lock is free")
    }

    @Test
    fun `a packet from the network waits for the coordinator lock`(@TempDir dir: Path) {
        val c = coordinator(dir)
        val lead = join(c, "lead")
        val second = join(c, "second").characterId!!
        val invite = ClientPacket.PartyAction(PartyActionType.INVITE, "second")
        sendWhileLocked(c, { c.handleClientPacketOffLock(lead, invite) }) { assertNull(c.simulation.pendingPartyInvites[second]) }
        assertNotNull(c.simulation.pendingPartyInvites[second])
    }

    @Test
    fun `an in-process packet waits for the coordinator lock`(@TempDir dir: Path) {
        val c = coordinator(dir)
        val lead = join(c, "lead")
        val second = join(c, "second").characterId!!
        val invite = ClientPacket.PartyAction(PartyActionType.INVITE, "second")
        sendWhileLocked(c, { c.handleClientPacket(lead, invite) }) { assertNull(c.simulation.pendingPartyInvites[second]) }
        assertNotNull(c.simulation.pendingPartyInvites[second])
    }

    @Test
    fun `a login waits for the coordinator lock`(@TempDir dir: Path) {
        val c = coordinator(dir)
        val session = Fake("s-late").also { c.onSessionConnected(it) }
        sendWhileLocked(c, { c.handleClientPacketOffLock(session, login("late")) }) { assertNull(session.characterId) }
        assertNotNull(session.characterId)
    }
}
