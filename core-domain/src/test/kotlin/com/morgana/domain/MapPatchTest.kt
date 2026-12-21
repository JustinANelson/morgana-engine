package com.morgana.domain

import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapLayer
import com.morgana.domain.map.MapPatch
import com.morgana.domain.map.MapPatchOp
import com.morgana.domain.map.MapPatcher
import com.morgana.domain.map.MapRegion
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.map.TilePlacement
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class MapPatchTest {
    private fun map(id: Int, blocked: Boolean = false) = MapDefinition(id = id, name = "M$id", width = 8, height = 6,
        cells = List(48) { MapCell(attribute = if (blocked) TileAttribute.Blocked else TileAttribute.None) })

    private val maps = mapOf(1 to map(1), 2 to map(2, blocked = true))

    @Test
    fun `paint, attributes, spawns and regions change only what they name`() {
        val stone = TilePlacement(tilesetId = 2, srcTileX = 3)
        val r = MapPatcher.apply(maps, MapPatch(listOf(
            MapPatchOp.Paint(1, 1, 1, 2, 2, MapLayer.MASK_1, stone),
            MapPatchOp.SetAttribute(1, 6, 0, 5, 1, TileAttribute.Blocked), // clipped to the map
            MapPatchOp.PlaceNpc(1, npcId = 4, x = 3, y = 3),
            MapPatchOp.PutRegion(1, MapRegion("plaza", x = 0, y = 0, width = 4, height = 4))
        )))
        assertTrue(r.ok, r.problems.toString())
        val m = r.changed.getValue(1)
        assertEquals(stone, m.getCell(2, 2)!!.layers[MapLayer.MASK_1])
        assertEquals(null, m.getCell(3, 3)!!.layers[MapLayer.MASK_1])
        assertTrue(m.getCell(7, 0)!!.isBlocked && m.getCell(6, 0)!!.isBlocked && !m.getCell(5, 0)!!.isBlocked)
        assertEquals(listOf(0), m.npcSpawns.map { it.slotIndex })
        assertEquals("plaza", m.regions.single().id)
        assertEquals(listOf(1), r.changed.keys.toList())
        val b = r.bounds.single()
        assertEquals(listOf(1, 0, 7, 2, 6), listOf(b.minX, b.minY, b.maxX, b.maxY, b.changedTiles))
    }

    @Test
    fun `carve path opens a walkable corridor and link warps pairs two maps`() {
        val r = MapPatcher.apply(maps, MapPatch(listOf(
            MapPatchOp.CarvePath(2, listOf(listOf(0, 1), listOf(5, 1), listOf(5, 4))),
            MapPatchOp.LinkWarps(1, 7, 2, toMapId = 2, toX = 0, toY = 1, arriveDx = 1, arriveDy = 0)
        )))
        assertTrue(r.ok)
        val two = r.changed.getValue(2)
        for (x in 0..5) assertFalse(two.getCell(x, 1)!!.isBlocked, "($x,1)")
        for (y in 1..4) assertFalse(two.getCell(5, y)!!.isBlocked, "(5,$y)")
        assertTrue(two.getCell(6, 1)!!.isBlocked)
        assertEquals(TileAttribute.Warp(2, 1, 1), r.changed.getValue(1).getCell(7, 2)!!.attribute)
        assertEquals(TileAttribute.Warp(1, 8, 2), two.getCell(0, 1)!!.attribute)
    }

    @Test
    fun `the undo patch puts every changed map back and a bad step is a problem`() {
        val patch = MapPatch(listOf(MapPatchOp.Erase(1, 0, 0, 8, 6), MapPatchOp.SetAttribute(2, 0, 0, 1, 1, TileAttribute.None)), "clear")
        val r = MapPatcher.apply(maps, patch)
        val undone = MapPatcher.apply(maps + r.changed, r.undo)
        assertEquals(maps.filterKeys { it in r.changed.keys }, (maps + r.changed + undone.changed).filterKeys { it in r.changed.keys })
        val bad = MapPatcher.apply(maps, MapPatch(listOf(MapPatchOp.RemoveNpc(1, 9), MapPatchOp.Paint(99, 0, 0, tile = TilePlacement()))))
        assertEquals(2, bad.problems.size)
        assertFalse(bad.ok)
        assertEquals(r.changed, MapPatcher.apply(maps, patch).changed)
    }
}
