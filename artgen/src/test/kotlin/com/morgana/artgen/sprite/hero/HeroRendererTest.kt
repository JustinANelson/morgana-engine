package com.morgana.artgen.sprite.hero

import com.morgana.artgen.TileImage
import com.morgana.artgen.export.PngEncoder
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import java.nio.file.Files
import java.nio.file.Paths

class HeroRendererTest {
    private val spec = HeroSpecJson.parse(
        """
        {"colors": {"steel": "#c4cad6"},
         "bodies": [
           {"id": 1, "name": "blade", "build": "slim", "hair": "swept", "hairColor": "#3c2c48", "topColor": "#3a3f52", "bottomColor": "#2e3240", "accessory": "scarf", "accessoryColor": "#b84a42", "attack": "twin"},
           {"id": 2, "name": "heavy", "build": "broad", "hair": "spiky", "hairColor": "#c08840", "skin": "#d8a078", "top": "vest", "topColor": "#5a6a4a", "bottomColor": "#4a3e34", "attack": "chop"},
           {"id": 3, "name": "caster", "hair": "long", "hairColor": "#d86a3a", "top": "robe", "topColor": "#6a3040", "trim": "#e0b050", "attack": "thrust"},
           {"id": 4, "name": "townsfolk", "height": 0.9, "hair": "bun", "hairColor": "#8a8a90", "top": "tunic", "topColor": "#4a7a9a", "bottom": "skirt", "bottomColor": "#7a5a3a", "accessory": "apron", "accessoryColor": "#e8e0d0"}
         ],
         "gear": [
           {"id": 1, "kind": "twin_daggers", "color": "steel", "accent": "#5a3a2a", "body": "blade"},
           {"id": 2, "kind": "greatsword", "color": "steel", "accent": "#4a3a30", "body": "heavy"},
           {"id": 3, "kind": "staff", "color": "#8a6038", "accent": "#42f0ea", "body": "caster", "variant": 1},
           {"id": 4, "kind": "coat", "color": "#d0d0d0", "accent": "#e0c070", "body": "blade"},
           {"id": 5, "kind": "harness", "color": "#7a5a3a", "accent": "#b8bcc8", "body": "heavy"},
           {"id": 6, "kind": "robe", "color": "#e0e0e0", "accent": "#e8b848", "body": "caster"},
           {"id": 7, "kind": "helm", "color": "#a8b0bc", "accent": "#d8b048"},
           {"id": 8, "kind": "boots", "color": "#6a4a30", "accent": "#8a6a48"},
           {"id": 9, "kind": "buckler", "color": "#8a6038", "accent": "#b8bcc8"},
           {"id": 10, "kind": "axe", "color": "steel", "accent": "#5a3a28", "body": "heavy", "variant": 1}
         ]}
        """.trimIndent()
    )

    @Test
    fun `sheets have the engine layout and figures stand on the ground`() {
        val look = spec.bodies.first().look
        val sheet = HeroRenderer.sheet(look, spec.frames)
        assertEquals(32 * 23, sheet.width)
        assertEquals(48 * 4, sheet.height)
        val cell = HeroRenderer.frame(look, HeroFacing.S, HeroState.IDLE, 0, 2)
        val rows = (0 until 48).filter { y -> (0 until 32).any { x -> (cell.getPixel(x, y) and 0xFF) != 0 } }
        assertTrue(rows.last() in 44..47, "feet at the bottom: ${rows.last()}")
        assertTrue(rows.last() - rows.first() in 36..45, "about 40 px tall: ${rows.first()}..${rows.last()}")
    }

    @Test
    fun `gear holds only its own pixels and every frame draws something`() {
        for (g in spec.gear) {
            val body = spec.bodyFor(g)
            val sheet = HeroRenderer.sheet(body, spec.frames, g)
            val bodySheet = HeroRenderer.sheet(body, spec.frames)
            var cells = 0
            for (r in 0 until 4) for (col in 0 until 23) {
                var any = false
                for (y in 0 until 48) for (x in 0 until 32) if ((sheet.getPixel(col * 32 + x, r * 48 + y) and 0xFF) != 0) any = true
                if (any) cells++
            }
            assertTrue(cells >= 23 * 2, "${g.kind} shows in most cells ($cells)")
            assertTrue(sheet.pixels.count { (it and 0xFF) != 0 } < bodySheet.pixels.count { (it and 0xFF) != 0 }, "${g.kind} is an overlay, not a whole figure")
        }
    }

    @Test
    fun `rendering is deterministic`() {
        val look = spec.bodies[2].look
        assertTrue(HeroRenderer.sheet(look, spec.frames).pixels.contentEquals(HeroRenderer.sheet(look, spec.frames).pixels))
    }

    @Test
    fun `supports 48x64 hero sheets`() {
        val look = spec.bodies.first().look
        val sheet = HeroRenderer.sheet(look, spec.frames, cellW = 48, cellH = 64)
        assertEquals(48 * 23, sheet.width)
        assertEquals(64 * 4, sheet.height)
    }

    @Test
    fun `writes a preview of bodies dressed in their gear`() {
        val cols = 23
        val out = TileImage(32 * cols, 48 * 4 * (spec.bodies.size + 3))
        spec.bodies.forEachIndexed { b, entry ->
            val dressed = HeroRenderer.sheet(entry.look, spec.frames)
            spec.gear.filter { spec.bodyFor(it).name == entry.look.name && it.kind.slot != "OFF_HAND" }
                .sortedBy { listOf("FEET", "TORSO", "HEAD", "MAIN_HAND").indexOf(it.kind.slot) }
                .forEach { dressed.drawImage(HeroRenderer.sheet(entry.look, spec.frames, it), 0, 0, dressed.width, dressed.height, 0, 0) }
            out.drawImage(dressed, 0, 0, dressed.width, dressed.height, 0, b * 192)
        }
        // Undressed bodies too.
        spec.bodies.take(3).forEachIndexed { b, entry ->
            val s = HeroRenderer.sheet(entry.look, spec.frames)
            out.drawImage(s, 0, 0, s.width, s.height, 0, (spec.bodies.size + b) * 192)
        }
        val dir = Paths.get("build")
        Files.createDirectories(dir)
        PngEncoder.writeToFile(out, dir.resolve("hero-preview.png"))
    }

    @Test
    fun `a body marked sheet false fits its gear but leaves its sprite file alone`(@org.junit.jupiter.api.io.TempDir dir: java.nio.file.Path) {
        val spec = HeroSpecJson.parse(
            """
            {"cellWidth": 64, "cellHeight": 64,
             "bodies": [{"id": 1, "name": "blade", "build": "slim", "attack": "twin", "sheet": false},
                        {"id": 2, "name": "heavy", "build": "broad", "attack": "chop"}],
             "gear": [{"id": 17, "kind": "twin_daggers", "color": "#c4cad6", "accent": "#5a3a2a", "body": "blade"}]}
            """
        )
        val handDrawn = dir.resolve("assets/sprites/1.png")
        Files.createDirectories(handDrawn.parent)
        Files.write(handDrawn, byteArrayOf(1, 2, 3))
        val r = com.morgana.artgen.export.HeroSheetExporter.export(dir, spec)
        assertEquals(listOf(1, 2, 3), Files.readAllBytes(handDrawn).map { it.toInt() }, "the hand-drawn sheet is untouched")
        assertTrue(Files.exists(dir.resolve("assets/sprites/2.png")))
        assertTrue(Files.exists(dir.resolve("assets/paperdolls/17.png")), "gear fitted to the unwritten body is still drawn")
        assertEquals(setOf(2), r.uiHeights.keys)
    }
}
