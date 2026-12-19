package com.morgana.artgen.sprite.hero

import com.morgana.artgen.TileImage
import com.morgana.artgen.export.AppearanceKitExporter
import com.morgana.artgen.spec.JsonParser
import com.morgana.artgen.spec.JsonValue
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNotNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Files
import java.nio.file.Path

class AppearanceKitExporterTest {

    private fun countOpaque(img: TileImage): Int {
        var count = 0
        for (y in 0 until img.height) {
            for (x in 0 until img.width) {
                if ((img.getPixel(x, y) and 0xFF) > 0) count++
            }
        }
        return count
    }

    @Test
    fun `cozy hair, top, bottom styles and gear render non-empty frames`() {
        val base = HeroLook("test")
        for (hair in listOf(HairStyle.BRAIDS, HairStyle.CURLY, HairStyle.PIGTAILS)) {
            val img = HeroRenderer.frame(base.copy(hair = hair), HeroFacing.S, HeroState.IDLE, 0, 2)
            assertTrue(countOpaque(img) > 100, "hair $hair should render pixels")
        }
        for (top in listOf(TopStyle.SWEATER, TopStyle.OVERALLS, TopStyle.SUNDRESS)) {
            val img = HeroRenderer.frame(base.copy(top = top), HeroFacing.S, HeroState.IDLE, 0, 2)
            assertTrue(countOpaque(img) > 100, "top $top should render pixels")
        }
        val shorts = HeroRenderer.frame(base.copy(bottom = BottomStyle.SHORTS), HeroFacing.S, HeroState.IDLE, 0, 2)
        assertTrue(countOpaque(shorts) > 100, "shorts should render pixels")

        for (kind in listOf(HeroGearKind.STRAW_HAT, HeroGearKind.OVERALLS, HeroGearKind.APRON, HeroGearKind.SUNDRESS, HeroGearKind.SWEATER)) {
            val gear = HeroGear(1, kind.name.lowercase(), kind, 0xE6C472FF.toInt(), 0xB84A3EFF.toInt())
            val img = HeroRenderer.frame(base, HeroFacing.S, HeroState.IDLE, 0, 2, gear = gear)
            assertTrue(countOpaque(img) > 15, "gear $kind should render visible pixels")
        }
    }

    @Test
    fun `appearanceSheet isolates each part layer cleanly`() {
        val look = HeroLook("base", hair = HairStyle.BRAIDS, top = TopStyle.SWEATER, bottom = BottomStyle.SHORTS)
        for (part in HeroAppearancePart.entries) {
            val cell = HeroRenderer.appearanceFrame(look, part, HeroFacing.S, HeroState.IDLE, 0, 2)
            assertEquals(32, cell.width)
            assertEquals(48, cell.height)
            assertTrue(countOpaque(cell) > 0, "appearance part $part should draw pixels")
        }
        val bodyPixels = countOpaque(HeroRenderer.appearanceFrame(look, HeroAppearancePart.BASE_BODY, HeroFacing.S, HeroState.IDLE, 0, 2))
        val eyePixels = countOpaque(HeroRenderer.appearanceFrame(look, HeroAppearancePart.EYES, HeroFacing.S, HeroState.IDLE, 0, 2))
        assertTrue(eyePixels < bodyPixels / 4, "eyes layer should only contain eye pixels, not the whole body")
    }

    @Test
    fun `exporter writes paperdoll PNGs and merges appearance catalog into game json`(@TempDir tempDir: Path) {
        val gameJson = tempDir.resolve("game.json")
        Files.writeString(gameJson, """{ "id": "test-farm", "name": "Test Farm" }""")

        val res = AppearanceKitExporter.export(tempDir, firstId = 200, writeGameJson = true)
        assertTrue(res.writtenFiles.size >= 19)
        res.writtenFiles.forEach { f ->
            assertTrue(Files.isRegularFile(f), "expected file $f")
            assertTrue(Files.size(f) > 500, "expected non-empty PNG $f")
        }
        assertEquals(200, res.bodySpriteId)
        assertEquals(201, res.eyeSpriteId)
        assertTrue(res.shirtIds.containsKey("sweater"))
        assertTrue(res.shirtIds.containsKey("overalls"))
        assertTrue(res.shirtIds.containsKey("sundress"))
        assertTrue(res.gearIds.containsKey("straw_hat"))

        val updated = Files.readString(gameJson)
        val parsed = JsonParser(updated).parse() as JsonValue.Obj
        assertEquals("test-farm", (parsed.entries["id"] as JsonValue.Str).value)
        val app = parsed.entries["appearance"] as? JsonValue.Obj
        assertNotNull(app, "appearance section must be written to game.json")
        assertEquals(200.0, (app!!.entries["bodySpriteId"] as JsonValue.Num).value)
        assertEquals(201.0, (app.entries["eyeSpriteId"] as JsonValue.Num).value)
    }
}
