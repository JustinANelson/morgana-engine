package com.morgana.client.editor.forms

import com.morgana.domain.map.AutotileDefinition
import com.morgana.domain.map.AutotileLayout
import com.morgana.domain.map.TileAnimation
import com.morgana.domain.map.TileProperties
import com.morgana.domain.map.TilesetDefinition
import com.morgana.protocol.WorldContentCatalogDto

/**
 * The tileset form: what the tiles of one sheet are (a [TilesetDefinition], `data/tilesets/tileset_<id>.json`). The id is
 * the sheet's number, so a new document takes the first sheet that has none.
 *
 * Tile properties are lines, one rectangle each, later lines overriding earlier ones as in the file:
 * `x,y [WxH] [blocks|open] [flat|standing] [material=stone] [frames=4] [speed=150] [step=1] [tags=door,wall]`.
 * Autotiles are lines too: `name [blob|cardinal] x,y [columns=8] [joins=a,b] [edges=no]`; pieces a file placed with
 * `cells` are kept for an autotile of the same name.
 */
object TilesetForm : ContentForm<TilesetDefinition> {
    override val title = "Tilesets"
    override val noun = "tileset"
    override val firstId = 1

    override fun sections(context: FormContext): List<FormSection> = listOf(
        FormSection("Tileset", listOf(
            FormField("name", "Name", FormFieldType.TEXT, required = true, hint = "The number is the sheet's: assets/tilesets/<number>.png."),
            FormField("defaultMaterial", "Material of every tile", FormFieldType.TEXT, hint = "Footstep sound footstep_<material> (dirt, stone, wood, grass, water...). Empty for the default.")
        )),
        FormSection("Tile properties", listOf(
            FormField("tiles", "Tiles", FormFieldType.LINES, hint = "One rectangle per line; later lines win. x,y [WxH] then any of: blocks, open, flat, standing, " +
                "material=stone, frames=4, speed=150, step=1, tags=door,wall. Example: 0,2 8x1 blocks tags=wall. " +
                "Point at a tile in the Tileset panel to see its x, y.")
        )),
        FormSection("Autotiles", listOf(
            FormField("autotiles", "Autotiles", FormFieldType.LINES, hint = "One per line: name [blob|cardinal] x,y [columns=8] [joins=path,bridge] [edges=no]. " +
                "x,y is the first piece; the pieces follow in tilegen's order. Example: water blob 0,8")
        ))
    )

    override fun idOf(definition: TilesetDefinition) = definition.id
    override fun nameOf(definition: TilesetDefinition) = definition.name
    override fun create(id: Int, context: FormContext) = TilesetDefinition(id = id, name = "Tileset $id")
    override fun all(catalog: WorldContentCatalogDto) = catalog.tilesets.sortedBy { it.id }

    /** The first sheet the game has that no document describes yet; past the last document when every sheet has one. */
    override fun nextId(existing: List<TilesetDefinition>, context: FormContext): Int {
        val used = existing.map { it.id }.toSet()
        return context.tilesetSheetIds.sorted().firstOrNull { it !in used } ?: super.nextId(existing, context)
    }

    override fun valuesOf(definition: TilesetDefinition, context: FormContext): Map<String, String> = mapOf(
        "name" to definition.name, "defaultMaterial" to definition.defaultMaterial,
        "tiles" to formatTiles(definition.tiles), "autotiles" to formatAutotiles(definition.autotiles)
    )

    override fun apply(definition: TilesetDefinition, values: Map<String, String>, context: FormContext): TilesetDefinition = definition.copy(
        name = FormRules.text(values, "name", definition.name).ifBlank { definition.name },
        defaultMaterial = FormRules.text(values, "defaultMaterial", definition.defaultMaterial),
        tiles = values["tiles"]?.let { parseTiles(it).entries } ?: definition.tiles,
        autotiles = values["autotiles"]?.let { text ->
            parseAutotiles(text).entries.map { a -> definition.autotiles.firstOrNull { it.name == a.name }?.let { a.copy(cells = it.cells) } ?: a }
        } ?: definition.autotiles
    )

    override fun extraProblems(values: Map<String, String>, context: FormContext): List<String> {
        val out = ArrayList<String>()
        val material = values["defaultMaterial"]?.trim().orEmpty()
        if (material.isNotEmpty() && !TilesetDefinition.NAME_PATTERN.matches(material)) out += "Material: use lowercase letters, digits and _"
        out += parseTiles(values["tiles"].orEmpty()).problems
        val autos = parseAutotiles(values["autotiles"].orEmpty())
        out += autos.problems
        autos.entries.forEachIndexed { i, a -> for ((_, message) in com.morgana.domain.map.Autotiler.problems(a)) out += "Autotile line ${i + 1}: $message" }
        val seen = HashSet<String>()
        for (a in autos.entries) if (!seen.add(a.name)) { out += "Two autotiles are named '${a.name}'"; break }
        return out
    }

    // ---- tile lines ----

    class Parsed<E>(val entries: List<E>, val problems: List<String>)

    private val POSITION = Regex("^(\\d+),(\\d+)$")
    private val SIZE = Regex("^(\\d+)x(\\d+)$")

    fun parseTiles(text: String): Parsed<TileProperties> {
        val entries = ArrayList<TileProperties>()
        val problems = ArrayList<String>()
        lines(text).forEachIndexed { index, line ->
            val at = "Tiles line ${index + 1}"
            val parts = line.split(Regex("\\s+"))
            val pos = POSITION.matchEntire(parts[0])
            if (pos == null) { problems += "$at: start with the tile's position, x,y (for example 3,2)"; return@forEachIndexed }
            var t = TileProperties(x = pos.groupValues[1].toInt(), y = pos.groupValues[2].toInt())
            var ok = true
            for (word in parts.drop(1)) {
                val size = SIZE.matchEntire(word)
                val key = word.substringBefore('=')
                val value = word.substringAfter('=', "")
                fun number(range: IntRange): Int? = value.toIntOrNull()?.takeIf { it in range }
                    ?: run { problems += "$at: $key must be a whole number from ${range.first} to ${range.last}"; ok = false; null }
                when {
                    size != null -> t = t.copy(width = size.groupValues[1].toInt(), height = size.groupValues[2].toInt())
                    word == "blocks" -> t = t.copy(blocks = true)
                    word == "open" -> t = t.copy(blocks = false)
                    word == "flat" -> t = t.copy(flat = true)
                    word == "standing" -> t = t.copy(flat = false)
                    key == "material" && value.isNotEmpty() -> t = t.copy(material = value)
                    key == "frames" -> number(1..TileAnimation.MAX_FRAMES)?.let { t = t.copy(animationFrames = it) }
                    key == "speed" -> number(TileAnimation.MIN_SPEED_MS..TileAnimation.MAX_SPEED_MS)?.let { t = t.copy(animationSpeedMs = it) }
                    key == "step" -> number(1..TileAnimation.MAX_FRAME_STEP)?.let { t = t.copy(animationFrameStep = it) }
                    key == "tags" && value.isNotEmpty() -> t = t.copy(tags = t.tags + value.split(',').map { it.trim() }.filter { it.isNotEmpty() })
                    else -> { problems += "$at: '$word' is not a size (8x2), blocks, open, flat, standing, material=, frames=, speed=, step= or tags="; ok = false }
                }
            }
            val names = listOfNotNull(t.material) + t.tags
            names.firstOrNull { !TilesetDefinition.NAME_PATTERN.matches(it) }?.let { problems += "$at: '$it' must be lowercase letters, digits and _"; ok = false }
            if (t.width !in 1..TilesetDefinition.MAX_SPAN || t.height !in 1..TilesetDefinition.MAX_SPAN) {
                problems += "$at: width and height must be 1 to ${TilesetDefinition.MAX_SPAN}"; ok = false
            }
            if (ok && t.blocks == null && t.material == null && t.flat == null && t.animationFrames == null && t.animationSpeedMs == null &&
                t.animationFrameStep == null && t.tags.isEmpty()) {
                problems += "$at: say what the tiles are (blocks, flat, material=..., tags=...)"; ok = false
            }
            if (ok) entries += t
        }
        return Parsed(entries, problems)
    }

    /** Every entry on one line, in the order the file has them, so a document round-trips exactly. */
    fun formatTiles(tiles: List<TileProperties>): String = tiles.joinToString("\n") { t ->
        buildList {
            add("${t.x},${t.y}")
            if (t.width != 1 || t.height != 1) add("${t.width}x${t.height}")
            t.blocks?.let { add(if (it) "blocks" else "open") }
            t.flat?.let { add(if (it) "flat" else "standing") }
            t.material?.let { add("material=$it") }
            t.animationFrames?.let { add("frames=$it") }
            t.animationSpeedMs?.let { add("speed=$it") }
            t.animationFrameStep?.let { add("step=$it") }
            if (t.tags.isNotEmpty()) add("tags=${t.tags.joinToString(",")}")
        }.joinToString(" ")
    }

    // ---- autotile lines ----

    fun parseAutotiles(text: String): Parsed<AutotileDefinition> {
        val entries = ArrayList<AutotileDefinition>()
        val problems = ArrayList<String>()
        lines(text).forEachIndexed { index, line ->
            val at = "Autotiles line ${index + 1}"
            val parts = line.split(Regex("\\s+"))
            var a = AutotileDefinition(name = parts[0])
            var placed = false
            var ok = true
            for (word in parts.drop(1)) {
                val pos = POSITION.matchEntire(word)
                val key = word.substringBefore('=')
                val value = word.substringAfter('=', "")
                when {
                    pos != null -> { a = a.copy(x = pos.groupValues[1].toInt(), y = pos.groupValues[2].toInt()); placed = true }
                    word == "blob" -> a = a.copy(layout = AutotileLayout.BLOB_47)
                    word == "cardinal" -> a = a.copy(layout = AutotileLayout.CARDINAL_16)
                    key == "columns" && value.toIntOrNull() != null -> a = a.copy(columns = value.toInt())
                    key == "joins" && value.isNotEmpty() -> a = a.copy(joins = value.split(',').map { it.trim() }.filter { it.isNotEmpty() })
                    key == "edges" && value in setOf("yes", "no") -> a = a.copy(edgesJoin = value == "yes")
                    else -> { problems += "$at: '$word' is not blob, cardinal, x,y, columns=, joins= or edges=yes|no"; ok = false }
                }
            }
            if (!placed) { problems += "$at: give the first piece's position, x,y (for example water blob 0,8)"; ok = false }
            if (ok) entries += a
        }
        return Parsed(entries, problems)
    }

    fun formatAutotiles(autotiles: List<AutotileDefinition>): String = autotiles.joinToString("\n") { a ->
        buildList {
            add(a.name)
            add(if (a.layout == AutotileLayout.BLOB_47) "blob" else "cardinal")
            add("${a.x},${a.y}")
            if (a.columns != 0) add("columns=${a.columns}")
            if (a.joins.isNotEmpty()) add("joins=${a.joins.joinToString(",")}")
            if (!a.edgesJoin) add("edges=no")
        }.joinToString(" ")
    }

    private fun lines(text: String) = text.lines().map { it.trim() }.filter { it.isNotEmpty() && !it.startsWith("#") }
}
