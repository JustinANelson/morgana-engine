package com.morgana.artgen.export

import com.morgana.artgen.sprite.ObjectSpriteRenderer
import com.morgana.artgen.sprite.ObjectSpriteSheetSpec
import java.nio.file.Files
import java.nio.file.Path

/**
 * Exports an [ObjectSpriteSheetSpec] into `<gameDir>/assets/sprites/<id>.png`, writing only listed IDs.
 */
object ObjectSpriteExporter {
    data class Result(val written: List<Path>, val uiHeights: Map<Int, Int>)

    fun export(gameDir: Path, spec: ObjectSpriteSheetSpec): Result {
        val dir = gameDir.resolve("assets/sprites").also { Files.createDirectories(it) }
        val written = mutableListOf<Path>()
        val heights = linkedMapOf<Int, Int>()
        for (entry in spec.objects) {
            val sheet = ObjectSpriteRenderer.renderSheet(entry, spec.frames, spec.cellWidth, spec.cellHeight)
            val out = dir.resolve("${entry.id}.png")
            PngEncoder.writeToFile(sheet, out)
            written.add(out)
            val h = HeroSheetExporter.visibleHeight(sheet, spec.cellWidth, spec.cellHeight)
            if (h > 0) heights[entry.id] = h
        }
        return Result(written, heights)
    }
}
