package com.morgana.server

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemStack
import com.morgana.domain.sim.OptionalModule
import com.morgana.persistence.MorganaDataStore
import com.morgana.persistence.ServerConfig
import com.morgana.protocol.ChatChannel
import com.morgana.protocol.ClientPacket
import com.morgana.protocol.MailActionType
import com.morgana.protocol.PROTOCOL_VERSION
import com.morgana.protocol.ServerPacket
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Path

class MailServerTest {
    private class FakeSession(override val sessionId: String) : ClientSession {
        override var characterId: String? = null
        val outbox = mutableListOf<ServerPacket>()
        override fun send(packet: ServerPacket) { outbox += packet }
        override fun close(reason: String) {}
        fun systemMessages() = outbox.filterIsInstance<ServerPacket.ChatBroadcast>().filter { it.channel == ChatChannel.SYSTEM }.map { it.message }
        fun lastInbox() = outbox.filterIsInstance<ServerPacket.MailInbox>().lastOrNull()?.messages
    }

    private fun coordinator(dir: Path) = MorganaWorldCoordinator(MorganaDataStore(dir), ownerPolicy = OwnerPolicy(dir) { null })

    private fun login(c: MorganaWorldCoordinator, name: String): FakeSession {
        val s = FakeSession("s-$name")
        c.onSessionConnected(s)
        c.handleClientPacket(s, ClientPacket.Authenticate(name, "pw", true, 1, protocolVersion = PROTOCOL_VERSION))
        return s
    }

    /** Puts [count] of item 1 into the first bag slot of the named player (adds the item to the catalog if needed). */
    private fun giveItem(c: MorganaWorldCoordinator, name: String, count: Int, bound: Boolean = false): CharacterState {
        c.simulation.items[9001] = ItemDefinition(id = 9001, name = "Test Gem", boundOnPickup = bound, stackable = true, maxStack = 99)
        val p = c.simulation.players.values.first { it.name == name }
        val updated = p.copy(inventory = p.inventory.copy(slots = p.inventory.slots.toMutableList().also { it[0] = ItemStack(9001, count) }))
        c.simulation.players[p.id] = updated
        return updated
    }

    @Test
    fun `a letter with an item reaches an online recipient who can claim it once`(@TempDir dir: Path) {
        val c = coordinator(dir)
        val a = login(c, "Alpha")
        val b = login(c, "Bravo")
        giveItem(c, "Alpha", 5)

        c.handleClientPacket(a, ClientPacket.SendMail("bravo", "Gift", "For you", inventorySlotIndex = 0, amount = 2))

        val alpha = c.simulation.players.values.first { it.name == "Alpha" }
        assertEquals(3, alpha.inventory.totalCountOf(9001), "the attachment left the sender's bag")
        assertTrue(a.systemMessages().any { it.contains("Letter sent") })
        val letter = b.lastInbox()!!.single()
        assertEquals("Gift", letter.subject)
        assertEquals(ItemStack(9001, 2), letter.attachedItem)
        assertTrue(b.systemMessages().any { it.contains("New letter from Alpha") })

        c.handleClientPacket(b, ClientPacket.MailAction(MailActionType.CLAIM, letter.id))
        val bravo = c.simulation.players.values.first { it.name == "Bravo" }
        assertEquals(2, bravo.inventory.totalCountOf(9001))
        assertTrue(b.lastInbox()!!.single().claimed)

        c.handleClientPacket(b, ClientPacket.MailAction(MailActionType.CLAIM, letter.id))
        assertEquals(2, c.simulation.players.values.first { it.name == "Bravo" }.inventory.totalCountOf(9001), "no second copy")
    }

    @Test
    fun `mail to an offline character waits in the mailbox until they log in`(@TempDir dir: Path) {
        val c = coordinator(dir)
        val a = login(c, "Alpha")
        val b = login(c, "Bravo")
        c.onSessionDisconnected(b)
        c.handleClientPacket(a, ClientPacket.SendMail("Bravo", "Hello", "Are you there?"))
        val bravoId = c.dataStore.characters.findByName("Bravo")!!.id
        assertEquals(1, c.dataStore.social.mailFor(bravoId).size)

        val b2 = login(c, "Bravo")
        assertEquals(1, b2.lastInbox()!!.size)
        assertTrue(b2.systemMessages().any { it.contains("1 unread letter") })
    }

    @Test
    fun `bad letters are refused and nothing is taken`(@TempDir dir: Path) {
        val c = coordinator(dir)
        val a = login(c, "Alpha")
        login(c, "Bravo")
        giveItem(c, "Alpha", 1, bound = true)

        c.handleClientPacket(a, ClientPacket.SendMail("Nobody", "Hi", ""))
        c.handleClientPacket(a, ClientPacket.SendMail("Alpha", "Hi", ""))
        c.handleClientPacket(a, ClientPacket.SendMail("Bravo", "", ""))
        c.handleClientPacket(a, ClientPacket.SendMail("Bravo", "Gem", "", inventorySlotIndex = 0, amount = 1))
        c.handleClientPacket(a, ClientPacket.SendMail("Bravo", "Gem", "", inventorySlotIndex = 5, amount = 1))

        assertTrue(c.dataStore.social.mail.findAll().isEmpty())
        assertEquals(1, c.simulation.players.values.first { it.name == "Alpha" }.inventory.totalCountOf(9001))
        val said = a.systemMessages().joinToString(" | ")
        for (part in listOf("No character named", "cannot mail yourself", "needs a subject", "bound to you", "nothing in that slot")) assertTrue(said.contains(part), "missing \"$part\" in: $said")
    }

    @Test
    fun `an unclaimed attachment protects the letter from deletion and others cannot touch it`(@TempDir dir: Path) {
        val c = coordinator(dir)
        val a = login(c, "Alpha")
        val b = login(c, "Bravo")
        giveItem(c, "Alpha", 1)
        c.handleClientPacket(a, ClientPacket.SendMail("Bravo", "Gem", "", inventorySlotIndex = 0, amount = 1))
        val id = b.lastInbox()!!.single().id

        c.handleClientPacket(a, ClientPacket.MailAction(MailActionType.DELETE, id))
        c.handleClientPacket(a, ClientPacket.MailAction(MailActionType.CLAIM, id))
        assertEquals(1, c.dataStore.social.mail.findAll().size, "the sender cannot delete or claim another player's letter")

        c.handleClientPacket(b, ClientPacket.MailAction(MailActionType.DELETE, id))
        assertEquals(1, c.dataStore.social.mail.findAll().size, "an unclaimed attachment blocks deletion")
        c.handleClientPacket(b, ClientPacket.MailAction(MailActionType.CLAIM, id))
        c.handleClientPacket(b, ClientPacket.MailAction(MailActionType.DELETE, id))
        assertNull(c.dataStore.social.mail.findById(id))
    }

    @Test
    fun `with the mail module off the packets are refused`(@TempDir dir: Path) {
        ServerConfig.save(dir, ServerConfig().withModules(disable = listOf(OptionalModule.MAIL)))
        val c = coordinator(dir)
        val a = login(c, "Alpha")
        login(c, "Bravo")
        c.handleClientPacket(a, ClientPacket.SendMail("Bravo", "Hi", "x"))
        assertTrue(a.systemMessages().any { it.contains("Mail is switched off") })
        assertTrue(c.dataStore.social.mail.findAll().isEmpty())
    }

    @Test
    fun `a script can mail a story letter with an item, which the player claims like any other`(@TempDir dir: Path) {
        val c = coordinator(dir)
        val a = login(c, "Alpha")
        c.simulation.items[9001] = ItemDefinition(id = 9001, name = "Test Gem", stackable = true, maxStack = 99)
        val alpha = c.simulation.players.values.first { it.name == "Alpha" }

        c.applyScriptEffect(com.morgana.domain.script.ScriptEffect.SendMail(alpha.id, "The Archivist", "Read this", "Something is wrong.", 9001, 3))

        val letter = a.lastInbox()!!.single()
        assertEquals("The Archivist", letter.senderName)
        assertEquals("Read this", letter.subject)
        assertEquals(ItemStack(9001, 3), letter.attachedItem)
        assertTrue(a.systemMessages().any { it.contains("New letter from The Archivist: Read this") })
        c.handleClientPacket(a, ClientPacket.MailAction(MailActionType.CLAIM, letter.id))
        assertEquals(3, c.simulation.players.getValue(alpha.id).inventory.totalCountOf(9001))

        // A bad letter (no subject, unknown item) is dropped before it reaches the server.
        c.applyScriptEffect(com.morgana.domain.script.ScriptEffect.SendMail(alpha.id, "The Archivist", " ", "x"))
        c.applyScriptEffect(com.morgana.domain.script.ScriptEffect.SendMail(alpha.id, "The Archivist", "Ok", "x", 424242, 1))
        assertEquals(1, c.dataStore.social.mailFor(alpha.id).size)

        // With the mail system off, script letters are dropped too.
        c.simulation.modules = com.morgana.domain.sim.ModuleFlags(disabled = setOf(OptionalModule.MAIL))
        c.applyScriptEffect(com.morgana.domain.script.ScriptEffect.SendMail(alpha.id, "The Archivist", "Later", "x"))
        assertEquals(1, c.dataStore.social.mailFor(alpha.id).size)
    }

    @Test
    fun `a script letter reaches an offline character and one to an unknown character is dropped`(@TempDir dir: Path) {
        java.nio.file.Files.createDirectories(dir.resolve("scripts"))
        java.nio.file.Files.writeString(dir.resolve("scripts/post.lua"), """
            register.command("post", "Mail a character", 0, function(player, args, world)
                world.send_mail(args[1], "Shipping", "Receipt", "Paid for your goods.", 9001, 40)
                return "posted"
            end)
        """.trimIndent())
        val c = coordinator(dir)
        c.simulation.items[9001] = ItemDefinition(id = 9001, name = "Coin", stackable = true, maxStack = 999999)
        val a = login(c, "Alpha")
        val b = login(c, "Bravo")
        val bravoId = b.characterId!!
        c.onSessionDisconnected(b)
        assertNull(c.simulation.players[bravoId], "Bravo is offline")

        c.handleClientPacket(a, ClientPacket.AdminSlashCommand("/post $bravoId"))
        c.handleClientPacket(a, ClientPacket.AdminSlashCommand("/post char-nobody"))

        val letters = MorganaDataStore(dir).social.mail.findAll()
        assertEquals(1, letters.size, "only the letter to a real character is kept")
        assertEquals(bravoId, letters.single().recipientCharacterId)
        assertEquals(ItemStack(9001, 40), letters.single().attachedItem)
    }
}
