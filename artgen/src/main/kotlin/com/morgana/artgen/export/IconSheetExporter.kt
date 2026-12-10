package com.morgana.artgen.export

import com.morgana.artgen.icon.IconRenderer
import com.morgana.artgen.icon.IconSheetSpec
import java.nio.file.Files
import java.nio.file.Path

/**
 * Exports an [IconSheetSpec] into a game folder:
 * `assets/icons/<id>.png` and `assets/projectiles/<id>.png`, writing only the listed IDs.
 */
object IconSheetExporter {
    data class Result(val written: List<Path>)

    fun export(gameDir: Path, spec: IconSheetSpec): Result {
        val iconsDir = gameDir.resolve("assets/icons").also { Files.createDirectories(it) }
        val projDir = gameDir.resolve("assets/projectiles").also { Files.createDirectories(it) }
        val written = mutableListOf<Path>()

        for (entry in spec.icons) {
            val out = iconsDir.resolve("${entry.id}.png")
            PngEncoder.writeToFile(IconRenderer.render(entry, spec.size, spec.finish), out)
            written.add(out)
        }
        for (entry in spec.projectiles) {
            val out = projDir.resolve("${entry.id}.png")
            PngEncoder.writeToFile(IconRenderer.render(entry, spec.size, spec.finish), out)
            written.add(out)
        }
        return Result(written)
    }
}
