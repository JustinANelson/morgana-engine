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
}
