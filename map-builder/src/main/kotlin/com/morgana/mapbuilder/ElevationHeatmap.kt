package com.morgana.mapbuilder

import com.morgana.domain.map.TileAttribute
import java.awt.Color
import java.awt.Font
import java.awt.image.BufferedImage
import java.nio.file.Files
import java.nio.file.Path
import java.nio.file.Paths
import javax.imageio.ImageIO
import kotlin.math.floor

/**
 * Elevation heatmap input & output utilities for [MapCompiler]:
 * - [sampleImageField] loads a PNG/JPG heightmap (luminance 0..1, bilinear filtered) into a map's float field.
 * - [renderSingle] / [renderWorld] export color-coded topographic elevation heatmaps with terrace contour lines
 *   and optional resource-node overlays so map authors can visually inspect elevation & noise-clustered resources.
 */
object ElevationHeatmap {

    private data class Stop(val t: Float, val r: Int, val g: Int, val b: Int)

    private val HYPSOMETRIC_RAMP = listOf(
        Stop(0.00f, 16, 42, 92),     // Deep sea
        Stop(0.28f, 36, 107, 179),   // Coastal water
        Stop(0.32f, 224, 210, 148),  // Beach / shore
        Stop(0.36f, 76, 153, 78),    // Lowland grass
        Stop(0.54f, 148, 189, 86),   // Upland meadow
        Stop(0.68f, 217, 168, 84),   // Foothills
        Stop(0.80f, 194, 102, 54),   // Highlands
        Stop(0.90f, 138, 74, 58),    // Steep rock / scree
        Stop(0.96f, 184, 180, 178),  // Alpine ridge
        Stop(1.00f, 246, 249, 252)   // Snow peak
    )

    /** Maps a normalized 0..1 elevation value to an ARGB hypsometric heatmap color. */
    fun colorForElevation(v: Float): Int {
        val clamped = v.coerceIn(0f, 1f)
        for (i in 0 until HYPSOMETRIC_RAMP.size - 1) {
            val a = HYPSOMETRIC_RAMP[i]
            val b = HYPSOMETRIC_RAMP[i + 1]
            if (clamped <= b.t) {
                val f = if (b.t > a.t) (clamped - a.t) / (b.t - a.t) else 0f
                val r = (a.r + (b.r - a.r) * f).toInt().coerceIn(0, 255)
                val g = (a.g + (b.g - a.g) * f).toInt().coerceIn(0, 255)
                val bl = (a.b + (b.b - a.b) * f).toInt().coerceIn(0, 255)
                return (0xFF shl 24) or (r shl 16) or (g shl 8) or bl
            }
        }
        val last = HYPSOMETRIC_RAMP.last()
        return (0xFF shl 24) or (last.r shl 16) or (last.g shl 8) or last.b
    }

    /**
     * Loads a heightmap image from [path] (resolved relative to [baseDir] when not absolute) and samples it with
     * bilinear interpolation into a [w] x [h] float array in 0..1.
     */
    fun sampleImageField(
        path: String,
        w: Int,
        h: Int,
        worldX: Int?,
        worldY: Int?,
        worldMapped: Boolean,
        worldWidth: Int,
        worldHeight: Int,
        baseDir: Path? = null
    ): FloatArray {
        val rawPath = Paths.get(path)
        val resolved = if (rawPath.isAbsolute || baseDir == null) rawPath else baseDir.resolve(rawPath)
        if (!Files.exists(resolved)) {
            throw RecipeException("Elevation heatmap file not found: $resolved")
        }
        val img = ImageIO.read(resolved.toFile())
            ?: throw RecipeException("Unable to decode elevation heatmap image: $resolved")
        return sampleBufferedImage(img, w, h, worldX, worldY, worldMapped, worldWidth, worldHeight)
    }

    /** Pure in-memory image sampling (also used directly by unit tests). */
    fun sampleBufferedImage(
        img: BufferedImage,
        w: Int,
        h: Int,
        worldX: Int?,
        worldY: Int?,
        worldMapped: Boolean,
        worldWidth: Int,
        worldHeight: Int
    ): FloatArray {
        val iw = img.width
        val ih = img.height
        val out = FloatArray(w * h)
        val ox = if (worldMapped && worldX != null) worldX else 0
        val oy = if (worldMapped && worldY != null) worldY else 0
        val denomW = (if (worldMapped && worldX != null) worldWidth else w).coerceAtLeast(1)
        val denomH = (if (worldMapped && worldY != null) worldHeight else h).coerceAtLeast(1)

        fun luma(ix: Int, iy: Int): Float {
            val rgb = img.getRGB(ix.coerceIn(0, iw - 1), iy.coerceIn(0, ih - 1))
            val r = (rgb ushr 16) and 0xFF
            val g = (rgb ushr 8) and 0xFF
            val b = rgb and 0xFF
            return (0.299f * r + 0.587f * g + 0.114f * b) / 255f
        }

        for (y in 0 until h) {
            val v = ((oy + y + 0.5f) / denomH).coerceIn(0f, 1f) * (ih - 1).coerceAtLeast(0)
            val y0 = floor(v).toInt()
            val y1 = (y0 + 1).coerceAtMost(ih - 1)
            val fy = v - y0
            for (x in 0 until w) {
                val u = ((ox + x + 0.5f) / denomW).coerceIn(0f, 1f) * (iw - 1).coerceAtLeast(0)
                val x0 = floor(u).toInt()
                val x1 = (x0 + 1).coerceAtMost(iw - 1)
                val fx = u - x0
                val top = luma(x0, y0) * (1f - fx) + luma(x1, y0) * fx
                val bot = luma(x0, y1) * (1f - fx) + luma(x1, y1) * fx
                out[y * w + x] = (top * (1f - fy) + bot * fy).coerceIn(0f, 1f)
            }
        }
        return out
    }

    /** Renders a single compiled map's elevation field as a color-coded PNG with contour lines and optional resources. */
    fun renderSingle(
        built: MapCompiler.Built,
        fieldName: String = "height",
        overlayResources: Boolean = true
    ): BufferedImage {
        return renderWorld(listOf(built), fieldName = fieldName, overlayResources = overlayResources, drawGrid = false)
    }

    /**
     * Stitches one or more compiled maps by their `(worldX, worldY)` coordinates into a unified topographic elevation
     * heatmap image, drawing dark contour lines at terrace thresholds and optional resource-node markers.
     */
    fun renderWorld(
        builts: List<MapCompiler.Built>,
        fieldName: String = "height",
        overlayResources: Boolean = true,
        drawGrid: Boolean = true
    ): BufferedImage {
        require(builts.isNotEmpty()) { "renderWorld requires at least one compiled map" }
        val minX = builts.minOf { it.map.worldX ?: 0 }
        val minY = builts.minOf { it.map.worldY ?: 0 }
        val maxX = builts.maxOf { (it.map.worldX ?: 0) + it.map.width }
        val maxY = builts.maxOf { (it.map.worldY ?: 0) + it.map.height }
        val totalW = (maxX - minX).coerceAtLeast(1)
        val totalH = (maxY - minY).coerceAtLeast(1)

        val img = BufferedImage(totalW, totalH, BufferedImage.TYPE_INT_ARGB)
        val g = img.createGraphics()
        g.color = Color(12, 20, 34)
        g.fillRect(0, 0, totalW, totalH)

        for (built in builts) {
            val map = built.map
            val w = map.width
            val h = map.height
            val ox = (map.worldX ?: 0) - minX
            val oy = (map.worldY ?: 0) - minY
            val field = built.fields[fieldName]
            val contours = built.terraceThresholds.ifEmpty { listOf(0.32f, 0.55f, 0.72f, 0.85f) }

            for (y in 0 until h) {
                for (x in 0 until w) {
                    val v = field?.get(y * w + x) ?: 0.5f
                    var argb = colorForElevation(v)
                    if (field != null && isContour(field, w, h, x, y, contours)) {
                        argb = darken(argb, 0.52f)
                    }
                    img.setRGB(ox + x, oy + y, argb)
                }
            }

            if (overlayResources) {
                for (y in 0 until h) {
                    for (x in 0 until w) {
                        val attr = map.cells[y * w + x].attribute
                        if (attr is TileAttribute.ResourceNode) {
                            val dotColor = resourceDotColor(attr.resourceId)
                            for (dy in 0..1) for (dx in 0..1) {
                                val px = ox + x + dx
                                val py = oy + y + dy
                                if (px in 0 until totalW && py in 0 until totalH) {
                                    img.setRGB(px, py, dotColor)
                                }
                            }
                        }
                    }
                }
            }
        }

        if (drawGrid && builts.size > 1) {
            g.color = Color(255, 255, 255, 55)
            g.font = Font("SansSerif", Font.BOLD, 11)
            for (built in builts) {
                val map = built.map
                val ox = (map.worldX ?: 0) - minX
                val oy = (map.worldY ?: 0) - minY
                g.drawRect(ox, oy, map.width - 1, map.height - 1)
                g.color = Color(0, 0, 0, 150)
                g.drawString("#${map.id}", ox + 5, oy + 15)
                g.color = Color(255, 255, 255, 215)
                g.drawString("#${map.id}", ox + 4, oy + 14)
                g.color = Color(255, 255, 255, 55)
            }
        }

        g.dispose()
        return img
    }

    /** Writes [img] as a PNG file, creating parent directories if needed. */
    fun writePng(img: BufferedImage, output: Path) {
        output.parent?.let { Files.createDirectories(it) }
        ImageIO.write(img, "png", output.toFile())
    }

    private fun isContour(field: FloatArray, w: Int, h: Int, x: Int, y: Int, thresholds: List<Float>): Boolean {
        val v = field[y * w + x]
        val rx = if (x + 1 < w) field[y * w + (x + 1)] else v
        val by = if (y + 1 < h) field[(y + 1) * w + x] else v
        for (t in thresholds) {
            if ((v < t && (rx >= t || by >= t)) || (v >= t && (rx < t || by < t))) return true
        }
        return false
    }

    private fun darken(argb: Int, factor: Float): Int {
        val r = (((argb ushr 16) and 0xFF) * factor).toInt().coerceIn(0, 255)
        val g = (((argb ushr 8) and 0xFF) * factor).toInt().coerceIn(0, 255)
        val b = ((argb and 0xFF) * factor).toInt().coerceIn(0, 255)
        return (0xFF shl 24) or (r shl 16) or (g shl 8) or b
    }

    private fun resourceDotColor(resourceId: Int): Int {
        val palette = intArrayOf(
            0xFF22C55E.toInt(), // Emerald green
            0xFFF59E0B.toInt(), // Amber / ore
            0xFF38BDF8.toInt(), // Sky cyan
            0xFFF43F5E.toInt(), // Rose
            0xFFA855F7.toInt(), // Violet
            0xFFEAB308.toInt()  // Gold
        )
        return palette[Math.floorMod(resourceId, palette.size)]
    }
}
