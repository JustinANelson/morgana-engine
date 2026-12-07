package com.morgana.tilegen.material

import com.morgana.tilegen.spec.SpecException
import com.morgana.tilegen.spec.TilesetSpecRenderer
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.assertThrows

class SandstoneBlockToneTest {
    private val ramp = PaletteRamp.fromBaseColor(PaletteRamp.rgba(196, 150, 96), steps = 7)
    private val spec = MaterialSpec("flags", MaterialPattern.SANDSTONE_FLAGS, ramp)

    @Test
    fun `sandstone flags use palette colours, are deterministic and draw across a block`() {
        val gen = MaterialTileGenerator(4L, 32)
        val block = gen.generateBlock(spec, 4)
        assertEquals(128, block.width)
        assertTrue(block.pixels.contentEquals(gen.generateBlock(spec, 4).pixels))
        assertTrue(block.pixels.all { it in ramp.colors.toSet() }, "off-palette colours")
        assertTrue(block.pixels.count { it == ramp.colors[0] } > 128 * 4, "mortar lines between slabs")
        // Slabs are sized in pixels, so the four tiles of a row are four different pictures, not one repeated.
        val cells = (0 until 4).map { block.crop(it * 32, 0, 32, 32).pixels.toList() }.toSet()
        assertEquals(4, cells.size)
        assertThrows<IllegalArgumentException> { gen.generateBlock(MaterialSpec("p", MaterialPattern.FLAT_PAVER, ramp), 2) }
    }

    @Test
    fun `tone copies shift warmer, cooler and darker and keep transparency`() {
        val src = MaterialTileGenerator(4L, 32).generateTile(spec)
        fun avg(img: com.morgana.tilegen.TileImage, shift: Int) = img.pixels.map { (it ushr shift) and 0xFF }.average()
        val warm = ToneShift.apply(src, 1, 0.06f)
        val cool = ToneShift.apply(src, 2, 0.06f)
        val dark = ToneShift.apply(src, 3, 0.06f)
        assertTrue(avg(warm, 24) - avg(warm, 8) > avg(src, 24) - avg(src, 8))
        assertTrue(avg(cool, 24) - avg(cool, 8) < avg(src, 24) - avg(src, 8))
        assertTrue(avg(dark, 16) < avg(src, 16))
        val clear = com.morgana.tilegen.TileImage(2, 2)
        assertTrue(ToneShift.apply(clear, 4, 0.1f).pixels.all { it == 0 })
    }

    @Test
    fun `a spec writes block cells and tone copies after every material`() {
        val json = """
            {"name": "T", "seed": 2, "tileSize": 32,
             "palettes": {"sand": {"colors": ["#2a1e18", "#5a3f2c", "#8a6542", "#b08656", "#c9a46e", "#dcc192", "#efe0c0"]}},
             "materials": [
               {"name": "flags", "pattern": "SANDSTONE_FLAGS", "palette": "sand", "block": 2, "tones": 2},
               {"name": "dirt", "pattern": "SMOOTH_GROUND", "palette": "sand", "variants": 2}
             ]}
        """.trimIndent()
        val names = TilesetSpecRenderer.renderJson(json).tiles.map { it.name }
        assertEquals(
            listOf("flags", "flags_b1_0", "flags_b0_1", "flags_b1_1", "dirt", "dirt_v1",
                "flags_t1", "flags_b1_0_t1", "flags_b0_1_t1", "flags_b1_1_t1",
                "flags_t2", "flags_b1_0_t2", "flags_b0_1_t2", "flags_b1_1_t2"),
            names
        )
        assertThrows<SpecException> {
            TilesetSpecRenderer.renderJson(json.replace("\"SANDSTONE_FLAGS\"", "\"FLAT_PAVER\""))
        }
    }
}
