package com.morgana.server

import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapMoral
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.spatial.WorldPosition
import com.morgana.persistence.MorganaDataStore
import com.morgana.protocol.ChatChannel
import com.morgana.protocol.ClientPacket
import com.morgana.protocol.PROTOCOL_VERSION
import com.morgana.protocol.ServerPacket
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Path

/** Built-in `/unstuck` (and `/stuck`): teleports a player to a safe open tile in their start town. */
class UnstuckCommandTest {
    private class FakeSession(override val sessionId: String) : ClientSession {
        override var characterId: String? = null
        val outbox = mutableListOf<ServerPacket>()
        override fun send(packet: ServerPacket) { outbox += packet }
        override fun close(reason: String) {}
        fun system() = outbox.filterIsInstance<ServerPacket.ChatBroadcast>().filter { it.channel == ChatChannel.SYSTEM }.map { it.message }
    }

    @Test
    fun `unstuck warps to an open non-warp tile near start town and enforces cooldown`(@TempDir dir: Path) {
        val c = MorganaWorldCoordinator(MorganaDataStore(dir), ownerPolicy = OwnerPolicy(dir) { null })
        val s = FakeSession("s-unstuck")
        c.onSessionConnected(s)
        c.handleClientPacket(s, ClientPacket.Authenticate("Hero", "pw", true, 1, protocolVersion = PROTOCOL_VERSION))
        val charId = s.characterId!!
        val startMap = c.simulation.classes.getValue(c.simulation.players.getValue(charId).classId).startMapId
        val startX = c.simulation.classes.getValue(c.simulation.players.getValue(charId).classId).startX
        val startY = c.simulation.classes.getValue(c.simulation.players.getValue(charId).classId).startY

        // Block the exact start tile and put a player elsewhere on a test dungeon map.
        val baseTown = c.simulation.maps.getValue(startMap)
        c.simulation.registerMap(baseTown.withCell(startX, startY, MapCell(attribute = TileAttribute.Blocked)))
        val dungeon = MapDefinition(id = 999, name = "Test Pit", width = 10, height = 10, moral = MapMoral.OPEN_PVP)
        c.simulation.registerMap(dungeon)
        c.simulation.applyScriptEffect(ScriptEffect.WarpPlayer(charId, 999, 5, 5))
        assertEquals(999, c.simulation.players.getValue(charId).position.mapId)

        c.handleClientPacket(s, ClientPacket.SendChat(ChatChannel.MAP, "/unstuck"))
        val pos = c.simulation.players.getValue(charId).position
        assertEquals(startMap, pos.mapId)
        val landedCell = c.simulation.maps.getValue(startMap).getCell(pos.tileX, pos.tileY)!!
        assertTrue(!landedCell.isBlocked, "must land on an unblocked tile")
        assertTrue(landedCell.attribute !is TileAttribute.Warp, "must not land on a warp tile")
        assertTrue(pos.tileX != startX || pos.tileY != startY, "spiral search skips blocked start tile")
        assertTrue(s.system().any { it.contains("Unstuck!") })

        // Immediate repeat hits the cooldown.
        c.handleClientPacket(s, ClientPacket.SendChat(ChatChannel.MAP, "/stuck"))
        assertTrue(s.system().any { it.contains("wait") })
    }
}
