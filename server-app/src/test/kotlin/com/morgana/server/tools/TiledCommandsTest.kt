package com.morgana.server.tools

import com.morgana.domain.map.MapLayer
import com.morgana.domain.map.TilePlacement
import com.morgana.persistence.GameScaffolder
import com.morgana.persistence.WorldContentRepository
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.awt.image.BufferedImage
import java.nio.file.Files
import java.nio.file.Path
import javax.imageio.ImageIO

class TiledCommandsTest {

    @Test
    fun `export then import of an untouched file saves the same tiles with a new revision`(@TempDir root: Path) {
        val game = GameScaffolder.scaffold(root.resolve("g"), "Tiled Test")
        val tilesets = Files.createDirectories(game.resolve("assets/tilesets"))
        ImageIO.write(BufferedImage(20 * 32, 6 * 32, BufferedImage.TYPE_INT_ARGB), "png", tilesets.resolve("5.png").toFile())
        val repo = WorldContentRepository(game.resolve("data"))
        val original = repo.maps.findAll().minBy { it.id }
        val cells = original.cells.toMutableList()
        cells[0] = cells[0].copy(layers = cells[0].layers + (MapLayer.FRINGE_1 to TilePlacement(tilesetId = 5, srcTileX = 19, srcTileY = 5)))
        repo.maps.save(original.id, original.copy(cells = cells))

        assertEquals(0, tiledExportCommand(game, listOf(original.id), null))
        val tmj = game.resolve("tiled/map_%03d.tmj".format(original.id))
        assertTrue("\"../assets/tilesets/5.png\"" in Files.readString(tmj), "Tiled is pointed at the game's own sheet")

        assertEquals(0, tiledImportCommand(game, tmj, null, force = false))
        val saved = repo.maps.findById(original.id)!!
        assertEquals(cells, saved.cells)
        assertEquals(original.revision + 1, saved.revision)

        // The file is now stale: the map moved on to a newer revision.
        assertEquals(1, tiledImportCommand(game, tmj, null, force = false))
        assertEquals(0, tiledImportCommand(game, tmj, null, force = true))
    }

    @Test
    fun `a map drawn purely in Tiled gets its collision from the tileset documents`(@TempDir root: Path) {
        val game = GameScaffolder.scaffold(root.resolve("g"), "Tiled Test")
        Files.createDirectories(game.resolve("data/tilesets"))
        Files.writeString(
            game.resolve("data/tilesets/tileset_005.json"),
            """{"id":5,"name":"Walls","tiles":[{"x":0,"y":1,"width":4,"blocks":true}]}"""
        )
        val data = List(6 * 5) { i -> if (i == 7) 5 else if (i == 8) 2 else 1 } // gid 5 = tile (0,1) of a 4-column sheet
        val tmj = root.resolve("drawn.tmj")
        Files.writeString(
            tmj,
            """{"width":6,"height":5,"tilewidth":32,"tileheight":32,
               "layers":[{"type":"tilelayer","name":"MASK_1","width":6,"height":5,"data":[${data.joinToString(",")}]}],
               "tilesets":[{"firstgid":1,"name":"walls","columns":4,"tilecount":8,"image":"5.png"}],
               "properties":[{"name":"morganaMapId","type":"int","value":77}]}"""
        )
        assertEquals(0, tiledImportCommand(game, tmj, null, force = false))
        val map = WorldContentRepository(game.resolve("data")).maps.findById(77)!!
        assertEquals(com.morgana.domain.map.TileAttribute.Blocked, map.cells[7].attribute)
        assertEquals(com.morgana.domain.map.TileAttribute.None, map.cells[8].attribute)
    }
}
