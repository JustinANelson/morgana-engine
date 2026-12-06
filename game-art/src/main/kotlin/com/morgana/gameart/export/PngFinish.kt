package com.morgana.gameart.export

import com.morgana.tilegen.TileImage
import com.morgana.tilegen.export.PngEncoder
import com.morgana.tilegen.material.RmxpFinish
import java.nio.file.Files
import java.nio.file.Path
import javax.imageio.ImageIO

/** Applies [RmxpFinish] to PNG files on disk (CLI `finish-png`), for art that was not drawn by an exporter here. */
object PngFinish {

    /** Reads [path] into a [TileImage] (RGBA8888). */
    fun read(path: Path): TileImage {
        val src = ImageIO.read(path.toFile()) ?: throw IllegalArgumentException("Not a readable image: $path")
        val img = TileImage(src.width, src.height)
        for (y in 0 until src.height) for (x in 0 until src.width) {
            val argb = src.getRGB(x, y)
            img.setPixel(x, y, (argb shl 8) or ((argb ushr 24) and 0xFF))
        }
        return img
    }

    /** `icon` uses [RmxpFinish.finishIcon], `sprite` [RmxpFinish.finishSprite]. */
    fun finish(img: TileImage, kind: String): TileImage = when (kind) {
        "icon" -> RmxpFinish.finishIcon(img)
        "sprite" -> RmxpFinish.finishSprite(img)
        else -> throw IllegalArgumentException("Unknown kind '$kind' (icon or sprite)")
    }

    /** Finishes every `*.png` in [inDir] (or only [names]) into [outDir] under the same names; returns what it wrote. */
    fun finishFolder(inDir: Path, outDir: Path, kind: String, names: List<String>? = null): List<Path> {
        Files.createDirectories(outDir)
        val files = names?.map { inDir.resolve(it) }
            ?: Files.list(inDir).use { s -> s.filter { it.fileName.toString().endsWith(".png") }.sorted().toList() }
        return files.map { file ->
            val target = outDir.resolve(file.fileName.toString())
            PngEncoder.writeToFile(finish(read(file), kind), target)
            target
        }
    }
}
