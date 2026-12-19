package com.morgana.artgen.material

import com.morgana.artgen.TileImage
import com.morgana.artgen.export.PngEncoder
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Files
import java.nio.file.Path

class SeasonVariantGeneratorTest {

    @Test
    fun `seasonal variants transform foliage deterministically while keeping transparency`() {
        val src = TileImage(32, 32)
        // Paint a green leafy block below transparent sky
        for (y in 8 until 28) {
            for (x in 6 until 26) {
                src.setPixel(x, y, 0x4EA048FF)
            }
        }
        val summer = SeasonVariantGenerator.transform(src, SeasonKind.SUMMER)
        val fall = SeasonVariantGenerator.transform(src, SeasonKind.FALL)
        val winter = SeasonVariantGenerator.transform(src, SeasonKind.WINTER)

        // Transparent sky stays transparent
        assertEquals(0, summer.getPixel(0, 0) and 0xFF)
        assertEquals(0, fall.getPixel(0, 0) and 0xFF)
        assertEquals(0, winter.getPixel(0, 0) and 0xFF)

        // Fall turns green foliage warmer (R > G or R significantly increased)
        val fallPx = fall.getPixel(16, 16)
        val fallR = (fallPx ushr 24) and 0xFF
        val fallB = (fallPx ushr 8) and 0xFF
        assertTrue(fallR > fallB + 40, "fall foliage should shift warm (R=$fallR, B=$fallB)")

        // Winter adds bright snow cap along the top edge (y = 8)
        val snowPx = winter.getPixel(16, 8)
        assertTrue(((snowPx ushr 24) and 0xFF) > 220, "winter top edge should carry snow cap")
        assertFalse(summer.pixels.contentEquals(fall.pixels))
        assertFalse(fall.pixels.contentEquals(winter.pixels))
    }

    @Test
    fun `exportVariants writes summer, fall, and winter PNGs`(@TempDir tempDir: Path) {
        val img = TileImage(16, 16)
        img.setPixel(8, 8, 0x4EA048FF)
        val input = tempDir.resolve("meadow.png")
        Files.write(input, PngEncoder.encode(img))

        val outDir = tempDir.resolve("seasons")
        val written = SeasonVariantGenerator.exportVariants(input, outDir)
        assertEquals(3, written.size)
        for (s in listOf("summer", "fall", "winter")) {
            assertTrue(Files.isRegularFile(outDir.resolve("meadow_${s}.png")))
        }
    }
}
