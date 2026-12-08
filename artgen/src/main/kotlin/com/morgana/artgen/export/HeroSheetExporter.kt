package com.morgana.artgen.export

import com.morgana.artgen.TileImage
import com.morgana.artgen.sprite.hero.HeroRenderer
import com.morgana.artgen.sprite.hero.HeroSheetSpec
import java.nio.file.Files
import java.nio.file.Path

/**
 * Writes a [HeroSheetSpec] into a game: every body to `assets/sprites/<id>.png` and every gear piece to
 * `assets/paperdolls/<id>.png`. It writes only the ids the spec lists (those files belong to the spec; draw hand-made art
 * in other ids, or mark a body `"sheet": false` to keep it only for fitting gear) and never deletes anything.
 */
object HeroSheetExporter {
    data class Result(val written: List<Path>, val uiHeights: Map<Int, Int>)

    fun export(gameDir: Path, spec: HeroSheetSpec): Result {
        val sprites = gameDir.resolve("assets/sprites").also { Files.createDirectories(it) }
        val dolls = gameDir.resolve("assets/paperdolls").also { Files.createDirectories(it) }
        val written = mutableListOf<Path>()
        val heights = linkedMapOf<Int, Int>()
        for (b in spec.bodies) {
            if (!b.sheet) continue // a body kept only to fit gear to; its sprite id holds hand-drawn art
            val sheet = HeroRenderer.sheet(b.look, spec.frames, cellW = spec.cellWidth, cellH = spec.cellHeight)
            val f = sprites.resolve("${b.id}.png")
            PngEncoder.writeToFile(sheet, f)
            written.add(f)
            heights[b.id] = visibleHeight(sheet, spec.cellWidth, spec.cellHeight)
        }
        for (g in spec.gear) {
            val f = dolls.resolve("${g.id}.png")
            PngEncoder.writeToFile(HeroRenderer.sheet(spec.bodyFor(g), spec.frames, g, spec.cellWidth, spec.cellHeight), f)
            written.add(f)
        }
        return Result(written, heights)
    }

    /** How tall the figure stands in the first (idle, facing down) cell, for the game's `sprites.uiHeights`. */
    fun visibleHeight(sheet: TileImage, cellWidth: Int, cellHeight: Int): Int {
        for (y in 0 until cellHeight) for (x in 0 until cellWidth) if ((sheet.getPixel(x, y) and 0xFF) != 0) return cellHeight - y
        return 0
    }
}
