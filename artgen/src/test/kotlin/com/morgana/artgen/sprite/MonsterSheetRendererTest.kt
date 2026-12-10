package com.morgana.artgen.sprite

import com.morgana.artgen.export.MonsterSheetExporter
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Files
import java.nio.file.Path

class MonsterSheetRendererTest {

    @Test
    fun `renders all monster archetypes and exports 23x4 sheets with uiHeights`(@TempDir tempDir: Path) {
        for (kind in MonsterArchetype.entries) {
            val sheet = MonsterSheetRenderer.renderSheet(MonsterEntry(id = 220, kind = kind, hue = 18f, scale = 0.75f))
            assertEquals(64 * 23, sheet.width)
            assertEquals(64 * 4, sheet.height)
            assertTrue(sheet.pixels.any { (it and 0xFF) > 128 }, "MonsterArchetype.$kind produced blank sheet")
        }

        val json = """
            {
              "cellWidth": 64,
              "cellHeight": 64,
              "monsters": [
                { "id": 220, "kind": "scorpion", "hue": 18, "saturation": 0.55, "valueShift": 0.0, "strength": 0.8, "scale": 0.62 },
                { "id": 260, "kind": "knight_boss", "hue": 220, "saturation": 0.25, "valueShift": 0.0, "strength": 0.6, "scale": 1.02 }
              ]
            }
        """.trimIndent()
        val spec = MonsterSpecJson.parse(json)
        val res = MonsterSheetExporter.export(tempDir, spec)
        assertEquals(2, res.written.size)
        assertTrue(Files.isRegularFile(tempDir.resolve("assets/sprites/220.png")))
        assertTrue(Files.isRegularFile(tempDir.resolve("assets/sprites/260.png")))
        assertTrue((res.uiHeights[260] ?: 0) > (res.uiHeights[220] ?: 0))
    }
}
