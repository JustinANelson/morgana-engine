package com.morgana.artgen.icon

import com.morgana.artgen.export.IconSheetExporter
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Files
import java.nio.file.Path

class IconRendererTest {

    @Test
    fun `renders all icon kinds and exports only listed ids`(@TempDir tempDir: Path) {
        for (kind in IconKind.entries) {
            val img = IconRenderer.render(IconEntry(id = 1, kind = kind), size = 32, finish = IconFinish.RMXP)
            assertEquals(32, img.width)
            assertEquals(32, img.height)
            assertTrue(hasOpaquePixel(img.pixels), "IconKind.$kind produced blank image")
        }

        val json = """
            {
              "size": 32,
              "finish": "rmxp",
              "colors": { "gold": "#f5c542", "cyan": "#42f0ea" },
              "icons": [
                { "id": 1, "kind": "coin", "primary": "gold", "secondary": "#9a6b18", "accent": "#fff4b8" },
                { "id": 43, "kind": "axe", "primary": "#d4d8e2", "secondary": "#6a4430", "accent": "cyan" }
              ],
              "projectiles": [
                { "id": 3, "kind": "orb", "primary": "cyan", "secondary": "#1e3a8a", "accent": "#e0f2fe" }
              ]
            }
        """.trimIndent()
        val spec = IconSpecJson.parse(json)
        val res = IconSheetExporter.export(tempDir, spec)
        assertEquals(3, res.written.size)
        assertTrue(Files.isRegularFile(tempDir.resolve("assets/icons/1.png")))
        assertTrue(Files.isRegularFile(tempDir.resolve("assets/icons/43.png")))
        assertTrue(Files.isRegularFile(tempDir.resolve("assets/projectiles/3.png")))
    }

    private fun hasOpaquePixel(pixels: IntArray): Boolean = pixels.any { (it and 0xFF) > 128 }
}
