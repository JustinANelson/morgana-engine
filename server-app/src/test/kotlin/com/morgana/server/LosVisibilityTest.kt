package com.morgana.server

import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.ExplorationDefinition
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapMoral
import com.morgana.domain.map.MapNpcSpawnSlot
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import com.morgana.persistence.MorganaDataStore
import com.morgana.protocol.ClientPacket
import com.morgana.protocol.PROTOCOL_VERSION
import com.morgana.protocol.ServerPacket
import com.morgana.script.luak.LuakScriptRuntime
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Path

class LosVisibilityTest {
    private class FakeSession(override val sessionId: String) : ClientSession {
        override var characterId: String? = null
        val sent = mutableListOf<ServerPacket>()
        override fun send(packet: ServerPacket) { sent += packet }
        override fun close(reason: String) {}
    }

    private fun setupCoordinator(dir: Path, safeZonesFullVision: Boolean = true, moral: MapMoral = MapMoral.OPEN_PVP): MorganaWorldCoordinator {
        val base = MorganaClassic.definition
        val game = CompiledGame.compile(
            base.copy(
                exploration = ExplorationDefinition(
                    lineOfSightFog = true,
                    visionRadiusTiles = 8,
                    hideEntitiesOutsideLos = true,
                    safeZonesFullVision = safeZonesFullVision
                )
            )
        )
        val sim = WorldSimulation(game = game, scripts = LuakScriptRuntime())
        val c = MorganaWorldCoordinator(MorganaDataStore(dir), simulation = sim, ownerPolicy = OwnerPolicy(dir) { null })
        val cells = MutableList(12 * 8) { MapCell() }
        for (y in 0 until 8) cells[y * 12 + 5] = MapCell(attribute = TileAttribute.Blocked)
        c.simulation.npcs[1] = NpcDefinition(
            id = 1, name = "HiddenSlime", spriteId = 1, vitals = mapOf("hp" to 20),
            behavior = NpcBehavior.PASSIVE, moveSpeedTicks = 0, attackDamage = 0
        )
        c.simulation.registerMap(
            MapDefinition(
                id = 1, name = "Arena", width = 12, height = 8, moral = moral, cells = cells,
                npcSpawns = listOf(MapNpcSpawnSlot(slotIndex = 0, npcId = 1, spawnX = 7, spawnY = 4, respawnTicks = 100))
            )
        )
        return c
    }

    private fun login(c: MorganaWorldCoordinator, name: String, x: Int, y: Int): Pair<FakeSession, String> {
        val s = FakeSession("s-$name")
        c.onSessionConnected(s)
        c.handleClientPacket(s, ClientPacket.Authenticate(name, "pw", true, 1, protocolVersion = PROTOCOL_VERSION))
        val id = s.characterId!!
        c.simulation.players[id] = c.simulation.players[id]!!.copy(position = WorldPosition.fromTile(1, x, y, Direction.RIGHT))
        s.sent.clear()
        return s to id
    }

    @Test
    fun `hideEntitiesOutsideLos omits entities behind walls and reveals them when sight opens`(@TempDir dir: Path) {
        val c = setupCoordinator(dir, safeZonesFullVision = true, moral = MapMoral.OPEN_PVP)
        val (sa, aId) = login(c, "Alice", 3, 4)
        val (_, bId) = login(c, "Bob", 7, 4)

        c.sendFullMapSnapshotTo(sa, 1)
        val snap = sa.sent.filterIsInstance<ServerPacket.MapStateSnapshot>().single()
        assertEquals(listOf(aId), snap.players.map { it.characterId }, "Bob behind wall must be omitted")
        assertTrue(snap.npcs.isEmpty(), "NPC behind wall must be omitted")

        // Open doorway in wall at (5, 4) and sync viewer.
        c.simulation.setTileCell(1, 5, 4, MapCell())
        sa.sent.clear()
        c.syncLosEntitiesForViewer(c.simulation.players[aId]!!)
        assertTrue(sa.sent.any { it is ServerPacket.PlayerUpdated && it.player.characterId == bId })
        assertTrue(sa.sent.any { it is ServerPacket.NpcUpdated })
    }

    @Test
    fun `safeZonesFullVision shows entities behind walls on safe maps`(@TempDir dir: Path) {
        val c = setupCoordinator(dir, safeZonesFullVision = true, moral = MapMoral.SAFE_ZONE)
        val (sa, aId) = login(c, "Alice", 3, 4)
        val (_, bId) = login(c, "Bob", 7, 4)

        c.sendFullMapSnapshotTo(sa, 1)
        val snap = sa.sent.filterIsInstance<ServerPacket.MapStateSnapshot>().single()
        assertTrue(aId in snap.players.map { it.characterId })
        assertTrue(bId in snap.players.map { it.characterId })
        assertFalse(snap.npcs.isEmpty())
    }
}
