package com.morgana.artgen.material

import com.morgana.artgen.TileImage
import java.awt.image.BufferedImage
import java.nio.file.Files
import java.nio.file.Path
import javax.imageio.ImageIO
import kotlin.math.abs
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt

/** Target seasonal palette variant derived deterministically from a spring/base tileset sheet. */
enum class SeasonKind { SUMMER, FALL, WINTER }

/**
 * Deterministic HSV/luminance seasonal palette swapper for tileset sheets and multi-tile props.
 * - [SUMMER]: deeper, warmer sunlit greens.
 * - [FALL]: shifts foliage green hues into warm amber, ochre, and russet tones while preserving water/stone/wood.
 * - [WINTER]: cools and desaturates ground and foliage tones, adding crisp snow/frost caps along upper-facing edges.
 */
object SeasonVariantGenerator {

    fun loadPng(path: Path): TileImage {
        val img: BufferedImage = ImageIO.read(path.toFile()) ?: error("Could not read PNG: $path")
        val out = TileImage(img.width, img.height)
        for (y in 0 until img.height) {
            for (x in 0 until img.width) {
                val argb = img.getRGB(x, y)
                val a = (argb ushr 24) and 0xFF
                val r = (argb ushr 16) and 0xFF
                val g = (argb ushr 8) and 0xFF
                val b = argb and 0xFF
                out.setPixel(x, y, (r shl 24) or (g shl 16) or (b shl 8) or a)
            }
        }
        return out
    }

    fun transform(source: TileImage, season: SeasonKind): TileImage {
        val out = TileImage(source.width, source.height)
        val w = source.width
        val h = source.height
        val isOpaque = BooleanArray(w * h) { i -> (source.pixels[i] and 0xFF) > 16 }

        for (y in 0 until h) {
            for (x in 0 until w) {
                val px = source.getPixel(x, y)
                val a = px and 0xFF
                if (a <= 0) continue
                val r = (px ushr 24) and 0xFF
                val g = (px ushr 16) and 0xFF
                val b = (px ushr 8) and 0xFF
                val hsv = rgbToHsv(r, g, b)
                val hue = hsv[0]
                val sat = hsv[1]
                val valF = hsv[2]
                val isFoliageGreen = hue in 62f..168f && sat > 0.14f

                val (nr, ng, nb) = when (season) {
                    SeasonKind.SUMMER -> {
                        if (isFoliageGreen) {
                            hsvToRgb((hue + 6f).coerceIn(0f, 360f), (sat * 1.16f).coerceIn(0f, 1f), (valF * 0.94f).coerceIn(0f, 1f))
                        } else {
                            Triple(
                                (r * 1.03f).roundToInt().coerceIn(0, 255),
                                (g * 1.01f).roundToInt().coerceIn(0, 255),
                                (b * 0.96f).roundToInt().coerceIn(0, 255)
                            )
                        }
                    }
                    SeasonKind.FALL -> {
                        if (isFoliageGreen) {
                            // Map greens smoothly across golden amber (38) -> burnt orange (24) -> russet (16)
                            val t = ((hue - 62f) / 106f).coerceIn(0f, 1f)
                            val newHue = 44f - t * 28f
                            val newSat = (sat * 1.15f).coerceIn(0.2f, 0.9f)
                            val newVal = (valF * 1.04f).coerceIn(0f, 1f)
                            hsvToRgb(newHue, newSat, newVal)
                        } else {
                            Triple(r, g, b)
                        }
                    }
                    SeasonKind.WINTER -> {
                        val topEdge = y == 0 || !isOpaque[(y - 1) * w + x]
                        val nearTopEdge = y > 1 && !isOpaque[(y - 2) * w + x]
                        val isWaterBlue = hue in 182f..238f && sat > 0.22f
                        when {
                            isFoliageGreen && (topEdge || nearTopEdge) -> Triple(236, 242, 249)
                            topEdge && valF > 0.30f && !isWaterBlue -> {
                                // Frost/snow lip along upper-facing opaque edges
                                blendRgb(r, g, b, 232, 240, 250, 0.72f)
                            }
                            isFoliageGreen -> {
                                // Frosted sage-blue winter tone
                                hsvToRgb(204f, (sat * 0.28f).coerceIn(0f, 0.35f), (0.58f + valF * 0.36f).coerceIn(0f, 0.96f))
                            }
                            isWaterBlue -> {
                                hsvToRgb(206f, (sat * 0.78f).coerceIn(0f, 1f), (valF * 1.08f).coerceIn(0f, 0.98f))
                            }
                            else -> {
                                // Gentle cool winter grade
                                val gray = (r * 0.299f + g * 0.587f + b * 0.114f)
                                blendRgb(r, g, b, gray.roundToInt(), (gray * 1.03f).roundToInt().coerceAtMost(255), (gray * 1.12f).roundToInt().coerceAtMost(255), 0.35f)
                            }
                        }
                    }
                }
                out.setPixel(x, y, (nr shl 24) or (ng shl 16) or (nb shl 8) or a)
            }
        }
        return out
    }

    /** Generates seasonal variant PNG files `<baseName>_<season>.png` into `outDir`. */
    fun exportVariants(
        inputPng: Path,
        outDir: Path,
        seasons: List<SeasonKind> = SeasonKind.entries
    ): List<Path> {
        val src = loadPng(inputPng)
        val base = inputPng.fileName.toString().substringBeforeLast('.')
        Files.createDirectories(outDir)
        return seasons.map { season ->
            val outPath = outDir.resolve("${base}_${season.name.lowercase()}.png")
            Files.write(outPath, com.morgana.artgen.export.PngEncoder.encode(transform(src, season)))
            outPath
        }
    }

    private fun blendRgb(r1: Int, g1: Int, b1: Int, r2: Int, g2: Int, b2: Int, t: Float): Triple<Int, Int, Int> = Triple(
        (r1 + (r2 - r1) * t).roundToInt().coerceIn(0, 255),
        (g1 + (g2 - g1) * t).roundToInt().coerceIn(0, 255),
        (b1 + (b2 - b1) * t).roundToInt().coerceIn(0, 255)
    )

    private fun rgbToHsv(r: Int, g: Int, b: Int): FloatArray {
        val rf = r / 255f
        val gf = g / 255f
        val bf = b / 255f
        val cmax = max(rf, max(gf, bf))
        val cmin = min(rf, min(gf, bf))
        val delta = cmax - cmin
        val h = when {
            delta < 1e-5f -> 0f
            cmax == rf -> 60f * (((gf - bf) / delta + 6f) % 6f)
            cmax == gf -> 60f * ((bf - rf) / delta + 2f)
            else -> 60f * ((rf - gf) / delta + 4f)
        }
        val s = if (cmax < 1e-5f) 0f else delta / cmax
        return floatArrayOf(h, s, cmax)
    }

    private fun hsvToRgb(h: Float, s: Float, v: Float): Triple<Int, Int, Int> {
        val c = v * s
        val x = c * (1f - abs((h / 60f) % 2f - 1f))
        val m = v - c
        val (rf, gf, bf) = when {
            h < 60f -> Triple(c, x, 0f)
            h < 120f -> Triple(x, c, 0f)
            h < 180f -> Triple(0f, c, x)
            h < 240f -> Triple(0f, x, c)
            h < 300f -> Triple(x, 0f, c)
            else -> Triple(c, 0f, x)
        }
        return Triple(
            ((rf + m) * 255f).roundToInt().coerceIn(0, 255),
            ((gf + m) * 255f).roundToInt().coerceIn(0, 255),
            ((bf + m) * 255f).roundToInt().coerceIn(0, 255)
        )
    }
}
