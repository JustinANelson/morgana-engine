package com.morgana.persistence

import com.morgana.domain.map.AutotileMode
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapLayer
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.map.TilePlacement
import kotlinx.serialization.SerializationException
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertThrows
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Files
import java.nio.file.Path
import java.nio.file.Paths
import kotlin.io.path.readText
import kotlin.io.path.writeText

/** Map files store their cells as a palette plus one line of numbers per row and layer; old `cells` files still load. */
class MapFileFormatTest {
    private val json = Json { prettyPrint = true; ignoreUnknownKeys = true; encodeDefaults = true; classDiscriminator = "_type" }
    private val legacyJson = json

    private fun sampleMap(): MapDefinition {
        val w = 12
        val h = 9
        val grass = TilePlacement(tilesetId = 2, srcTileX = 0, srcTileY = 0)
        val water = TilePlacement(tilesetId = 2, srcTileX = 0, srcTileY = 4, autotileMode = AutotileMode.RMXP_47, animationFrames = 3, animationSpeedMs = 400)
        val tree = TilePlacement(tilesetId = 3, srcTileX = 5, srcTileY = 1)
        val roof = TilePlacement(tilesetId = 3, srcTileX = 1, srcTileY = 7, roofGroupId = 2)
        val cells = List(w * h) { i ->
            val x = i % w
            val y = i / w
            val layers = linkedMapOf(MapLayer.GROUND to if (x in 4..6 && y in 3..5) water else grass)
            var attr: TileAttribute = TileAttribute.None
            if (x in 4..6 && y in 3..5) attr = TileAttribute.Blocked
            if ((x + y) % 7 == 0) layers[MapLayer.FRINGE_1] = tree
            if (y == 0 && x < 3) layers[MapLayer.ROOF] = roof
            if (x == 11 && y == 8) attr = TileAttribute.Warp(targetMapId = 2, targetX = 1, targetY = 1)
            MapCell(layers, attr)
        }
        return MapDefinition(id = 4, name = "Pond", width = w, height = h, cells = cells, worldX = 3, worldY = 0)
    }

    private fun write(map: MapDefinition) = json.encodeToString(MapFileSerializer, map)
    private fun read(text: String) = json.decodeFromString(MapFileSerializer, text)

    @Test
    fun `a map survives the compact form unchanged`() {
        val map = sampleMap()
        assertEquals(map, read(write(map)))
        val empty = MapDefinition(id = 1, name = "Empty", width = 5, height = 5)
        assertEquals(empty, read(write(empty)))
    }

    @Test
    fun `the file has a tiles block with one row string per map row and no cells`() {
        val map = sampleMap()
        val tree = Json.parseToJsonElement(write(map)).jsonObject
        assertFalse("cells" in tree)
        val tiles = tree.getValue("tiles").jsonObject
        assertEquals(4, tiles.getValue("palette").jsonArray.size, "grass, water, tree and roof, each once")
        val layers = tiles.getValue("layers").jsonObject
        assertEquals(listOf("GROUND", "FRINGE_1", "ROOF"), layers.keys.toList(), "only used layers, in layer order")
        for ((_, rows) in layers) {
            assertEquals(map.height, rows.jsonArray.size)
            rows.jsonArray.forEach { assertEquals(map.width, it.jsonPrimitive.content.split(',').size) }
        }
        // Palette numbers follow first appearance: grass 1, tree 2, roof 3 (all on the first cell), water 4.
        assertEquals("3,3,3,0,0,0,0,0,0,0,0,0", layers.getValue("ROOF").jsonArray[0].jsonPrimitive.content)
        assertEquals("0,0,0,0,0,0,0,0,0,0,0,0", layers.getValue("ROOF").jsonArray[1].jsonPrimitive.content)
        assertEquals(2, tiles.getValue("attributes").jsonArray.size, "blocked and the warp")
        assertEquals(map.height, tiles.getValue("attributeRows").jsonArray.size)
    }

    @Test
    fun `palette entries leave out default fields but always say which tile they are`() {
        val map = MapDefinition(id = 1, name = "G", width = 5, height = 5, cells = List(25) { MapCell(mapOf(MapLayer.GROUND to TilePlacement())) })
        val entry = Json.parseToJsonElement(write(map)).jsonObject.getValue("tiles").jsonObject.getValue("palette").jsonArray.single().jsonObject
        assertEquals(setOf("tilesetId", "srcTileX", "srcTileY"), entry.keys)
        assertEquals(List(5) { "1,1,1,1,1" }, Json.parseToJsonElement(write(map)).jsonObject["tiles"]!!.jsonObject["layers"]!!.jsonObject["GROUND"]!!.jsonArray.map { it.jsonPrimitive.content })
    }

    @Test
    fun `an old cells file loads as the same map`() {
        val map = sampleMap()
        val legacy = legacyJson.encodeToString(MapDefinition.serializer(), map)
        assertTrue("\"cells\"" in legacy)
        assertEquals(map, read(legacy))
    }

    @Test
    fun `hand-written rows may carry spaces and the file is much smaller than the old form`() {
        val map = sampleMap()
        val text = write(map)
        val spaced = text.replace(",", ", ").replace(":  ", ": ")
        assertEquals(map, read(spaced))
        val legacy = legacyJson.encodeToString(MapDefinition.serializer(), map)
        assertTrue(text.length * 5 < legacy.length, "compact ${text.length} vs old ${legacy.length}")
    }

    private fun tampered(change: (MutableMap<String, kotlinx.serialization.json.JsonElement>) -> Unit): String {
        val root = Json.parseToJsonElement(write(sampleMap())).jsonObject.toMutableMap()
        val tiles = root.getValue("tiles").jsonObject.toMutableMap()
        change(tiles)
        root["tiles"] = JsonObject(tiles)
        return JsonObject(root).toString()
    }

    private fun rows(vararg r: String) = JsonArray(r.map { JsonPrimitive(it) })

    @Test
    fun `bad rows are refused with a message that says where`() {
        fun message(change: (MutableMap<String, kotlinx.serialization.json.JsonElement>) -> Unit) =
            assertThrows(SerializationException::class.java) { read(tampered(change)) }.message.orEmpty()

        assertTrue("9 tall" in message { it["layers"] = JsonObject(mapOf("GROUND" to rows("1,1,1,1,1,1,1,1,1,1,1,1"))) })
        assertTrue("12 wide" in message { it["layers"] = JsonObject(mapOf("GROUND" to rows(*Array(9) { "1,1" }))) })
        assertTrue("row 1, column 1" in message { it["layers"] = JsonObject(mapOf("GROUND" to rows(*Array(9) { "9,1,1,1,1,1,1,1,1,1,1,1" }))) })
        assertTrue("not a number" in message { it["layers"] = JsonObject(mapOf("GROUND" to rows(*Array(9) { "x,1,1,1,1,1,1,1,1,1,1,1" }))) })
        assertTrue("attributeRows" in message { it.remove("attributeRows") })
        assertThrows(Exception::class.java) { read(tampered { it["layers"] = JsonObject(mapOf("NOPE" to rows(*Array(9) { "1,1,1,1,1,1,1,1,1,1,1,1" }))) }) }
    }

    @Test
    fun `stacked attributes are written as numbers joined with a plus and read back`() {
        val light = TileAttribute.LightSource(96f, "#FFAA00", 0.8f, flicker = false)
        val base = MapDefinition(id = 2, name = "Stack", width = 5, height = 5)
        val map = base
            .withCell(0, 0, MapCell(attribute = TileAttribute.ShopTile(3), extraAttributes = listOf(light)), bumpRevision = false)
            .withCell(1, 0, MapCell(extraAttributes = listOf(light)), bumpRevision = false)
            .withCell(2, 0, MapCell(attribute = TileAttribute.Blocked), bumpRevision = false)
        val text = write(map)
        val rows = Json.parseToJsonElement(text).jsonObject.getValue("tiles").jsonObject.getValue("attributeRows").jsonArray
        assertEquals("1+2,0+2,3,0,0", rows[0].jsonPrimitive.content)
        assertEquals(map, read(text))
        val bad = text.replace("\"1+2,0+2,3,0,0\"", "\"1+0,0,0,0,0\"")
        assertTrue("cannot be 0" in assertThrows(SerializationException::class.java) { read(bad) }.message.orEmpty())
    }

    @Test
    fun `a file with both cells and tiles is refused`() {
        val root = Json.parseToJsonElement(write(sampleMap())).jsonObject.toMutableMap()
        root["cells"] = JsonArray(emptyList())
        assertThrows(SerializationException::class.java) { read(JsonObject(root).toString()) }
    }

    @Test
    fun `the repository saves the compact form and the content loader reads it without warnings`(@TempDir dir: Path) {
        val repo = WorldContentRepository(dir)
        val map = sampleMap()
        repo.maps.save(map.id, map)
        val text = dir.resolve("maps/map_004.json").readText()
        assertTrue("\"tiles\"" in text && "\"cells\"" !in text)
        assertEquals(map, repo.maps.findById(map.id))
        val loaded = ContentLoader.load(dir)
        assertEquals(map, loaded.catalog.maps[map.id])
        assertEquals(emptyList<Any>(), loaded.fileIssues)
    }

    @Test
    fun `migration rewrites old files losslessly and leaves compact ones alone`(@TempDir dir: Path) {
        val maps = Files.createDirectories(dir.resolve("maps"))
        val map = sampleMap()
        val old = maps.resolve("map_004.json")
        old.writeText(legacyJson.encodeToString(MapDefinition.serializer(), map))
        val oldSize = Files.size(old)

        val dry = MapFileMigration.migrateDirectory(maps, dryRun = true)
        assertEquals(listOf(old), dry.migrated)
        assertTrue("\"cells\"" in old.readText(), "a dry run writes nothing")

        val first = MapFileMigration.migrateDirectory(maps)
        assertEquals(listOf(old), first.migrated)
        assertTrue(Files.size(old) * 5 < oldSize)
        assertEquals(map, read(old.readText()))

        val second = MapFileMigration.migrateDirectory(maps)
        assertEquals(listOf(old), second.alreadyCompact)
        assertTrue(second.migrated.isEmpty() && second.failed.isEmpty())
    }

    @Test
    fun `every map of the games in the repository survives the compact form`() {
        val games = Paths.get("..", "games").toAbsolutePath().normalize()
        if (!Files.isDirectory(games)) return
        val files = Files.walk(games).use { s ->
            s.filter { it.parent?.fileName?.toString() == "maps" && it.parent?.parent?.fileName?.toString() == "data" && it.toString().endsWith(".json") }.toList()
        }
        assertTrue(files.isNotEmpty())
        for (file in files) {
            val map = read(file.readText()) // reads either form; nothing is written
            assertEquals(map, read(write(map)), "$file")
        }
    }
}
