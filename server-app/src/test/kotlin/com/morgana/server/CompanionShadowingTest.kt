package com.morgana.server

import com.morgana.domain.content.CompanionTraits
import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapMoral
import com.morgana.domain.map.MapNpcSpawnSlot
import com.morgana.persistence.GameScaffolder
import com.morgana.persistence.MorganaDataStore
import com.morgana.protocol.ClientPacket
import com.morgana.protocol.PROTOCOL_VERSION
import com.morgana.protocol.ProtocolCapabilities
import com.morgana.protocol.ServerPacket
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Path

/**
 * Verifies per-viewer companion shadowing on SAFE_ZONE maps:
 * - A companion with `followInSafeZone = false` does NOT hide its matching map resident on a SAFE_ZONE map.
 * - A companion with `followInSafeZone = true` DOES hide its matching map resident.
 */
class CompanionShadowingTest {

    private class FakeSession(override val sessionId: String) : ClientSession {
        override var characterId: String? = null
        val sent = mutableListOf<ServerPacket>()
        override fun send(packet: ServerPacket) { sent += packet }
        override fun close(reason: String) {}
    }

    @Test
    fun `safe-zone resident is not shadowed when companion has followInSafeZone false`(@TempDir tmp: Path) {
        GameScaffolder.scaffold(tmp, "Companion Shadowing Test")
        val store = MorganaDataStore(tmp)

        store.world.npcs.save(10, NpcDefinition(id = 10, name = "Ally", behavior = NpcBehavior.QUEST_GIVER))
        store.world.npcs.save(11, NpcDefinition(id = 11, name = "Follower", behavior = NpcBehavior.QUEST_GIVER))
        store.world.npcs.save(
            20,
            NpcDefinition(
                id = 20,
                name = "Ally",
                behavior = NpcBehavior.FRIENDLY_ROAM,
                companion = CompanionTraits(followInSafeZone = false)
            )
        )
        store.world.npcs.save(
            21,
            NpcDefinition(
                id = 21,
                name = "Follower",
                behavior = NpcBehavior.FRIENDLY_ROAM,
                companion = CompanionTraits(followInSafeZone = true)
            )
        )

        val map = MapDefinition(
            id = 1,
            name = "Hub",
            width = 20,
            height = 20,
            moral = MapMoral.SAFE_ZONE,
            cells = List(20 * 20) { MapCell() },
            npcSpawns = listOf(
                MapNpcSpawnSlot(slotIndex = 0, npcId = 10, spawnX = 5, spawnY = 5),
                MapNpcSpawnSlot(slotIndex = 1, npcId = 11, spawnX = 7, spawnY = 5)
            )
        )
        store.world.maps.save(1, map)

        val coordinator = MorganaWorldCoordinator(store, ownerPolicy = OwnerPolicy(tmp) { null })
        val session = FakeSession("s-alpha")
        coordinator.onSessionConnected(session)
        coordinator.handleClientPacket(
            session,
            ClientPacket.Authenticate(
                "Alpha",
                "pw",
                true,
                1,
                protocolVersion = PROTOCOL_VERSION,
                capabilities = ProtocolCapabilities.DEFAULT_CLIENT_CAPABILITIES
            )
        )
        val charId = session.characterId!!
        val player = coordinator.simulation.players[charId]!!
        coordinator.simulation.players[charId] = player.copy(companionNpcIds = listOf(20, 21))

        session.sent.clear()
        coordinator.sendFullMapSnapshotTo(session, 1)

        val snapshot = session.sent.filterIsInstance<ServerPacket.MapStateSnapshot>().last()
        val npcIds = snapshot.npcs.map { it.npcId }.toSet()
        assertTrue(10 in npcIds, "Resident 10 should remain visible on SAFE_ZONE when companion has followInSafeZone=false")
        assertFalse(11 in npcIds, "Resident 11 should be shadowed when companion has followInSafeZone=true")
    }
}
