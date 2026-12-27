package com.morgana.server.admin

import com.morgana.persistence.AccountRepository
import com.morgana.persistence.GameScaffolder
import com.morgana.persistence.MorganaDataStore
import com.morgana.protocol.ClientPacket
import com.morgana.protocol.PROTOCOL_VERSION
import com.morgana.protocol.ProtocolCapabilities
import com.morgana.protocol.ServerPacket
import com.morgana.server.ClientSession
import com.morgana.server.MorganaWorldCoordinator
import com.morgana.server.OwnerPolicy
import com.morgana.server.adminCreateAccount
import com.morgana.server.adminCreateCharacter
import com.morgana.server.adminDeleteAccount
import com.morgana.server.adminDeleteCharacter
import com.morgana.server.adminPlayers
import com.morgana.server.adminResetPassword
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Files
import java.nio.file.Path

class AdminAccountManagementTest {

    private class FakeSession(override val sessionId: String) : ClientSession {
        override var characterId: String? = null
        val sent = mutableListOf<ServerPacket>()
        var closedReason: String? = null
        override fun send(packet: ServerPacket) { sent += packet }
        override fun close(reason: String) { closedReason = reason }
    }

    @Test
    fun `adminDeleteAccount disconnects online characters, deletes characters and account, and refuses Owner`(@TempDir tmp: Path) {
        GameScaffolder.scaffold(tmp, "Admin Account Test")
        Files.writeString(tmp.resolve("owners.txt"), "Boss\n")
        val store = MorganaDataStore(tmp)
        val coordinator = MorganaWorldCoordinator(store, ownerPolicy = OwnerPolicy(tmp) { null })

        assertTrue(coordinator.adminCreateAccount("Boss", "secret", "test").ok)

        val session = FakeSession("s-alice")
        coordinator.onSessionConnected(session)
        coordinator.handleClientPacket(
            session,
            ClientPacket.Authenticate(
                "Alice",
                "secret",
                true,
                1,
                protocolVersion = PROTOCOL_VERSION,
                capabilities = ProtocolCapabilities.DEFAULT_CLIENT_CAPABILITIES
            )
        )
        assertEquals("Alice", coordinator.adminPlayers().single().name)

        // Owner account cannot be deleted via adminDeleteAccount
        val ownerRes = coordinator.adminDeleteAccount("Boss", "test")
        assertFalse(ownerRes.ok)
        assertTrue(store.accounts.findByUsername("Boss") != null)

        // Deleting Alice kicks her online session and removes both character and account
        val delRes = coordinator.adminDeleteAccount("Alice", "test")
        assertTrue(delRes.ok)
        assertEquals("Account deleted by operator.", session.closedReason)
        assertTrue(coordinator.adminPlayers().isEmpty())
        assertNull(store.accounts.findByUsername("Alice"))
        assertNull(store.characters.findByName("Alice"))
    }

    @Test
    fun `adminResetPassword updates password hash and rejects short passwords`(@TempDir tmp: Path) {
        GameScaffolder.scaffold(tmp, "Admin Password Test")
        val store = MorganaDataStore(tmp)
        val coordinator = MorganaWorldCoordinator(store, ownerPolicy = OwnerPolicy(tmp) { null })

        assertTrue(coordinator.adminCreateAccount("Bob", "oldpass", "test").ok)
        assertFalse(coordinator.adminResetPassword("Bob", "123", "test").ok)
        assertTrue(coordinator.adminResetPassword("Bob", "newpass123", "test").ok)

        val acc = store.accounts.findByUsername("Bob")!!
        assertTrue(AccountRepository.verifyPassword("newpass123", acc.passwordHash))
        assertFalse(AccountRepository.verifyPassword("oldpass", acc.passwordHash))
    }

    @Test
    fun `adminDeleteCharacter removes character and unlinks it from owning account`(@TempDir tmp: Path) {
        GameScaffolder.scaffold(tmp, "Admin Delete Char Test")
        val store = MorganaDataStore(tmp)
        val coordinator = MorganaWorldCoordinator(store, ownerPolicy = OwnerPolicy(tmp) { null })

        assertTrue(coordinator.adminCreateAccount("Carol", "secret", "test").ok)
        assertTrue(coordinator.adminCreateCharacter("Carol", "CarolAlt", 1, 0, "test").ok)
        assertEquals(1, store.accounts.findByUsername("Carol")!!.characterIds.size)

        val res = coordinator.adminDeleteCharacter("CarolAlt", "test")
        assertTrue(res.ok)
        assertNull(store.characters.findByName("CarolAlt"))
        assertTrue(store.accounts.findByUsername("Carol")!!.characterIds.isEmpty())
    }
}
