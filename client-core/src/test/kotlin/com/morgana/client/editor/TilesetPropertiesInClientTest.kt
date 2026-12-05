package com.morgana.client.editor

import com.morgana.client.audio.FootstepSurface
import com.morgana.client.render.TileShadowModel
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapLayer
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.map.TilePlacement
import com.morgana.domain.map.TileProperties
import com.morgana.domain.map.TilesetCatalog
import com.morgana.domain.map.TilesetDefinition
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** Tileset documents as the client uses them: editor auto-blocking, footsteps and flat tiles. */
class TilesetPropertiesInClientTest {

    private val catalog = TilesetCatalog(
        listOf(
            TilesetDefinition(
                id = 6, name = "Town", defaultMaterial = "grass",
                tiles = listOf(
                    TileProperties(x = 0, y = 3, width = 4, blocks = true, material = "stone"),
                    TileProperties(x = 0, y = 7, material = "wood", flat = true),
                    TileProperties(x = 5, y = 0, animationFrames = 3, animationSpeedMs = 200),
                    TileProperties(x = 2, y = 9, flat = false)
                )
            )
        )
    )

    private fun session(): MapEditSession = MapEditSession().also {
        it.load(MapDefinition(id = 1, name = "T", width = 8, height = 8))
        it.tilesets = { catalog }
    }

    @Test
    fun `painting a blocking tile blocks the cell and erasing it opens the cell again`() {
        val s = session()
        s.layer = MapLayer.MASK_1
        s.selectTile(6, 1, 3)
        s.apply(2, 2)
        assertEquals(TileAttribute.Blocked, s.draft!!.getCell(2, 2)!!.attribute)

        s.tool = com.morgana.client.state.MapEditorTool.ERASER
        s.apply(2, 2)
        assertEquals(TileAttribute.None, s.draft!!.getCell(2, 2)!!.attribute)
    }

    @Test
    fun `a blocking tile never replaces an attribute the cell already has, and erasing leaves a hand-set block`() {
        val s = session()
        s.attribute = TileAttribute.Warp(2, 1, 1)
        s.attributeOnly = true
        s.apply(4, 4)
        s.attributeOnly = false
        s.attribute = TileAttribute.None
        s.layer = MapLayer.MASK_1
        s.selectTile(6, 0, 3)
        s.apply(4, 4)
        assertTrue(s.draft!!.getCell(4, 4)!!.attribute is TileAttribute.Warp)

        // A block painted by hand under a non-blocking tile survives erasing that tile.
        s.attribute = TileAttribute.Blocked
        s.attributeOnly = true
        s.apply(5, 5)
        s.attributeOnly = false
        s.attribute = TileAttribute.None
        s.selectTile(6, 0, 7)
        s.apply(5, 5)
        s.tool = com.morgana.client.state.MapEditorTool.ERASER
        s.apply(5, 5)
        assertEquals(TileAttribute.Blocked, s.draft!!.getCell(5, 5)!!.attribute)
    }

    @Test
    fun `a tile with a default animation is painted animated`() {
        val s = session()
        s.selectTile(6, 5, 0)
        s.apply(0, 0)
        val placed = s.draft!!.getCell(0, 0)!!.layers[MapLayer.GROUND]!!
        assertEquals(3, placed.animationFrames)
        assertEquals(200, placed.animationSpeedMs)
    }

    @Test
    fun `footsteps use the topmost tile's material and fall back to dirt and to the old guesses`() {
        val woodFloor = MapCell(mapOf(MapLayer.GROUND to TilePlacement(6, 1, 1), MapLayer.MASK_1 to TilePlacement(6, 0, 7)))
        val all = { _: String -> true }
        assertEquals("footstep_wood", FootstepSurface.soundIdFor(woodFloor, catalog, all))
        assertEquals("footstep_grass", FootstepSurface.soundIdFor(MapCell(mapOf(MapLayer.GROUND to TilePlacement(6, 1, 1))), catalog, all))
        assertEquals("footstep_dirt", FootstepSurface.soundIdFor(woodFloor, catalog) { it == "footstep_dirt" })
        // No document for tileset 104: the built-in guess still says wood.
        assertEquals("footstep_wood", FootstepSurface.soundIdFor(MapCell(mapOf(MapLayer.GROUND to TilePlacement(104, 0, 0))), catalog, all))
    }

    @Test
    fun `the flat flag of a tileset document overrides the built-in guess`() {
        assertTrue(TileShadowModel.isFlatSurface(TilePlacement(6, 0, 7), catalog))
        assertFalse(TileShadowModel.isFlatSurface(TilePlacement(6, 1, 1), catalog), "unsaid: the old rule, tileset 6 is not flat")
        assertTrue(TileShadowModel.isFlatSurface(TilePlacement(104, 0, 0)), "slot 4 of the RPG Maker packs is a floor")
        assertFalse(TileShadowModel.isFlatSurface(TilePlacement(2, 9, 9).copy(tilesetId = 6, srcTileX = 2, srcTileY = 9), catalog))
    }
}
