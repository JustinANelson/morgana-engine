package com.morgana.artgen.vfx

import com.morgana.artgen.export.VfxSheetExporter
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Files
import java.nio.file.Path

class VfxRendererTest {

    @Test
    fun `renders all vfx kinds as horizontal strips and exports to animations`(@TempDir tempDir: Path) {
        for (kind in VfxKind.entries) {
            val strip = VfxRenderer.renderStrip(VfxEntry(id = 1, kind = kind), cellSize = 48, frames = 5)
            assertEquals(240, strip.width)
            assertEquals(48, strip.height)
            assertTrue(strip.pixels.any { (it and 0xFF) > 20 }, "VfxKind.$kind produced blank strip")
        }

        val json = """
            {
              "cellSize": 48,
              "frames": 5,
              "effects": [
                { "id": 1, "kind": "fire_burst", "primary": "#ff8c2a", "secondary": "#cc331a", "core": "#fff8d6", "seed": 11 },
                { "id": 18, "kind": "phase_blink", "primary": "#42f0ea", "secondary": "#2563eb", "core": "#ffffff", "seed": 18 }
              ]
            }
        """.trimIndent()
        val spec = VfxSpecJson.parse(json)
        val res = VfxSheetExporter.export(tempDir, spec)
        assertEquals(2, res.written.size)
        assertTrue(Files.isRegularFile(tempDir.resolve("assets/animations/1.png")))
        assertTrue(Files.isRegularFile(tempDir.resolve("assets/animations/18.png")))
    }
}
