package com.morgana.server.assets

import com.morgana.domain.game.BlankGame
import com.morgana.domain.game.GameDefinitionValidator
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapLayer
import com.morgana.domain.map.TilePlacement
import com.morgana.persistence.TiledMapConverter
import com.morgana.persistence.TilesetGrid
import com.morgana.protocol.realms.AssetKind
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNotNull
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** `tileArtSize`: a game's tiles may be 16 px (or any size) while the world stays 32 units per tile. */
class TileArtSizeTest {

    @Test
    fun `the default is 32 and only 8 to 128 is accepted`() {
        assertEquals(32, BlankGame.definition.tileArtSize)
        assertTrue(GameDefinitionValidator.validate(BlankGame.definition.copy(tileArtSize = 16)).none { it.pointer == "/tileArtSize" })
        assertTrue(GameDefinitionValidator.validate(BlankGame.definition.copy(tileArtSize = 4)).any { it.pointer == "/tileArtSize" })
        assertTrue(GameDefinitionValidator.validate(BlankGame.definition.copy(tileArtSize = 256)).any { it.pointer == "/tileArtSize" })
    }

    @Test
    fun `tileset sheets are checked against the game's tile size`() {
        assertNull(GameAssets.shapeProblem(AssetKind.TILESET, 48, 32, tileArtSize = 16))
        assertNotNull(GameAssets.shapeProblem(AssetKind.TILESET, 40, 32, tileArtSize = 16))
        assertNotNull(GameAssets.shapeProblem(AssetKind.TILESET, 48, 32), "48 is not a multiple of the default 32")
    }

    @Test
    fun `Tiled sees 16 px tiles while the map keeps its 32 unit world tile`() {
        val base = MapDefinition(id = 3, name = "Small tiles", width = 6, height = 5)
        val cells = base.cells.toMutableList()
        cells[4] = MapCell(mapOf(MapLayer.GROUND to TilePlacement(tilesetId = 2, srcTileX = 5, srcTileY = 3)))
        val map = base.copy(cells = cells)
        val doc = TiledMapConverter.exportToTiled(map, tilesets = mapOf(2 to TilesetGrid(2, 8, 8)), tileArtSize = 16)
        assertEquals(16, doc.tilewidth)
        assertEquals(16, doc.tilesets.single().tilewidth)
        assertEquals(8 * 16, doc.tilesets.single().imagewidth)

        val back = TiledMapConverter.importFromTiledDetailed(doc, expectedTileArtSize = 16)
        assertEquals(32, back.map.tileSize)
        assertEquals(map.cells, back.map.cells)
        assertTrue(back.warnings.none { "tileArtSize" in it }, back.warnings.toString())
        assertTrue(TiledMapConverter.importFromTiledDetailed(doc, expectedTileArtSize = 32).warnings.any { "tileArtSize" in it })
    }
}
