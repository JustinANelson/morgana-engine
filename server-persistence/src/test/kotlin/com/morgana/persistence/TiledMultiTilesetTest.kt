package com.morgana.persistence

import com.morgana.domain.map.AutotileMode
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapLayer
import com.morgana.domain.map.TilePlacement
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import java.io.ByteArrayOutputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.Base64
import java.util.zip.DeflaterOutputStream

/** Maps that mix tileset sheets, and maps saved the way Tiled itself writes them. */
class TiledMultiTilesetTest {

    private fun mixedMap(): MapDefinition {
        val base = MapDefinition(id = 5, name = "Mixed", width = 6, height = 5)
        val cells = base.cells.toMutableList()
        cells[0] = MapCell(layers = mapOf(MapLayer.GROUND to TilePlacement(tilesetId = 1, srcTileX = 2, srcTileY = 1)))
        cells[1] = MapCell(
            layers = mapOf(
                MapLayer.GROUND to TilePlacement(tilesetId = 3, srcTileX = 7, srcTileY = 4),
                MapLayer.FRINGE_1 to TilePlacement(tilesetId = 7, srcTileX = 20, srcTileY = 2) // wider than 16 columns
            )
        )
        cells[2] = MapCell(
            layers = mapOf(
                MapLayer.MASK_1 to TilePlacement(
                    tilesetId = 3, srcTileX = 0, srcTileY = 9, animationFrames = 4, animationSpeedMs = 120,
                    animationFrameStep = 2, roofGroupId = 3
                )
            )
        )
        cells[3] = MapCell(layers = mapOf(MapLayer.GROUND to TilePlacement(tilesetId = 1, srcTileX = 3, srcTileY = 0, autotileMode = AutotileMode.RMXP_47)))
        return base.copy(cells = cells)
    }

    private val grids = mapOf(
        1 to TilesetGrid(1, columns = 16, rows = 8),
        3 to TilesetGrid(3, columns = 12, rows = 10, image = "../assets/tilesets/3.png"),
        7 to TilesetGrid(7, columns = 24, rows = 4)
    )

    @Test
    fun `a map that mixes tilesets keeps every tile's sheet and position through Tiled`() {
        val map = mixedMap()
        for (g in listOf(grids, emptyMap())) {
            val back = TiledMapConverter.importFromTiledJson(TiledMapConverter.exportToTiledJson(map, tilesets = g))
            assertEquals(map.cells, back.cells, "with grids=${g.keys}")
        }
    }

    @Test
    fun `each Morgana tileset becomes its own Tiled tileset with consecutive gid ranges`() {
        val doc = TiledMapConverter.exportToTiled(mixedMap(), tilesets = grids)
        assertEquals(listOf("morgana_1", "morgana_3", "morgana_7"), doc.tilesets.map { it.name })
        assertEquals(listOf(1, 1 + 16 * 8, 1 + 16 * 8 + 12 * 10), doc.tilesets.map { it.firstgid })
        assertEquals("../assets/tilesets/3.png", doc.tilesets[1].image)
        val ground = doc.layers.first { it.name == "GROUND" }.data!!
        assertEquals((1 + 16 * 8 + 4 * 12 + 7).toLong(), ground[1])
    }

    @Test
    fun `mirrored and turned tiles survive a Tiled round trip in the gid flag bits`() {
        val turned = listOf(
            TilePlacement(tilesetId = 1, srcTileX = 2, srcTileY = 0, flipX = true),
            TilePlacement(tilesetId = 1, srcTileX = 2, srcTileY = 0, rotation = 90),
            TilePlacement(tilesetId = 1, srcTileX = 2, srcTileY = 0, flipX = true, rotation = 270),
            TilePlacement(tilesetId = 1, srcTileX = 2, srcTileY = 0, rotation = 180)
        )
        val cells = List(25) { i -> com.morgana.domain.map.MapCell(mapOf(MapLayer.GROUND to turned[i % turned.size])) }
        val map = com.morgana.domain.map.MapDefinition(id = 3, name = "Turned", width = 5, height = 5, cells = cells)
        val doc = TiledMapConverter.exportToTiled(map)
        val ground = doc.layers.first { it.name == "GROUND" }.data!!
        assertEquals(0x80000000L or 3L, ground[0], "mirrored: the horizontal bit")
        assertEquals(0xA0000000L or 3L, ground[1], "a clockwise quarter turn: diagonal plus horizontal")
        assertEquals(map.cells, TiledMapConverter.importFromTiled(doc).cells)
    }

    @Test
    fun `a map drawn in Tiled with flip flags, base64 zlib data and group layers imports`() {
        val gids = LongArray(6 * 5)
        gids[0] = 0x80000000L or 3L // flipped horizontally, local tile 2 of the first tileset
        gids[1] = 41L // second tileset (firstgid 33): local tile 8 -> x 0, y 1 with 8 columns
        val bytes = ByteBuffer.allocate(gids.size * 4).order(ByteOrder.LITTLE_ENDIAN).apply { gids.forEach { putInt(it.toInt()) } }.array()
        val zipped = ByteArrayOutputStream().also { out -> DeflaterOutputStream(out).use { it.write(bytes) } }.toByteArray()
        val tmj = """
            {"width":6,"height":5,"tilewidth":32,"tileheight":32,"orientation":"orthogonal","infinite":false,
             "layers":[
               {"type":"group","name":"Terrain","layers":[
                 {"type":"tilelayer","name":"Ground","width":6,"height":5,"encoding":"base64","compression":"zlib","data":"${Base64.getEncoder().encodeToString(zipped)}"}
               ]},
               {"type":"objectgroup","name":"Spawns","objects":[]},
               {"type":"tilelayer","name":"Decor","width":6,"height":5,"data":[${List(30) { 0 }.joinToString(",")}]}
             ],
             "tilesets":[
               {"firstgid":1,"name":"grass","columns":16,"tilecount":32,"image":"tiles/4.png","tilewidth":32,"tileheight":32},
               {"firstgid":33,"source":"dungeon.tsj"}
             ]}
        """.trimIndent()
        val result = TiledMapConverter.importFromTiledJsonDetailed(tmj, tilesets = mapOf(2 to TilesetGrid(2, 8, 8)))
        val map = result.map
        assertEquals(TilePlacement(tilesetId = 4, srcTileX = 2, srcTileY = 0, flipX = true), map.cells[0].layers[MapLayer.GROUND], "the flip is kept")
        assertEquals(TilePlacement(tilesetId = 2, srcTileX = 0, srcTileY = 1), map.cells[1].layers[MapLayer.GROUND])
        val text = result.warnings.joinToString("\n")
        assertTrue("'Spawns'" in text, text)
        assertTrue("'Decor'" in text, text)
        assertTrue("dungeon.tsj" in text, text) // no morganaTilesetId: guessed from position
    }
}
