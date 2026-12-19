package com.morgana.artgen.structure

import com.morgana.artgen.TileImage
import com.morgana.artgen.export.GameTilesetExporter
import org.junit.jupiter.api.Assertions.assertArrayEquals
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Files
import java.nio.file.Path

class FarmPropsTest {

    private fun countOpaque(img: TileImage): Int {
        var count = 0
        for (y in 0 until img.height) {
            for (x in 0 until img.width) {
                if ((img.getPixel(x, y) and 0xFF) > 0) count++
            }
        }
        return count
    }

    private val farmKinds = listOf(
        PropKind.FARMHOUSE_SMALL,
        PropKind.FARMHOUSE_LARGE,
        PropKind.BARN,
        PropKind.SILO,
        PropKind.WINDMILL,
        PropKind.BAKERY_OVEN,
        PropKind.LIVESTOCK_PEN,
        PropKind.FISHING_PIER
    )

    @Test
    fun `all farm props render deterministically with expected dimensions and pixels`() {
        val gen = PropGenerator(seed = 42L, tileSize = 32)
        for (kind in farmKinds) {
            val a = gen.generateProp(kind.name.lowercase(), kind)
            val b = gen.generateProp(kind.name.lowercase(), kind)
            assertEquals(kind.widthTiles * 32, a.fullImage.width, "$kind width")
            assertEquals(kind.heightTiles * 32, a.fullImage.height, "$kind height")
            assertTrue(countOpaque(a.fullImage) > 400, "$kind should draw substantial art")
            assertArrayEquals(a.fullImage.pixels, b.fullImage.pixels, "$kind must be deterministic")
        }
    }

    @Test
    fun `windmill sailPhase produces distinct rotation frames`() {
        val f0 = TileImage(96, 160)
        val f1 = TileImage(96, 160)
        FarmProps.windmill(f0, 96, 160, seed = 7L, sailPhase = 0)
        FarmProps.windmill(f1, 96, 160, seed = 7L, sailPhase = 1)
        var diffs = 0
        for (i in f0.pixels.indices) {
            if (f0.pixels[i] != f1.pixels[i]) diffs++
        }
        assertTrue(diffs > 200, "rotating windmill sails should differ across phases")
    }

    @Test
    fun `farm props export cleanly through GameTilesetExporter`(@TempDir tempDir: Path) {
        val specFile = tempDir.resolve("farm_buildings.json")
        Files.writeString(
            specFile,
            """
            {
              "name": "farm_buildings",
              "tileSize": 32,
              "seed": 100,
              "props": [
                { "kind": "farmhouse_small", "name": "farmhouse_small" },
                { "kind": "barn", "name": "barn" },
                { "kind": "silo", "name": "silo" },
                { "kind": "windmill", "name": "windmill" },
                { "kind": "bakery_oven", "name": "bakery_oven" },
                { "kind": "livestock_pen", "name": "livestock_pen" },
                { "kind": "fishing_pier", "name": "fishing_pier" }
              ]
            }
            """.trimIndent()
        )
        val gameDir = tempDir.resolve("game")
        Files.createDirectories(gameDir)
        val res = GameTilesetExporter.export(gameDir, listOf(specFile), firstId = 90)
        assertTrue(res.written.isNotEmpty())
        assertTrue(Files.isRegularFile(gameDir.resolve("assets/tilesets/90.png")))
        assertTrue(Files.isRegularFile(gameDir.resolve("tilesets.index.json")))
    }

    @Test
    fun `animated multi-tile windmill exports all frames side by side`(@TempDir tempDir: Path) {
        val specFile = tempDir.resolve("anim_windmill.json")
        Files.writeString(
            specFile,
            """
            {
              "name": "anim_windmill",
              "tileSize": 32,
              "columns": 12,
              "seed": 77,
              "props": [
                { "kind": "windmill", "name": "mill", "frames": 4 }
              ]
            }
            """.trimIndent()
        )
        val gameDir = tempDir.resolve("game")
        Files.createDirectories(gameDir)
        val res = GameTilesetExporter.export(gameDir, listOf(specFile), firstId = 95)
        assertTrue(res.props.containsKey("mill"))
        assertTrue(res.props.containsKey("mill_f1"))
        assertTrue(res.props.containsKey("mill_f2"))
        assertTrue(res.props.containsKey("mill_f3"))
    }
}
