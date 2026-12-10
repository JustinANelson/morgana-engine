package com.morgana.artgen.sprite

import com.morgana.artgen.export.ObjectSpriteExporter
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Files
import java.nio.file.Path

class ObjectSpriteRendererTest {

    @Test
    fun `renders all object sprite kinds and exports 23x4 sheets`(@TempDir tempDir: Path) {
        for (kind in ObjectSpriteKind.entries) {
            val sheet = ObjectSpriteRenderer.renderSheet(ObjectSpriteEntry(id = 1, kind = kind))
            assertEquals(64 * 23, sheet.width)
            assertEquals(64 * 4, sheet.height)
            if (kind == ObjectSpriteKind.INVISIBLE_ANCHOR) {
                assertTrue(sheet.pixels.all { (it and 0xFF) == 0 })
            } else {
                assertTrue(sheet.pixels.any { (it and 0xFF) > 128 }, "ObjectSpriteKind.$kind produced blank sheet")
            }
        }

        val json = """
            {
              "cellWidth": 64,
              "cellHeight": 64,
              "objects": [
                { "id": 16, "kind": "shrine", "primary": "#5a6478", "secondary": "#2d3748", "glow": "#42f0ea" },
                { "id": 19, "kind": "invisible_anchor" }
              ]
            }
        """.trimIndent()
        val spec = ObjectSpriteSpecJson.parse(json)
        val res = ObjectSpriteExporter.export(tempDir, spec)
        assertEquals(2, res.written.size)
        assertTrue(Files.isRegularFile(tempDir.resolve("assets/sprites/16.png")))
        assertTrue(Files.isRegularFile(tempDir.resolve("assets/sprites/19.png")))
        assertTrue(res.uiHeights.containsKey(16))
        assertFalse(res.uiHeights.containsKey(19))
    }
}
