package com.morgana.gameart.export

import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.io.File
import java.nio.file.Path

/** Every character creation style must look different: a player cycling styles has to see each one. */
class LpcAppearanceStylesTest {
    @Test
    fun `each hair, shirt and pants style draws its own sheet`(@TempDir dir: Path) {
        val game = dir.toFile()
        LpcRpgArtExporter.exportAll(dir, parts = setOf(LpcRpgArtExporter.Part.APPEARANCE))
        fun distinct(ids: IntRange) =
            ids.map { File(game, "assets/paperdolls/$it.png").readBytes().toList() }.toSet().size

        assertEquals(6, distinct(40..45), "hairstyles")
        assertEquals(3, distinct(50..52), "shirts")
        assertEquals(3, distinct(60..62), "pants")
    }
}
