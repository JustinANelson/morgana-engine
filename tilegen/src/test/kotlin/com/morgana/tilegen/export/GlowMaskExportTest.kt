package com.morgana.tilegen.export

import com.morgana.tilegen.TileImage
import com.morgana.tilegen.material.GlowMask
import com.morgana.tilegen.material.GlowSpec
import com.morgana.tilegen.material.PaletteRamp
import com.morgana.tilegen.spec.TilesetSpecJson
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Files
import java.nio.file.Path
import javax.imageio.ImageIO

class GlowMaskExportTest {
    private val cyan = PaletteRamp.rgba(66, 240, 234)

    @Test
    fun `only saturated bright pixels near a glow hue are kept`() {
        val spec = GlowSpec(listOf(cyan))
        val img = TileImage(4, 1)
        img.setPixel(0, 0, PaletteRamp.rgba(40, 220, 240))   // a re-graded cyan: glows
        img.setPixel(1, 0, PaletteRamp.rgba(120, 170, 180))  // greyish water of the same hue: too dull
        img.setPixel(2, 0, PaletteRamp.rgba(240, 120, 40))   // orange: wrong hue
        img.setPixel(3, 0, PaletteRamp.rgba(10, 60, 62))     // dark cyan: too dark
        val mask = GlowMask.of(img, spec)!!
        assertEquals(img.getPixel(0, 0), mask.getPixel(0, 0))
        for (x in 1..3) assertEquals(0, mask.getPixel(x, 0))
        assertNull(GlowMask.of(TileImage(2, 2).also { it.setPixel(0, 0, PaletteRamp.rgba(240, 120, 40)) }, spec))
    }

    @Test
    fun `the exporter writes a mask beside sheets with glowing pixels and removes it when the glow goes`(@TempDir dir: Path) {
        val base = """
            {"name": "g", "seed": 3, "tileSize": 16, "columns": 4,
             "palettes": {"data": {"colors": ["#0b2732", "#095971", "#0695b2", "#08d6ed", "#42f0ea", "#84ebda", "#c0ede0"]}},
             "materials": [
               {"name": "grass", "pattern": "TUFTED_GROUND", "palette": "meadow_grass"},
               {"name": "trace", "pattern": "FLAT_PAVER", "palette": "data"}
             ]GLOW}
        """.trimIndent()
        val specs = dir.resolve("specs").also { Files.createDirectories(it) }
        val game = dir.resolve("game")
        val f = specs.resolve("g.json")
        Files.writeString(f, base.replace("GLOW", ", \"glow\": {\"colors\": [\"#42f0ea\"]}"))
        assertEquals(listOf("#42F0EA"), Regex("#[0-9A-F]{6}").findAll(TilesetSpecJson.toJson(TilesetSpecJson.parse(Files.readString(f)))
            .substringAfter("\"glow\"")).map { it.value }.toList())
        val r = GameTilesetExporter.export(game, listOf(f), firstId = 100, layout = GameTilesetExporter.Layout.RPG_MAKER)
        val tiles = game.resolve("assets/tilesets")
        val masks = Files.list(tiles).use { s -> s.map { it.fileName.toString() }.filter { it.endsWith("_glow.png") }.toList() }
        assertEquals(1, masks.size, "only the sheet holding the data tile glows: $masks")
        val id = masks.single().removeSuffix("_glow.png")
        val sheet = ImageIO.read(tiles.resolve("$id.png").toFile())
        val mask = ImageIO.read(tiles.resolve(masks.single()).toFile())
        assertEquals(sheet.width to sheet.height, mask.width to mask.height)
        assertTrue(r.written.any { it.fileName.toString() == masks.single() })

        Files.writeString(f, base.replace("GLOW", ""))
        val again = GameTilesetExporter.export(game, listOf(f), firstId = 100, layout = GameTilesetExporter.Layout.RPG_MAKER)
        assertFalse(Files.exists(tiles.resolve(masks.single())), "a stale mask is removed")
        assertTrue(again.removed.any { it.fileName.toString() == masks.single() })
    }
}
