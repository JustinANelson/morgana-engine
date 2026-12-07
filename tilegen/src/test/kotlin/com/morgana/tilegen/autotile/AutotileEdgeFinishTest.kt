package com.morgana.tilegen.autotile

import com.morgana.tilegen.TileImage
import com.morgana.tilegen.material.MaterialPattern
import com.morgana.tilegen.material.MaterialSpec
import com.morgana.tilegen.material.MaterialTileGenerator
import com.morgana.tilegen.material.PaletteRamp
import com.morgana.tilegen.spec.TilesetSpecJson
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNotEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class AutotileEdgeFinishTest {
    private val grass = PaletteRamp.fromBaseColor(PaletteRamp.rgba(110, 150, 60))
    private val dirt = PaletteRamp.fromBaseColor(PaletteRamp.rgba(160, 100, 50))

    private fun tile(p: PaletteRamp, name: String, size: Int = 32): TileImage =
        MaterialTileGenerator(1L, size).generateTile(MaterialSpec(name, MaterialPattern.TUFTED_GROUND, p))

    private fun luma(rgba: Int): Int =
        (((rgba ushr 24) and 0xFF) * 3 + ((rgba ushr 16) and 0xFF) * 6 + ((rgba ushr 8) and 0xFF)) / 10

    @Test
    fun `tufted ground uses only palette colours and is deterministic`() {
        val a = tile(grass, "g")
        val b = tile(grass, "g")
        assertTrue(a.pixels.contentEquals(b.pixels))
        val allowed = grass.colors.toSet()
        for (y in 0 until 32) for (x in 0 until 32) assertTrue(a.getPixel(x, y) in allowed)
    }

    @Test
    fun `tufted ground is calm, not static`() {
        val t = tile(grass, "g")
        val noisy = MaterialTileGenerator(1L, 32).generateTile(MaterialSpec("g", MaterialPattern.ORGANIC_FBM, grass))
        fun changes(img: TileImage): Int {
            var n = 0
            for (y in 0 until 32) for (x in 0 until 31) if (img.getPixel(x, y) != img.getPixel(x + 1, y)) n++
            return n
        }
        assertTrue(changes(t) < changes(noisy), "tufted ${changes(t)} vs fbm ${changes(noisy)}")
    }

    @Test
    fun `a raised edge hangs a darker face below the lower edge only`() {
        val gen = AutotileGenerator(5L, 32)
        val fg = tile(grass, "fg")
        val bg = TileImage(32, 32)  // transparent, as in an alpha autotile
        val outlined = gen.renderAutotileTile(fg, bg, 0, AutotileMode.BLOB_47, AutotileStyle(margin = 6f, wobbleAmplitude = 0f, edge = AutotileEdge.OUTLINED, shadow = 0f))
        val raised = gen.renderAutotileTile(fg, bg, 0, AutotileMode.BLOB_47, AutotileStyle(margin = 6f, wobbleAmplitude = 0f, edge = AutotileEdge.RAISED, shadow = 0f))
        // Below the island's bottom edge (inset 6 px), three rows that were clear are now an opaque face darker than the fill.
        val x = 16
        val bottom = (0 until 32).last { (outlined.getPixel(x, it) and 0xFF) != 0 }
        for (k in 1..3) {
            val p = raised.getPixel(x, bottom + k)
            assertEquals(0xFF, p and 0xFF, "face row $k is opaque")
            assertTrue(luma(p) < luma(fg.getPixel(x, bottom)), "face row $k is darker")
        }
        assertEquals(0, raised.getPixel(x, bottom + 4) and 0xFF, "the face is three rows deep")
        // Nothing above the top edge.
        val top = (0 until 32).first { (outlined.getPixel(x, it) and 0xFF) != 0 }
        assertEquals(0, raised.getPixel(x, top - 1) and 0xFF)
        assertEquals(outlined.getPixel(x, 16), raised.getPixel(x, 16))
    }

    @Test
    fun `finished edges outline the silhouette and darken it against the fill`() {
        val gen = AutotileGenerator(5L, 32)
        val fg = tile(grass, "fg")
        val bg = tile(dirt, "bg")
        val isolated = 0 // no neighbours: a single island of foreground
        val soft = gen.renderAutotileTile(fg, bg, isolated, AutotileMode.BLOB_47, AutotileStyle(margin = 6f))
        val out = gen.renderAutotileTile(fg, bg, isolated, AutotileMode.BLOB_47, AutotileStyle(margin = 6f, edge = AutotileEdge.OUTLINED))
        assertNotEquals(soft.pixels.toList(), out.pixels.toList())
        // Foreground interior is untouched; the outermost ring is darker than the fill it came from.
        assertEquals(fg.getPixel(16, 16), out.getPixel(16, 16))
        var darker = 0
        var ring = 0
        for (y in 0 until 32) for (x in 0 until 32) {
            val p = out.getPixel(x, y)
            if (p != bg.getPixel(x, y) && p != fg.getPixel(x, y) && luma(p) < luma(fg.getPixel(x, y))) darker++
            if (p != bg.getPixel(x, y)) ring++
        }
        assertTrue(ring > 0 && darker > 20, "expected an outline, got $darker dark pixels")
    }

    @Test
    fun `lush edges differ from outlined ones and a custom rim colour overrides the outline`() {
        val gen = AutotileGenerator(5L, 32)
        val fg = tile(grass, "fg")
        val bg = tile(dirt, "bg")
        fun render(edge: AutotileEdge, rim: Int? = null) =
            gen.renderAutotileTile(fg, bg, 0, AutotileMode.BLOB_47, AutotileStyle(margin = 6f, edge = edge, rimColor = rim)).pixels.toList()
        assertNotEquals(render(AutotileEdge.OUTLINED), render(AutotileEdge.LUSH))
        val pink = PaletteRamp.rgba(255, 0, 255)
        assertTrue(pink in render(AutotileEdge.OUTLINED, pink))
    }

    @Test
    fun `soft edges keep the original look when no finish is requested`() {
        val gen = AutotileGenerator(5L, 32)
        val sheet = gen.generateAutotile(tile(grass, "fg"), tile(dirt, "bg"), AutotileMode.BLOB_47, AutotileStyle())
        assertEquals(47, sheet.entries.size)
        assertEquals(AutotileEdge.SOFT, AutotileStyle().edge)
    }

    @Test
    fun `spec json round trips edge and shadow`() {
        val json = """
            {"name":"e","tileSize":32,"palettes":{"g":{"colors":["#223311","#446622","#668833","#88aa44","#bbdd66"]},"d":{"colors":["#331a0a","#552a12","#774020","#996030","#bb8040"]}},
             "materials":[{"name":"g","pattern":"TUFTED_GROUND","palette":"g"},{"name":"d","pattern":"TUFTED_GROUND","palette":"d"}],
             "autotiles":[{"name":"a","foregroundMaterial":"g","backgroundMaterial":"d","style":{"edge":"LUSH","shadow":0.4}}]}
        """.trimIndent()
        val spec = TilesetSpecJson.parse(json)
        val style = spec.autotiles.single().style!!
        assertEquals(AutotileEdge.LUSH, style.edge)
        assertEquals(0.4f, style.shadow)
        assertEquals(style, TilesetSpecJson.parse(TilesetSpecJson.toJson(spec)).autotiles.single().style)
        assertTrue(TilesetSpecJson.jsonSchema().contains("LUSH"))
        assertTrue(TilesetSpecJson.jsonSchema().contains("SHORE"))
    }

    @Test
    fun `shore edge renders recessed overhang shadow and round-trips in spec json`() {
        val gen = AutotileGenerator(5L, 32)
        val water = PaletteRamp.fromBaseColor(PaletteRamp.rgba(60, 100, 180))
        val fg = MaterialTileGenerator(1L, 32).generateTile(MaterialSpec("w", MaterialPattern.FLAT_WATER, water))
        val bg = tile(dirt, "bg")
        val shore = gen.renderAutotileTile(fg, bg, 0, AutotileMode.BLOB_47, AutotileStyle(margin = 6f, edge = AutotileEdge.SHORE))
        val out = gen.renderAutotileTile(fg, bg, 0, AutotileMode.BLOB_47, AutotileStyle(margin = 6f, edge = AutotileEdge.OUTLINED))
        assertNotEquals(out.pixels.toList(), shore.pixels.toList())
        // North-west water edge is darker than interior water due to recessed bank overhang shadow.
        assertTrue(luma(shore.getPixel(16, 6)) < luma(shore.getPixel(16, 16)))

        val json = """
            {"name":"s","tileSize":32,"palettes":{"w":{"colors":["#203060","#305090","#4070b0","#6090d0","#90b8e8"]},"d":{"colors":["#331a0a","#552a12","#774020","#996030","#bb8040"]}},
             "materials":[{"name":"w","pattern":"FLAT_WATER","palette":"w"},{"name":"d","pattern":"TUFTED_GROUND","palette":"d"}],
             "autotiles":[{"name":"a","foregroundMaterial":"w","backgroundMaterial":"d","style":{"edge":"SHORE"}}]}
        """.trimIndent()
        val parsed = TilesetSpecJson.parse(json)
        assertEquals(AutotileEdge.SHORE, parsed.autotiles.single().style!!.edge)
    }

    @Test
    fun `finished edges have rounded outer corners and seamless connected seams`() {
        val gen = AutotileGenerator(7L, 32)
        val fg = TileImage(32, 32).apply {
            for (y in 0 until 32) for (x in 0 until 32) setPixel(x, y, PaletteRamp.rgba(100, 150, 80))
        }
        val bg = TileImage(32, 32).apply {
            for (y in 0 until 32) for (x in 0 until 32) setPixel(x, y, PaletteRamp.rgba(140, 100, 60))
        }
        val isolated = gen.renderAutotileTile(
            fg, bg, 0, AutotileMode.BLOB_47,
            AutotileStyle(margin = 5f, wobbleAmplitude = 0f, edge = AutotileEdge.OUTLINED, shadow = 0f)
        )
        // Sharp corner (5, 5) is outside the rounded corner arc -> background; interior (16, 16) -> foreground.
        assertEquals(bg.getPixel(5, 5), isolated.getPixel(5, 5))
        assertEquals(fg.getPixel(16, 16), isolated.getPixel(16, 16))

        // Connected seams stay foreground for OUTLINED, LUSH, and SHORE.
        val leftMask = AutotileBitmask.blobMask(n = true, ne = true, e = true, se = true, s = true, sw = false, w = false, nw = false)
        val rightMask = AutotileBitmask.blobMask(n = true, ne = false, e = false, se = false, s = true, sw = true, w = true, nw = true)
        for (edge in listOf(AutotileEdge.OUTLINED, AutotileEdge.LUSH, AutotileEdge.SHORE)) {
            val st = AutotileStyle(margin = 4f, wobbleAmplitude = 2.4f, edge = edge)
            val left = gen.renderAutotileTile(fg, bg, leftMask, AutotileMode.BLOB_47, st)
            val right = gen.renderAutotileTile(fg, bg, rightMask, AutotileMode.BLOB_47, st)
            for (y in 0 until 32) {
                assertEquals(fg.getPixel(31, y), left.getPixel(31, y), "Left seam at y=$y for $edge")
                assertEquals(fg.getPixel(0, y), right.getPixel(0, y), "Right seam at y=$y for $edge")
            }
        }
    }
}
