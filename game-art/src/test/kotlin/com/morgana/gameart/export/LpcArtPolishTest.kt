package com.morgana.gameart.export

import com.morgana.tilegen.TileImage
import com.morgana.tilegen.export.PngEncoder
import com.morgana.tilegen.material.PaletteRamp
import com.morgana.tilegen.material.PixelStyle
import com.morgana.tilegen.material.RmxpFinish
import com.morgana.tilegen.sprite.Direction8
import com.morgana.tilegen.sprite.PaperDollAction
import com.morgana.tilegen.sprite.PaperDollJob
import com.morgana.tilegen.sprite.PaperDollLoadout
import com.morgana.tilegen.sprite.PaperDollProportions
import com.morgana.tilegen.sprite.PaperDollSlot
import com.morgana.tilegen.sprite.PaperDollSpriteGenerator
import com.morgana.tilegen.sprite.PaperDollThemes
import org.junit.jupiter.api.Assertions.assertArrayEquals
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Path

class LpcArtPolishTest {

    @Test
    fun `every effect is a deterministic five-frame strip with drawing in every frame and a translucent glow`() {
        val first = VfxArt.all()
        val second = VfxArt.all()
        assertEquals((1..7).toList(), first.keys.toList())
        for ((id, strip) in first) {
            assertEquals(VfxArt.CELL * VfxArt.FRAMES, strip.width, "effect $id width")
            assertEquals(VfxArt.CELL, strip.height, "effect $id height")
            assertArrayEquals(second.getValue(id).pixels, strip.pixels, "effect $id is deterministic")
            for (f in 0 until VfxArt.FRAMES) {
                val cell = strip.crop(f * VfxArt.CELL, 0, VfxArt.CELL, VfxArt.CELL)
                assertTrue(cell.pixels.any { (it and 0xFF) > 0 }, "effect $id frame $f is not empty")
            }
            assertTrue(strip.pixels.any { (it and 0xFF) in 1..230 }, "effect $id has translucent glow pixels")
        }
    }

    @Test
    fun `dressed NPCs wear their theme's outfit instead of the base loadout's`() {
        val baseTheme = PaperDollThemes.NEUTRAL_THEME.copy(style = PixelStyle.MORGANA, proportions = PaperDollProportions.LPC_64X64)
        val base = PaperDollLoadout(job = PaperDollJob.HERO, theme = baseTheme)
        val blue = PaletteRamp.fromBaseColor(PaletteRamp.rgba(40, 80, 200), steps = 6)
        val npc = base.copy(theme = baseTheme.copy(outfitPalette = blue))

        // The bug: copy(theme = ...) keeps the base's own outfit palette, which wins in effectiveTheme().
        assertEquals(base.outfitPalette, npc.effectiveTheme().outfitPalette)
        val fixed = LpcRpgArtExporter.dressed(npc)
        assertEquals(blue, fixed.effectiveTheme().outfitPalette)
        assertTrue(fixed.effectiveTheme().secondaryPalette != baseTheme.secondaryPalette, "trousers follow the outfit")

        val doll = PaperDollSpriteGenerator(seed = 1L, tileSize = 64, tileHeight = 64)
        val torso = doll.generateLayeredFrame(fixed, Direction8.S, PaperDollAction.IDLE, 0, PixelStyle.MORGANA).first
            .getValue(PaperDollSlot.TORSO)
        val bluish = torso.pixels.count { p ->
            (p and 0xFF) > 0 && ((p ushr 8) and 0xFF) > ((p ushr 24) and 0xFF) + 30
        }
        assertTrue(bluish > 20, "the torso is drawn in the blue outfit ($bluish blue pixels)")
    }

    @Test
    fun `finish-png reads a png, applies the icon finish and writes it to another folder`(@TempDir dir: Path) {
        val icon = TileImage(8, 8)
        for (y in 2 until 6) for (x in 2 until 6) icon.setPixel(x, y, PaletteRamp.rgba(200, 80, 60))
        val inDir = dir.resolve("in")
        java.nio.file.Files.createDirectories(inDir)
        PngEncoder.writeToFile(icon, inDir.resolve("1.png"))

        assertArrayEquals(icon.pixels, PngFinish.read(inDir.resolve("1.png")).pixels)
        val written = PngFinish.finishFolder(inDir, dir.resolve("out"), "icon")
        assertEquals(1, written.size)
        assertArrayEquals(RmxpFinish.finishIcon(icon).pixels, PngFinish.read(written.single()).pixels)
    }
}
