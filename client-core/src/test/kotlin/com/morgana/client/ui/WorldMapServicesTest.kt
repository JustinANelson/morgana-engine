package com.morgana.client.ui

import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.protocol.WorldMapDetailEntry
import com.morgana.protocol.WorldMapSpawn
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** The vendor finder: which NPCs are services, what kind, and in what order a player sees them. */
class WorldMapServicesTest {
    private fun npc(id: Int, name: String, behavior: NpcBehavior, shop: Int = 0, event: Int = 0, xp: Long = 0, title: String = "") =
        NpcDefinition(id = id, name = name, title = title, behavior = behavior, shopId = shop, eventId = event, xpReward = xp)

    private val defs = listOf(
        npc(1, "Blacksmith", NpcBehavior.QUEST_GIVER, event = 2, title = "Smith of Trevena"),
        npc(2, "Apothecary", NpcBehavior.SHOPKEEPER, shop = 1, title = "Potion seller"),
        npc(3, "Banker", NpcBehavior.BANKER, title = "Treasury Vault"),
        npc(4, "Guild Vault Keeper", NpcBehavior.GUILD_BANKER),
        npc(5, "Wolf", NpcBehavior.PASSIVE, xp = 20),
        npc(6, "Training Dummy", NpcBehavior.PASSIVE),
        npc(7, "Town Guide", NpcBehavior.QUEST_GIVER, event = 1, xp = 25),
        npc(8, "Ironclad Gate", NpcBehavior.PASSIVE)
    ).associateBy { it.id }

    private fun entry(mapId: Int, vararg spawns: Triple<Int, Int, Int>) =
        WorldMapDetailEntry(mapId, 1, 1, 1, ".", spawns.map { WorldMapSpawn(it.first, it.second, it.third) })

    @Test
    fun `shops, banks and event NPCs are services but monsters and fixtures are not`() {
        assertTrue(WorldMapServices.isService(defs[1]))
        assertTrue(WorldMapServices.isService(defs[2]))
        assertTrue(WorldMapServices.isService(defs[3]))
        assertTrue(WorldMapServices.isService(defs[4]))
        assertTrue(WorldMapServices.isService(defs[7]), "a quest giver with a little XP is still a service")
        assertFalse(WorldMapServices.isService(defs[5]), "a monster")
        assertFalse(WorldMapServices.isService(defs[6]), "a training dummy is a fixture, not a vendor")
        assertFalse(WorldMapServices.isService(defs[8]))
        assertFalse(WorldMapServices.isService(null))
    }

    @Test
    fun `each service has a kind`() {
        assertEquals(WorldMapServices.Kind.SHOP, WorldMapServices.kindOf(defs.getValue(2)))
        assertEquals(WorldMapServices.Kind.BANK, WorldMapServices.kindOf(defs.getValue(3)))
        assertEquals(WorldMapServices.Kind.BANK, WorldMapServices.kindOf(defs.getValue(4)))
        assertEquals(WorldMapServices.Kind.SERVICE, WorldMapServices.kindOf(defs.getValue(1)))
    }

    @Test
    fun `only services on seen ground are listed, with their title in the caption`() {
        val detail = entry(27, Triple(2, 16, 87), Triple(5, 30, 30), Triple(3, 30, 84), Triple(1, 8, 8))
        val found = WorldMapServices.services(listOf(detail), defs) { _, x, _ -> x > 10 }
        assertEquals(setOf("Apothecary", "Banker"), found.map { it.name }.toSet(), "the wolf is no service, the smith stands on unseen ground")
        assertEquals("Apothecary - Potion seller", found.first { it.npcId == 2 }.caption)
        assertEquals("Guild Vault Keeper", WorldMapServices.Service(4, "Guild Vault Keeper", "", WorldMapServices.Kind.BANK, 27, 1, 1).caption)
    }

    @Test
    fun `the player's own map comes first and the nearest service leads within it`() {
        val a = entry(21, Triple(2, 60, 60))
        val b = entry(27, Triple(2, 16, 87), Triple(3, 30, 84), Triple(1, 8, 8))
        val found = WorldMapServices.services(listOf(a, b), defs)
        val ordered = WorldMapServices.ordered(found, playerMapId = 27, fromX = 28, fromY = 84)
        assertEquals(listOf(27, 27, 27, 21), ordered.map { it.mapId })
        assertEquals(listOf("Banker", "Apothecary", "Blacksmith"), ordered.take(3).map { it.name })
        assertEquals(2, WorldMapServices.distance(ordered.first(), 27, 28, 84))
        assertEquals(Int.MAX_VALUE, WorldMapServices.distance(ordered.last(), 27, 28, 84), "another map has no walking distance")
    }

    @Test
    fun `with no position the order falls back to shops before other services, then by name`() {
        val found = WorldMapServices.services(listOf(entry(27, Triple(3, 1, 1), Triple(1, 2, 2), Triple(2, 3, 3))), defs)
        val ordered = WorldMapServices.ordered(found, playerMapId = null, fromX = null, fromY = null)
        assertEquals(listOf("Apothecary", "Banker", "Blacksmith"), ordered.map { it.name })
    }
}
