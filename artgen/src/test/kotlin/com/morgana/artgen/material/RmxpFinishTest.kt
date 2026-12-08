package com.morgana.artgen.material

import com.morgana.artgen.TileImage
import com.morgana.artgen.spec.TilesetSpecJson
import com.morgana.artgen.spec.TilesetSpecRenderer
import org.junit.jupiter.api.Assertions.assertArrayEquals
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class RmxpFinishTest {

    private fun rgb(px: Int) = Triple((px ushr 24) and 0xFF, (px ushr 16) and 0xFF, (px ushr 8) and 0xFF)
    private fun luma(px: Int) = rgb(px).let { (r, g, b) -> 0.299 * r + 0.587 * g + 0.114 * b }

    @Test
    fun `grade deepens shadows, keeps alpha and turns dark greens away from yellow`() {
        val darkGreen = PaletteRamp.rgba(40, 70, 30, 200)
        val graded = RmxpFinish.gradeColor(darkGreen, RmxpFinish.OBJECT)
        assertEquals(200, graded and 0xFF)
        assertTrue(luma(graded) < luma(darkGreen), "a dark tone should get darker")
        val (r, _, b) = rgb(graded)
        // Away from yellow means toward cyan/blue: blue gains on red compared with the input (b - r = -10).
        assertTrue(b - r > -10, "dark green should shift toward teal, got ${rgb(graded)}")
    }

    @Test
    fun `grade tints translucent grey shadows and leaves transparent pixels alone`() {
        val img = TileImage(2, 1)
        img.setPixel(0, 0, PaletteRamp.rgba(90, 90, 90, 80))
        val out = RmxpFinish.grade(img)
        val (r, _, b) = rgb(out.getPixel(0, 0))
        assertTrue(b > r, "shadow should be tinted blue-violet")
        assertTrue((out.getPixel(0, 0) and 0xFF) > 80, "shadow should get a little stronger")
        assertEquals(0, out.getPixel(1, 0))
    }

    @Test
    fun `despeckle removes an isolated pixel and wraps across the tile edge`() {
        val base = PaletteRamp.rgba(100, 140, 60)
        val odd = PaletteRamp.rgba(200, 40, 40)
        val tile = TileImage(8, 8)
        for (y in 0 until 8) for (x in 0 until 8) tile.setPixel(x, y, base)
        tile.setPixel(0, 0, odd) // its neighbours are all across the wrap
        tile.setPixel(4, 4, odd)
        tile.setPixel(5, 4, odd) // a pair is a cluster, not speckle
        val out = RmxpFinish.despeckle(tile, wrap = true)
        assertEquals(base, out.getPixel(0, 0))
        assertEquals(odd, out.getPixel(4, 4))
        assertEquals(odd, out.getPixel(5, 4))
    }

    @Test
    fun `despeckle leaves images with transparency untouched`() {
        val img = TileImage(4, 4)
        img.setPixel(1, 1, PaletteRamp.rgba(10, 20, 30))
        assertArrayEquals(img.pixels, RmxpFinish.despeckle(img).pixels)
    }

    @Test
    fun `object finish outlines the silhouette darker than its interior`() {
        val fill = PaletteRamp.rgba(180, 60, 50)
        val img = TileImage(16, 16)
        for (y in 3 until 13) for (x in 3 until 13) img.setPixel(x, y, fill)
        val out = RmxpFinish.finishObject(img)
        assertTrue(luma(out.getPixel(12, 8)) < luma(out.getPixel(8, 8)), "shadow-side edge darker than the middle")
        assertTrue(luma(out.getPixel(3, 8)) < luma(out.getPixel(8, 8)), "lit-side edge is still an outline")
        assertTrue(luma(out.getPixel(12, 8)) < luma(out.getPixel(3, 8)), "shadow-side outline darker than lit side")
        assertEquals(0, out.getPixel(1, 1))
    }

    private val specJson = """
        {
          "name": "finish_test",
          "seed": 5,
          "tileSize": 16,
          "finish": "RMXP",
          "materials": [
            { "name": "grass", "pattern": "TUFTED_GROUND", "palette": "classic_rpg_grass" },
            { "name": "dirt", "pattern": "TUFTED_GROUND", "palette": "classic_rpg_earth" }
          ],
          "props": [ { "name": "rock", "kind": "BOULDER", "primaryPalette": "classic_rpg_stone", "secondaryPalette": "classic_rpg_grass" } ],
          "autotiles": [ { "name": "grass_on_dirt", "mode": "BLOB_47", "foregroundMaterial": "grass", "backgroundMaterial": "dirt" } ]
        }
    """.trimIndent()

    @Test
    fun `spec finish round-trips through JSON and the schema lists it`() {
        val spec = TilesetSpecJson.parse(specJson)
        assertEquals(TileFinish.RMXP, spec.finish)
        assertEquals(TileFinish.RMXP, TilesetSpecJson.parse(TilesetSpecJson.toJson(spec)).finish)
        assertEquals(TileFinish.NONE, TilesetSpecJson.parse(specJson.replace("\"finish\": \"RMXP\",", "")).finish)
        assertTrue("\"RMXP\"" in TilesetSpecJson.jsonSchema())
    }

    @Test
    fun `rmxp finish is deterministic, keeps the layout and changes the pixels`() {
        val finished = TilesetSpecRenderer.renderJson(specJson)
        val again = TilesetSpecRenderer.renderJson(specJson)
        val raw = TilesetSpecRenderer.renderJson(specJson.replace("\"finish\": \"RMXP\",", ""))

        assertEquals(raw.tiles.map { it.name }, finished.tiles.map { it.name })
        val rawSheet = requireNotNull(raw.sheet)
        val finSheet = requireNotNull(finished.sheet)
        assertArrayEquals(requireNotNull(again.sheet).pixels, finSheet.pixels)
        assertEquals(rawSheet.width, finSheet.width)
        assertFalse(rawSheet.pixels.contentEquals(finSheet.pixels))

        val rawAuto = raw.autotiles.getValue("grass_on_dirt")
        val auto = finished.autotiles.getValue("grass_on_dirt")
        assertEquals(rawAuto.entries, auto.entries)
        assertEquals(rawAuto.image.width, auto.image.width)

        val prop = finished.props.getValue("rock")
        val firstSlice = prop.slicedTiles.first().image
        assertArrayEquals(prop.fullImage.crop(0, 0, 16, 16).pixels, firstSlice.pixels)
    }

    @Test
    fun `finished ground tiles stay seamless`() {
        val tile = TilesetSpecRenderer.renderJson(specJson).tiles.first { it.name == "grass" }.image
        val raw = TilesetSpecRenderer.renderJson(specJson.replace("\"finish\": \"RMXP\",", "")).tiles.first { it.name == "grass" }.image
        // Despeckle and grade depend only on each pixel's wrapped neighbourhood, so the finished tile, laid 2 x 2,
        // equals the finish applied to the raw tile laid 2 x 2.
        val tiled = TileImage(32, 32)
        for (ty in 0..1) for (tx in 0..1) tiled.drawImage(raw, 0, 0, 16, 16, tx * 16, ty * 16)
        val expected = RmxpFinish.grade(RmxpFinish.despeckle(tiled, wrap = true))
        for (y in 0 until 32) for (x in 0 until 32) {
            assertEquals(expected.getPixel(x, y), tile.getPixel(x % 16, y % 16), "pixel $x,$y")
        }
    }
}
