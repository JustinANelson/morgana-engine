package com.morgana.artgen.export

import com.morgana.artgen.vfx.VfxRenderer
import com.morgana.artgen.vfx.VfxSheetSpec
import java.nio.file.Files
import java.nio.file.Path

/**
 * Exports a [VfxSheetSpec] into `<gameDir>/assets/animations/<id>.png`, writing only listed IDs.
 */
object VfxSheetExporter {
    data class Result(val written: List<Path>)

    fun export(gameDir: Path, spec: VfxSheetSpec): Result {
        val dir = gameDir.resolve("assets/animations").also { Files.createDirectories(it) }
        val written = mutableListOf<Path>()
        for (entry in spec.effects) {
            val out = dir.resolve("${entry.id}.png")
            PngEncoder.writeToFile(VfxRenderer.renderStrip(entry, spec.cellSize, spec.frames), out)
            written.add(out)
        }
        return Result(written)
    }
}
