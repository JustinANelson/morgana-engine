package com.morgana.artgen.export

import com.morgana.artgen.sprite.MonsterSheetRenderer
import com.morgana.artgen.sprite.MonsterSheetSpec
import java.nio.file.Files
import java.nio.file.Path

/**
 * Exports a [MonsterSheetSpec] into `<gameDir>/assets/sprites/<id>.png`, writing only listed IDs.
 */
object MonsterSheetExporter {
    data class Result(val written: List<Path>, val uiHeights: Map<Int, Int>)

    fun export(gameDir: Path, spec: MonsterSheetSpec): Result {
        val dir = gameDir.resolve("assets/sprites").also { Files.createDirectories(it) }
        val written = mutableListOf<Path>()
        val heights = linkedMapOf<Int, Int>()
        for (entry in spec.monsters) {
            val sheet = MonsterSheetRenderer.renderSheet(entry, spec.frames, spec.cellWidth, spec.cellHeight)
            val out = dir.resolve("${entry.id}.png")
            PngEncoder.writeToFile(sheet, out)
            written.add(out)
            heights[entry.id] = HeroSheetExporter.visibleHeight(sheet, spec.cellWidth, spec.cellHeight)
        }
        return Result(written, heights)
    }
}
