package com.morgana.tilegen.structure

import com.morgana.tilegen.export.PngEncoder
import com.morgana.tilegen.material.PaletteRamp
import com.morgana.tilegen.spec.SpecException
import com.morgana.tilegen.spec.TilesetSpecRenderer
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.assertThrows
import java.nio.file.Files
import java.nio.file.Paths

class StampGeneratorTest {
    private val sand = PaletteRamp.fromBaseColor(PaletteRamp.rgba(196, 150, 96), steps = 7)
    private val clay = PaletteRamp.fromBaseColor(PaletteRamp.rgba(160, 80, 56), steps = 7)
    private val cyan = PaletteRamp.rgba(132, 235, 218)

    @Test
    fun `radial paving is opaque, deterministic, inlaid with the accent and cut into named tiles`() {
        val gen = StampGenerator(5L, 32)
        val pic = gen.draw(StampKind.RADIAL_PAVING, 7, 7, sand, clay, cyan)
        assertEquals(224, pic.width)
        assertTrue(pic.pixels.all { (it and 0xFF) == 0xFF }, "every pixel opaque")
        assertTrue(pic.pixels.contentEquals(gen.draw(StampKind.RADIAL_PAVING, 7, 7, sand, clay, cyan).pixels))
        assertTrue(pic.pixels.count { it == cyan } > 200, "the inlay ring and centre spark")
        assertTrue(pic.pixels.count { it in clay.colors } > 224 * 20, "frame and band ring in band stone")
        // The design is round: the pixel above the centre and the one to its left are at the same radius on the same ring.
        val tiles = gen.generate("ring", StampKind.RADIAL_PAVING, 7, 7, sand, clay, cyan)
        assertEquals(49, tiles.size)
        assertEquals(listOf("ring_s0_0", "ring_s1_0"), tiles.take(2).map { it.name })
        assertEquals("ring_s6_6", tiles.last().name)
        Files.createDirectories(Paths.get("build"))
        PngEncoder.writeToFile(pic, Paths.get("build/stamp-preview.png"))
    }

    @Test
    fun `a spec renders stamps after everything else and checks them`() {
        val json = """
            {"name": "S", "seed": 2, "tileSize": 32,
             "palettes": {"sand": {"colors": ["#2a1e18", "#5a3f2c", "#8a6542", "#b08656", "#c9a46e", "#dcc192", "#efe0c0"]}},
             "materials": [{"name": "dirt", "pattern": "SMOOTH_GROUND", "palette": "sand"}],
             "stamps": [{"name": "ring", "widthTiles": 3, "heightTiles": 2, "palette": "sand", "centerRadius": 12}]}
        """.trimIndent()
        val names = TilesetSpecRenderer.renderJson(json).tiles.map { it.name }
        assertEquals(listOf("dirt", "ring_s0_0", "ring_s1_0", "ring_s2_0", "ring_s0_1", "ring_s1_1", "ring_s2_1"), names)
        assertThrows<SpecException> { TilesetSpecRenderer.renderJson(json.replace("\"palette\": \"sand\", \"centerRadius\"", "\"palette\": \"nope\", \"centerRadius\"")) }
        assertThrows<SpecException> { TilesetSpecRenderer.renderJson(json.replace("\"widthTiles\": 3", "\"widthTiles\": 30")) }
    }
}
