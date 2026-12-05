package com.morgana.client.state

import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.map.TileChange
import com.morgana.protocol.MapRef
import com.morgana.protocol.PacketCodec
import com.morgana.protocol.ServerPacket
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Test

/** Runtime tile changes (`world.set_tile`) patch every copy of the map the client holds, including its map cache. */
class MapTilesChangedClientStateTest {
    private val blocked = MapCell(attribute = TileAttribute.Blocked)

    @Test
    fun `a patch changes the active map and the cached copy, so a later snapshot by reference still shows it`() {
        val state = ClientWorldState()
        val map = MapDefinition(id = 1, name = "Gate", width = 8, height = 8)
        state.applyServerPacket(ServerPacket.MapStateSnapshot(activeMap = map, mapRefs = listOf(MapRef(1, map.revision))))

        val packet = ServerPacket.MapTilesChanged(1, listOf(TileChange(3, 2, blocked), TileChange(99, 99, blocked)))
        state.applyServerPacket(PacketCodec.decodeServerJson(PacketCodec.encodeServerJson(packet)))
        assertEquals(blocked, state.activeMap!!.getCell(3, 2))
        assertEquals(map.revision, state.activeMap!!.revision, "a runtime change is not a new version of the map")
        assertEquals(state.activeMap, state.workingMapDraft, "an untouched editor draft follows")

        // The server sends the map only by reference now: the cached copy must carry the change.
        state.applyServerPacket(ServerPacket.MapStateSnapshot(mapRefs = listOf(MapRef(1, map.revision))))
        assertEquals(blocked, state.activeMap!!.getCell(3, 2))

        state.applyServerPacket(ServerPacket.MapTilesChanged(7, listOf(TileChange(0, 0, blocked))))
        assertNull(state.cachedMap(7), "a map the client does not hold is ignored")
    }
}
