package com.morgana.server

import com.morgana.domain.map.TileAttribute
import com.morgana.domain.script.ScriptEffect
import com.morgana.persistence.GameScaffolder
import com.morgana.persistence.MorganaDataStore
import com.morgana.protocol.ClientPacket
import com.morgana.protocol.PROTOCOL_VERSION
import com.morgana.protocol.ProtocolCapabilities
import com.morgana.protocol.ServerPacket
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Path

/** Runtime tile changes reach clients: a patch for those with `tile_edits`, the whole map for the others; a reload keeps them. */
class MapTilesPacketTest {
    private class Fake(override val sessionId: String) : ClientSession {
        override var characterId: String? = null
        val sent = mutableListOf<ServerPacket>()
        override fun send(packet: ServerPacket) { sent += packet }
        override fun close(reason: String) {}
    }

    private fun join(c: MorganaWorldCoordinator, name: String, capabilities: List<String>): Fake {
        val s = Fake("s-$name")
        c.onSessionConnected(s)
        c.handleClientPacket(s, ClientPacket.Authenticate(name, "pw", true, 1, protocolVersion = PROTOCOL_VERSION, capabilities = capabilities))
        return s
    }

    @Test
    fun `a tile change is patched for new clients, sent whole to old ones, and survives a content reload`(@TempDir tmp: Path) {
        GameScaffolder.scaffold(tmp, "Tiles Test")
        val c = MorganaWorldCoordinator(MorganaDataStore(tmp), ownerPolicy = OwnerPolicy(tmp) { null }, packetLimits = PacketLimitSettings(enabled = false))
        val patched = join(c, "patched", ProtocolCapabilities.DEFAULT_CLIENT_CAPABILITIES)
        val old = join(c, "old", ProtocolCapabilities.DEFAULT_CLIENT_CAPABILITIES - ProtocolCapabilities.TILE_EDITS)
        val pos = c.simulation.players.getValue(patched.characterId!!).position
        val mapId = pos.mapId
        val x = pos.tileX + 1
        val y = pos.tileY
        val revision = c.simulation.maps.getValue(mapId).revision

        c.applyScriptEffect(ScriptEffect.SetTileAttribute(mapId, x, y, TileAttribute.Blocked))
        val patch = patched.sent.filterIsInstance<ServerPacket.MapTilesChanged>().single()
        assertEquals(mapId, patch.mapId)
        assertEquals(TileAttribute.Blocked, patch.changes.single().cell.attribute)
        assertTrue(old.sent.none { it is ServerPacket.MapTilesChanged })
        assertEquals(TileAttribute.Blocked, old.sent.filterIsInstance<ServerPacket.MapDefinitionUpdated>().last().map.getCell(x, y)!!.attribute)
        assertEquals(revision, c.simulation.maps.getValue(mapId).revision)

        // Reloading content that did not touch the map file keeps what the script changed.
        c.reloadContent()
        assertEquals(TileAttribute.Blocked, c.simulation.maps.getValue(mapId).getCell(x, y)!!.attribute)

        c.applyScriptEffect(ScriptEffect.RestoreTile(mapId, x, y))
        assertEquals(TileAttribute.None, patched.sent.filterIsInstance<ServerPacket.MapTilesChanged>().last().changes.single().cell.attribute)
    }
}
