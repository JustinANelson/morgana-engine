package com.morgana.persistence

import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapLayer
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.map.TilePlacement
import kotlinx.serialization.KSerializer
import kotlinx.serialization.Serializable
import kotlinx.serialization.SerializationException
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.JsonTransformingSerializer
import kotlinx.serialization.json.contentOrNull
import kotlinx.serialization.json.intOrNull
import kotlinx.serialization.json.jsonPrimitive
import java.nio.file.Files
import java.nio.file.Path
import kotlin.io.path.extension
import kotlin.io.path.isRegularFile
import kotlin.io.path.readText
import kotlin.io.path.writeText

/**
 * The `tiles` block of a map file: the compact, hand-readable form of a map's cells (see [MapFileSerializer]).
 *
 * * [palette]: every distinct tile placement of the map once, referred to by its **1-based** position (0 = nothing).
 * * [layers]: per layer, one string per map row of comma-separated palette numbers, `width` numbers each. A layer with
 *   nothing on it is left out.
 * * [attributes] and [attributeRows]: the same for tile attributes (0 = none); both left out when no tile has one. A tile
 *   with extra attributes ([com.morgana.domain.map.MapCell.extraAttributes]) joins their numbers with `+` after its main
 *   one: `3+7` is attribute 3 plus attribute 7, `0+7` attribute 7 alone as an extra.
 *
 * Only the schema exporter uses this class; the serializer works on the JSON tree.
 */
@Serializable
data class MapFileTiles(
    val palette: List<TilePlacement> = emptyList(),
    val layers: Map<MapLayer, List<String>> = emptyMap(),
    val attributes: List<TileAttribute> = emptyList(),
    val attributeRows: List<String> = emptyList()
)

/**
 * Map files on disk: a map's cells are written as a [MapFileTiles] block named `tiles` instead of the old `cells` list
 * (one JSON object per cell, which made a 100 x 100 map close to a megabyte and impossible to read or diff). The block
 * is a palette of distinct tiles plus one line of numbers per map row and layer, so a pretty-printed file shows the map
 * as a grid and a one-tile change is a one-line diff.
 *
 * Reading accepts both forms (a file with `cells` loads as before), so old maps keep working until they are saved or
 * migrated ([MapFileMigration]). The map model and the wire form ([com.morgana.protocol.PackedMapSerializer]) are unchanged;
 * this is only the file format, used by every reader and writer of map files (`WorldContentRepository.maps`,
 * [ContentLoader], [ContentSchemaExporter]).
 */
object MapFileSerializer : JsonTransformingSerializer<MapDefinition>(MapDefinition.serializer()) {
    private const val CELLS = "cells"
    private const val TILES = "tiles"
    private const val NONE = "none"

    /** Placement fields kept even at their default value, so a palette entry always says which tile it is. */
    private val alwaysKept = setOf("tilesetId", "srcTileX", "srcTileY")
    private val placementDefaults: JsonObject =
        Json { encodeDefaults = true }.encodeToJsonElement(TilePlacement.serializer(), TilePlacement()) as JsonObject

    // ---- writing ----

    override fun transformSerialize(element: JsonElement): JsonElement {
        val obj = element as? JsonObject ?: return element
        val cells = obj[CELLS] as? JsonArray ?: return element
        val width = obj.int("width", 24)
        val out = LinkedHashMap<String, JsonElement>()
        for ((key, value) in obj) {
            if (key == CELLS) out[TILES] = encodeTiles(cells, width) else out[key] = value
        }
        return JsonObject(out)
    }

    private fun encodeTiles(cells: JsonArray, width: Int): JsonObject {
        val palette = ArrayList<JsonElement>()
        val paletteIndex = HashMap<JsonElement, Int>()
        val attributes = ArrayList<JsonElement>()
        val attributeIndex = HashMap<JsonElement, Int>()
        val layerNumbers = MapLayer.entries.associateWith { IntArray(cells.size) }
        val attributeEntries = Array(cells.size) { "0" }
        val usedLayers = HashSet<MapLayer>()

        cells.forEachIndexed { i, cellElement ->
            val cell = cellElement as? JsonObject ?: throw SerializationException("cell $i is not an object")
            (cell["layers"] as? JsonObject)?.forEach { (layerName, placement) ->
                val layer = MapLayer.entries.firstOrNull { it.name == layerName }
                    ?: throw SerializationException("cell $i has unknown layer '$layerName'")
                val compact = compactPlacement(placement)
                layerNumbers.getValue(layer)[i] = paletteIndex.getOrPut(compact) { palette.add(compact); palette.size } // 1-based
                usedLayers += layer
            }
            fun number(a: JsonElement): Int = attributeIndex.getOrPut(a) { attributes.add(a); attributes.size } // 1-based
            val attribute = cell["attribute"]
            val main = if (attribute != null && !isNone(attribute)) number(attribute) else 0
            val extras = (cell["extraAttributes"] as? JsonArray).orEmpty().map { number(it) }
            attributeEntries[i] = if (extras.isEmpty()) main.toString() else (listOf(main) + extras).joinToString("+")
        }

        val out = LinkedHashMap<String, JsonElement>()
        out["palette"] = JsonArray(palette)
        out["layers"] = JsonObject(
            MapLayer.entries.filter { it in usedLayers }.associate { it.name to rows(layerNumbers.getValue(it).map { n -> n.toString() }, width) }
        )
        if (attributes.isNotEmpty()) {
            out["attributes"] = JsonArray(attributes)
            out["attributeRows"] = rows(attributeEntries.asList(), width)
        }
        return JsonObject(out)
    }

    private fun compactPlacement(placement: JsonElement): JsonElement {
        val obj = placement as? JsonObject ?: return placement
        return JsonObject(obj.filter { (k, v) -> k in alwaysKept || placementDefaults[k] != v })
    }

    private fun rows(entries: List<String>, width: Int): JsonArray {
        val w = width.coerceAtLeast(1)
        return JsonArray((entries.indices step w).map { start ->
            JsonPrimitive((start until minOf(start + w, entries.size)).joinToString(",") { entries[it] })
        })
    }

    private fun isNone(attribute: JsonElement): Boolean = when (attribute) {
        is JsonNull -> true
        is JsonObject -> attribute.size == 1 && (attribute["_type"] ?: attribute["type"])?.jsonPrimitive?.contentOrNull == NONE
        is JsonPrimitive -> attribute.contentOrNull == NONE
        else -> false
    }

    // ---- reading ----

    override fun transformDeserialize(element: JsonElement): JsonElement {
        val obj = element as? JsonObject ?: return element
        val tiles = obj[TILES] ?: return element
        if (obj.containsKey(CELLS)) throw SerializationException("a map file has both '$CELLS' and '$TILES'; keep one")
        val tilesObj = tiles as? JsonObject ?: throw SerializationException("'$TILES' must be an object")
        val width = obj.int("width", 24)
        val height = obj.int("height", 18)
        if (width !in 1..MAX_SIDE || height !in 1..MAX_SIDE) throw SerializationException("map size ${width}x$height is out of range")
        val out = LinkedHashMap<String, JsonElement>()
        for ((key, value) in obj) {
            if (key == TILES) out[CELLS] = decodeTiles(tilesObj, width, height) else out[key] = value
        }
        return JsonObject(out)
    }

    private fun decodeTiles(tiles: JsonObject, width: Int, height: Int): JsonArray {
        val palette = (tiles["palette"] ?: JsonArray(emptyList())) as? JsonArray
            ?: throw SerializationException("'tiles.palette' must be a list")
        val attributes = (tiles["attributes"] ?: JsonArray(emptyList())) as? JsonArray
            ?: throw SerializationException("'tiles.attributes' must be a list")
        val layers = (tiles["layers"] ?: JsonObject(emptyMap())) as? JsonObject
            ?: throw SerializationException("'tiles.layers' must be an object")

        val total = width * height
        val layerGrids = LinkedHashMap<String, IntArray>()
        for ((layerName, rowsElement) in layers) {
            layerGrids[layerName] = grid("tiles.layers.$layerName", rowsElement, width, height, palette.size)
        }
        val attributeGrid = tiles["attributeRows"]?.let { stackGrid("tiles.attributeRows", it, width, height, attributes.size) }
        if (attributeGrid == null && attributes.isNotEmpty()) throw SerializationException("'tiles.attributes' without 'tiles.attributeRows'")
        val noAttributes = intArrayOf(0)

        // Cells that look alike share one JsonObject, so even a 256 x 256 map costs little to expand.
        val shared = HashMap<List<Int>, JsonObject>()
        val layerNames = layerGrids.keys.toList()
        val grids = layerGrids.values.toList()
        return JsonArray(List(total) { i ->
            val stack = attributeGrid?.get(i) ?: noAttributes
            val key = ArrayList<Int>(grids.size + stack.size)
            for (g in grids) key.add(g[i])
            for (a in stack) key.add(a)
            shared.getOrPut(key) {
                val cell = LinkedHashMap<String, JsonElement>()
                val placed = LinkedHashMap<String, JsonElement>()
                for (l in layerNames.indices) if (key[l] > 0) placed[layerNames[l]] = palette[key[l] - 1]
                cell["layers"] = JsonObject(placed)
                if (stack[0] > 0) cell["attribute"] = attributes[stack[0] - 1]
                if (stack.size > 1) cell["extraAttributes"] = JsonArray((1 until stack.size).map { attributes[stack[it] - 1] })
                JsonObject(cell)
            }
        })
    }

    /** Calls [each] with the cell index and text of every entry of a row list, checking the row count and widths. */
    private inline fun entries(where: String, rowsElement: JsonElement, width: Int, height: Int, each: (index: Int, x: Int, y: Int, text: String) -> Unit) {
        val rows = rowsElement as? JsonArray ?: throw SerializationException("'$where' must be a list of row strings")
        if (rows.size != height) throw SerializationException("'$where' has ${rows.size} rows; the map is $height tall")
        rows.forEachIndexed { y, rowElement ->
            val text = (rowElement as? JsonPrimitive)?.takeIf { it.isString }?.content
                ?: throw SerializationException("'$where' row ${y + 1} must be a string of comma-separated numbers")
            val parts = text.split(',')
            if (parts.size != width) throw SerializationException("'$where' row ${y + 1} has ${parts.size} numbers; the map is $width wide")
            parts.forEachIndexed { x, part -> each(y * width + x, x, y, part.trim()) }
        }
    }

    private fun number(where: String, x: Int, y: Int, text: String, paletteSize: Int): Int {
        val n = text.trim().toIntOrNull()
            ?: throw SerializationException("'$where' row ${y + 1}, column ${x + 1}: '${text.trim()}' is not a number")
        if (n !in 0..paletteSize) throw SerializationException("'$where' row ${y + 1}, column ${x + 1}: $n is not 0 or a number from 1 to $paletteSize")
        return n
    }

    private fun grid(where: String, rowsElement: JsonElement, width: Int, height: Int, paletteSize: Int): IntArray {
        val out = IntArray(width * height)
        entries(where, rowsElement, width, height) { i, x, y, text -> out[i] = number(where, x, y, text, paletteSize) }
        return out
    }

    /** Like [grid], but an entry may stack numbers with `+` (a tile's main attribute, then its extras; only the first may be 0). */
    private fun stackGrid(where: String, rowsElement: JsonElement, width: Int, height: Int, paletteSize: Int): Array<IntArray> {
        val out = arrayOfNulls<IntArray>(width * height)
        entries(where, rowsElement, width, height) { i, x, y, text ->
            val parts = text.split('+')
            val numbers = IntArray(parts.size) { k -> number(where, x, y, parts[k], paletteSize) }
            for (k in 1 until numbers.size) if (numbers[k] == 0) {
                throw SerializationException("'$where' row ${y + 1}, column ${x + 1}: an extra attribute after '+' cannot be 0")
            }
            out[i] = numbers
        }
        @Suppress("UNCHECKED_CAST")
        return out as Array<IntArray>
    }

    private fun JsonObject.int(key: String, default: Int): Int =
        (this[key] as? JsonPrimitive)?.intOrNull ?: default

    /** Larger than any legal map (256), so a bad size is reported by the map's own rules, but a huge one is refused before allocating. */
    private const val MAX_SIDE = 4096
}

/**
 * Rewrites map files from the old `cells` form to the compact `tiles` form ([MapFileSerializer]). Lossless: each file is
 * decoded, written in the new form, decoded again and compared before it replaces the original, and a file that is
 * already compact or does not load is left alone. It only rewrites the map files it is given; nothing is generated.
 */
object MapFileMigration {
    private val json = Json { prettyPrint = true; ignoreUnknownKeys = true; encodeDefaults = true; classDiscriminator = "_type" }

    data class Result(val migrated: List<Path>, val alreadyCompact: List<Path>, val failed: Map<Path, String>)

    /** Migrates every `*.json` map file in [mapsDir]. With [dryRun] nothing is written. */
    fun migrateDirectory(mapsDir: Path, dryRun: Boolean = false): Result {
        val migrated = mutableListOf<Path>()
        val compact = mutableListOf<Path>()
        val failed = linkedMapOf<Path, String>()
        if (!Files.isDirectory(mapsDir)) return Result(migrated, compact, failed)
        val files = Files.list(mapsDir).use { s -> s.filter { it.isRegularFile() && it.extension == "json" }.sorted().toList() }
        for (file in files) {
            val text = file.readText()
            val tree = try { json.parseToJsonElement(text) } catch (e: Exception) { failed[file] = e.message ?: "not JSON"; continue }
            if ((tree as? JsonObject)?.containsKey("cells") != true) { compact.add(file); continue }
            try {
                val map = json.decodeFromString(MapFileSerializer, text)
                val written = json.encodeToString(MapFileSerializer, map)
                val back = json.decodeFromString(MapFileSerializer, written)
                if (back != map) { failed[file] = "the compact form did not read back identically"; continue }
                if (!dryRun) {
                    val tmp = file.resolveSibling("${file.fileName}.tmp")
                    tmp.writeText(written)
                    Files.move(tmp, file, java.nio.file.StandardCopyOption.REPLACE_EXISTING)
                }
                migrated.add(file)
            } catch (e: Exception) {
                failed[file] = e.message?.lineSequence()?.firstOrNull() ?: e.toString()
            }
        }
        return Result(migrated, compact, failed)
    }
}
