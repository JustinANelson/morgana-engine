package com.morgana.persistence

import com.morgana.domain.map.AutotileMode
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapLayer
import com.morgana.domain.map.MapMoral
import com.morgana.domain.map.MapNeighborLinks
import com.morgana.domain.map.MapNpcSpawnSlot
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.map.TilePlacement
import com.morgana.domain.map.TileTransform
import com.morgana.domain.map.WeatherType
import kotlinx.serialization.Serializable
import kotlinx.serialization.builtins.ListSerializer
import kotlinx.serialization.builtins.serializer
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.booleanOrNull
import kotlinx.serialization.json.contentOrNull
import kotlinx.serialization.json.intOrNull
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import java.io.ByteArrayInputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.Base64
import java.util.zip.GZIPInputStream
import java.util.zip.InflaterInputStream

@Serializable
data class TiledProperty(
    val name: String,
    val type: String = "string",
    val value: JsonElement
)

/**
 * One Tiled layer. Tile layers carry [data] (global tile ids, which Tiled writes as unsigned 32-bit numbers with the flip
 * flags in the top bits, hence `Long`); object and image layers have none and are skipped on import.
 */
@Serializable
data class TiledLayer(
    val id: Int = 0,
    val name: String,
    val type: String = "tilelayer",
    val width: Int = 0,
    val height: Int = 0,
    val x: Int = 0,
    val y: Int = 0,
    val opacity: Float = 1.0f,
    val visible: Boolean = true,
    val data: List<Long>? = null
)

/**
 * A tileset inside a Tiled map. Morgana writes one embedded tileset per Morgana tileset the map uses, with
 * `morganaTilesetId` among its [properties]. A tileset Tiled keeps in its own file has only [firstgid] and [source].
 */
@Serializable
data class TiledTilesetRef(
    val firstgid: Int = 1,
    val name: String = "",
    val tilewidth: Int = 32,
    val tileheight: Int = 32,
    val columns: Int = 16,
    val tilecount: Int = 0,
    val image: String? = null,
    val imagewidth: Int = 0,
    val imageheight: Int = 0,
    val margin: Int = 0,
    val spacing: Int = 0,
    val source: String? = null,
    val properties: List<TiledProperty> = emptyList()
)

@Serializable
data class TiledMapDocument(
    val width: Int,
    val height: Int,
    val tilewidth: Int = 32,
    val tileheight: Int = 32,
    val orientation: String = "orthogonal",
    val renderorder: String = "right-down",
    val type: String = "map",
    val version: String = "1.10",
    val infinite: Boolean = false,
    val layers: List<TiledLayer> = emptyList(),
    val tilesets: List<TiledTilesetRef> = listOf(TiledTilesetRef()),
    val properties: List<TiledProperty> = emptyList()
)

/**
 * The shape of one Morgana tileset sheet: [columns] x [rows] tiles. [image] is the path Tiled should show for it (relative
 * to the exported file); null leaves Tiled without a picture (the tile ids are still right).
 */
data class TilesetGrid(val tilesetId: Int, val columns: Int, val rows: Int, val image: String? = null) {
    init {
        require(columns > 0 && rows > 0) { "tileset $tilesetId needs at least one column and row (got ${columns}x$rows)" }
    }
}

/**
 * A map read from Tiled, plus everything the importer had to drop or guess, for the person running it. [authoredInTiled]
 * is true when the file carries no `morganaAttributes` (it was not exported by Morgana), so its collision can only come
 * from the `COLLISION` layer or the tileset documents.
 */
data class TiledImportResult(val map: MapDefinition, val warnings: List<String>, val authoredInTiled: Boolean = false)

/**
 * Bi-directional converter between Morgana [MapDefinition] and standard Tiled maps (.tmj / .json).
 *
 * Every Morgana tileset a map uses becomes its own Tiled tileset (so a map that mixes sheets survives the round trip), and
 * the parts Tiled has no place for travel as `morgana*` map properties: full tile attributes, per-tile animation and
 * autotile settings, NPC spawns and event ids. Maps drawn from scratch in Tiled import too: tiles flipped in Tiled, data
 * Tiled stored as base64 (plain, zlib or gzip), group layers and object layers are all understood or reported.
 */
object TiledMapConverter {

    private val json = Json {
        prettyPrint = true
        ignoreUnknownKeys = true
        encodeDefaults = true
        explicitNulls = false
    }

    const val DEFAULT_TILESET_COLS = 16

    /** Tiled's flip flags live in the top three bits of a global tile id (plus a fourth for hexagonal maps). */
    private const val GID_FLAGS = 0xF0000000L
    private const val PROP_TILESET_ID = "morganaTilesetId"
    private const val PROP_EXTRAS = "morganaTileExtras"
    private const val PROP_ATTRIBUTES = "morganaAttributes"

    /** Polymorphic JSON used for the full-fidelity `morgana*` map properties (same `_type` discriminator as content files). */
    private val dataJson = Json {
        encodeDefaults = false
        ignoreUnknownKeys = true
        classDiscriminator = "_type"
    }

    @Serializable
    private data class AttributeEntry(val x: Int, val y: Int, val attribute: TileAttribute)

    /** A placement with settings a Tiled tile id cannot hold (animation, autotile, roof group), keyed by cell and layer. */
    @Serializable
    private data class PlacementExtra(val x: Int, val y: Int, val layer: MapLayer, val placement: TilePlacement)

    /**
     * Number shown in the Tiled `COLLISION` layer. It is a visual/collision aid for Tiled users; the complete,
     * parameterized attribute data travels in the `morganaAttributes` map property so nothing is lost on round trips.
     */
    internal fun attributeCode(attr: TileAttribute): Int = when (attr) {
        is TileAttribute.None -> 0
        is TileAttribute.Blocked -> 1
        is TileAttribute.DirectionalBlock -> 2
        is TileAttribute.Warp -> 3
        is TileAttribute.ResourceNode -> 4
        is TileAttribute.ShopTile -> 5
        is TileAttribute.BankTile -> 6
        is TileAttribute.HealTrap -> 7
        is TileAttribute.Slide -> 8
        is TileAttribute.LightSource -> 9
        is TileAttribute.KeyDoor -> 10
        else -> 0 // item_spawn, npc_avoid, sound_emitter have no collision meaning; they live in morganaAttributes
    }

    /** Attribute for a code a Tiled user typed by hand (only parameter-free attributes can be created that way). */
    private fun simpleAttribute(code: Int): TileAttribute = when (code) {
        1 -> TileAttribute.Blocked
        6 -> TileAttribute.BankTile
        else -> TileAttribute.None
    }

    /** True when [p] holds nothing beyond its sheet position, so a Tiled tile id alone describes it. */
    private fun isPlain(p: TilePlacement): Boolean =
        // The flip and turn travel in the gid's flag bits, so they do not make a placement need extras.
        p.copy(flipX = false, flipY = false, rotation = 0) == TilePlacement(tilesetId = p.tilesetId, srcTileX = p.srcTileX, srcTileY = p.srcTileY)

    /**
     * Converts [map] to a Tiled document. [tilesets] gives each sheet's real shape (columns x rows and an image path);
     * a sheet not listed is assumed [tilesetColumns] wide and as tall as the tiles the map uses.
     */
    fun exportToTiled(
        map: MapDefinition,
        tilesetColumns: Int = DEFAULT_TILESET_COLS,
        tilesets: Map<Int, TilesetGrid> = emptyMap(),
        tileArtSize: Int = map.tileSize
    ): TiledMapDocument {
        // 1. One Tiled tileset per Morgana tileset the map uses, laid out one after another in gid space.
        val placements = map.cells.flatMap { it.layers.values }
        val usedIds = placements.map { it.tilesetId }.toSortedSet().ifEmpty { sortedSetOf(1) }
        val grids = usedIds.associateWith { id ->
            tilesets[id] ?: run {
                val own = placements.filter { it.tilesetId == id }
                val cols = maxOf(tilesetColumns, (own.maxOfOrNull { it.srcTileX } ?: 0) + 1)
                TilesetGrid(id, cols, (own.maxOfOrNull { it.srcTileY } ?: 0) + 1)
            }
        }
        val firstGids = LinkedHashMap<Int, Int>()
        var nextGid = 1
        for (id in usedIds) {
            firstGids[id] = nextGid
            val g = grids.getValue(id)
            nextGid += g.columns * g.rows
        }
        val tiledTilesets = usedIds.map { id ->
            val g = grids.getValue(id)
            TiledTilesetRef(
                firstgid = firstGids.getValue(id),
                name = "morgana_$id",
                tilewidth = tileArtSize,
                tileheight = tileArtSize,
                columns = g.columns,
                tilecount = g.columns * g.rows,
                image = g.image ?: "$id.png",
                imagewidth = g.columns * tileArtSize,
                imageheight = g.rows * tileArtSize,
                properties = listOf(TiledProperty(PROP_TILESET_ID, "int", JsonPrimitive(id)))
            )
        }

        var layerIdCounter = 1
        val layers = mutableListOf<TiledLayer>()

        // 2. Visual tile layers
        for (mapLayer in MapLayer.entries) {
            val hasAnyTile = map.cells.any { it.layers.containsKey(mapLayer) }
            if (!hasAnyTile && mapLayer != MapLayer.GROUND) continue
            val data = map.cells.map { cell ->
                val p = cell.layers[mapLayer]
                if (p == null) 0L else {
                    val g = grids.getValue(p.tilesetId)
                    val local = p.srcTileY * g.columns + p.srcTileX
                    if (p.srcTileX in 0 until g.columns && local in 0 until g.columns * g.rows) (firstGids.getValue(p.tilesetId) + local).toLong() or TileTransform.tiledFlags(p) else 0L
                }
            }
            layers += TiledLayer(
                id = layerIdCounter++,
                name = mapLayer.name,
                width = map.width,
                height = map.height,
                opacity = if (mapLayer == MapLayer.ROOF) 0.85f else 1.0f,
                data = data
            )
        }

        // 3. Collision & attribute layer (codes: see attributeCode; full data is in `morganaAttributes`)
        layers += TiledLayer(
            id = layerIdCounter++,
            name = "COLLISION",
            width = map.width,
            height = map.height,
            opacity = 0.5f,
            visible = false,
            data = map.cells.map { attributeCode(it.attribute).toLong() }
        )

        // 4. Map metadata properties
        val props = listOf(
            TiledProperty("morganaMapId", "int", JsonPrimitive(map.id)),
            TiledProperty("morganaMapName", "string", JsonPrimitive(map.name)),
            TiledProperty("morganaRevision", "int", JsonPrimitive(map.revision)),
            TiledProperty("morganaMoral", "string", JsonPrimitive(map.moral.name)),
            TiledProperty("bgmTrackId", "string", JsonPrimitive(map.bgmTrackId)),
            TiledProperty("ambientTrackId", "string", JsonPrimitive(map.ambientTrackId)),
            TiledProperty("weather", "string", JsonPrimitive(map.weather.name)),
            TiledProperty("ambientLightHex", "string", JsonPrimitive(map.ambientLightHex)),
            TiledProperty("isIndoors", "bool", JsonPrimitive(map.isIndoors)),
            TiledProperty("neighborNorth", "int", JsonPrimitive(map.neighbors.northMapId)),
            TiledProperty("neighborSouth", "int", JsonPrimitive(map.neighbors.southMapId)),
            TiledProperty("neighborEast", "int", JsonPrimitive(map.neighbors.eastMapId)),
            TiledProperty("neighborWest", "int", JsonPrimitive(map.neighbors.westMapId)),
            TiledProperty(PROP_ATTRIBUTES, "string", JsonPrimitive(encodeAttributes(map))),
            TiledProperty(PROP_EXTRAS, "string", JsonPrimitive(encodeExtras(map))),
            TiledProperty(
                "morganaNpcSpawns", "string",
                JsonPrimitive(dataJson.encodeToString(ListSerializer(MapNpcSpawnSlot.serializer()), map.npcSpawns))
            ),
            TiledProperty("morganaEventIds", "string", JsonPrimitive(dataJson.encodeToString(ListSerializer(Int.serializer()), map.eventIds)))
        )

        return TiledMapDocument(
            width = map.width,
            height = map.height,
            tilewidth = tileArtSize,
            tileheight = tileArtSize,
            layers = layers,
            tilesets = tiledTilesets,
            properties = props
        )
    }

    private fun encodeAttributes(map: MapDefinition): String {
        val entries = map.cells.mapIndexedNotNull { idx, cell ->
            if (cell.attribute is TileAttribute.None) null
            else AttributeEntry(idx % map.width, idx / map.width, cell.attribute)
        }
        return dataJson.encodeToString(ListSerializer(AttributeEntry.serializer()), entries)
    }

    private fun encodeExtras(map: MapDefinition): String {
        val entries = map.cells.flatMapIndexed { idx, cell ->
            cell.layers.entries.filter { !isPlain(it.value) }
                .map { (layer, p) -> PlacementExtra(idx % map.width, idx / map.width, layer, p) }
        }
        return dataJson.encodeToString(ListSerializer(PlacementExtra.serializer()), entries)
    }

    fun exportToTiledJson(
        map: MapDefinition,
        tilesetColumns: Int = DEFAULT_TILESET_COLS,
        tilesets: Map<Int, TilesetGrid> = emptyMap(),
        tileArtSize: Int = map.tileSize
    ): String = json.encodeToString(TiledMapDocument.serializer(), exportToTiled(map, tilesetColumns, tilesets, tileArtSize))

    fun importFromTiled(doc: TiledMapDocument, tilesetColumns: Int = DEFAULT_TILESET_COLS): MapDefinition =
        importFromTiledDetailed(doc, tilesetColumns).map

    /** The Morgana tileset id a Tiled tileset stands for: its `morganaTilesetId`, a `morgana_<id>` name, or a `<id>.png` file. */
    private fun tilesetIdOf(ts: TiledTilesetRef): Int? {
        ts.properties.firstOrNull { it.name == PROP_TILESET_ID }?.let { (it.value as? JsonPrimitive)?.intOrNull }?.let { return it }
        Regex("^morgana_(\\d+)$").find(ts.name)?.let { return it.groupValues[1].toInt() }
        for (path in listOfNotNull(ts.image, ts.source)) {
            val stem = path.substringAfterLast('/').substringAfterLast('\\').substringBeforeLast('.')
            stem.toIntOrNull()?.let { return it }
        }
        return null
    }

    private class ResolvedTileset(val firstGid: Long, val tilesetId: Int, val columns: Int)

    /**
     * Reads a Tiled document. [tilesets] supplies the column count of sheets Tiled keeps in separate files (they carry no
     * column count in the map); [tilesetColumns] is the last resort.
     */
    fun importFromTiledDetailed(
        doc: TiledMapDocument,
        tilesetColumns: Int = DEFAULT_TILESET_COLS,
        tilesets: Map<Int, TilesetGrid> = emptyMap(),
        expectedTileArtSize: Int? = null
    ): TiledImportResult {
        val warnings = mutableListOf<String>()
        val propMap = doc.properties.associate { it.name to it.value }
        fun str(name: String) = (propMap[name] as? JsonPrimitive)?.contentOrNull
        fun int(name: String) = (propMap[name] as? JsonPrimitive)?.intOrNull

        if (doc.infinite) warnings += "the map is infinite in Tiled; only fixed-size maps can be imported (Map > Map Properties > Infinite off)"
        if (doc.orientation != "orthogonal") warnings += "orientation '${doc.orientation}' is drawn as orthogonal"
        if (doc.tilewidth != doc.tileheight) warnings += "tiles are ${doc.tilewidth}x${doc.tileheight}; Morgana tiles are square"
        if (expectedTileArtSize != null && doc.tilewidth != expectedTileArtSize) {
            warnings += "the map's tiles are ${doc.tilewidth} px but the game's tileArtSize is $expectedTileArtSize px"
        }

        val id = int("morganaMapId") ?: 1
        val name = str("morganaMapName") ?: "Imported Tiled Map"
        val revision = int("morganaRevision") ?: 1
        val moral = str("morganaMoral")?.let { runCatching { MapMoral.valueOf(it) }.getOrNull() } ?: MapMoral.SAFE_ZONE
        val bgm = str("bgmTrackId") ?: "town_theme"
        val ambientTrack = str("ambientTrackId") ?: ""
        val weather = str("weather")?.let { runCatching { WeatherType.valueOf(it) }.getOrNull() } ?: WeatherType.NONE
        val ambient = str("ambientLightHex") ?: "#FFFFFF"
        val isIndoors = (propMap["isIndoors"] as? JsonPrimitive)?.booleanOrNull ?: false

        // Tilesets, sorted so the owner of a gid is the last one whose firstgid is not above it.
        val resolved = doc.tilesets.sortedBy { it.firstgid }.mapIndexed { index, ts ->
            val tsId = tilesetIdOf(ts) ?: run {
                val guess = index + 1
                warnings += "tileset '${ts.source ?: ts.name}' names no Morgana tileset (add an int property $PROP_TILESET_ID); using $guess"
                guess
            }
            val cols = when {
                ts.source == null && ts.columns > 0 -> ts.columns
                tilesets[tsId] != null -> tilesets.getValue(tsId).columns
                else -> {
                    warnings += "tileset ${ts.source ?: ts.name} has no column count; assuming $tilesetColumns"
                    tilesetColumns
                }
            }
            if (ts.margin != 0 || ts.spacing != 0) warnings += "tileset '${ts.name}' has margin or spacing; Morgana sheets are packed tiles"
            ResolvedTileset(ts.firstgid.toLong(), tsId, cols)
        }
        fun owner(gid: Long): ResolvedTileset? = resolved.lastOrNull { it.firstGid <= gid }

        val totalCells = doc.width * doc.height
        val cellLayers = Array(totalCells) { mutableMapOf<MapLayer, TilePlacement>() }
        val cellAttrs = Array<TileAttribute>(totalCells) { TileAttribute.None }
        val storedAttrs: Map<Int, TileAttribute> = str(PROP_ATTRIBUTES)
            ?.let { runCatching { dataJson.decodeFromString(ListSerializer(AttributeEntry.serializer()), it) }.getOrNull() }
            .orEmpty()
            .filter { it.x in 0 until doc.width && it.y in 0 until doc.height }
            .associate { (it.y * doc.width + it.x) to it.attribute }
        val extrasText = str(PROP_EXTRAS)
        val storedExtras: Map<Pair<Int, MapLayer>, TilePlacement> = extrasText
            ?.let { runCatching { dataJson.decodeFromString(ListSerializer(PlacementExtra.serializer()), it) }.getOrNull() }
            .orEmpty()
            .filter { it.x in 0 until doc.width && it.y in 0 until doc.height }
            .associate { (it.y * doc.width + it.x to it.layer) to it.placement }
        var sawCollisionLayer = false

        for (layer in doc.layers) {
            val upperName = layer.name.uppercase()
            val data = layer.data
            if (layer.type != "tilelayer" || data == null) {
                if (layer.type == "objectgroup") warnings += "object layer '${layer.name}' was skipped (warps and spawns travel as morgana* map properties)"
                continue
            }
            if (upperName == "COLLISION") {
                sawCollisionLayer = true
                for (idx in 0 until totalCells) {
                    val code = (data.getOrElse(idx) { 0L } and GID_FLAGS.inv()).toInt()
                    val stored = storedAttrs[idx]
                    // Unchanged in Tiled -> keep the full parameterized attribute; edited -> fall back to the simple code.
                    cellAttrs[idx] = if (stored != null && attributeCode(stored) == code) stored else simpleAttribute(code)
                }
                continue
            }

            val mapLayer = runCatching { MapLayer.valueOf(upperName) }.getOrNull()
            if (mapLayer == null) {
                warnings += "layer '${layer.name}' was skipped: name it one of ${MapLayer.entries.joinToString()} or COLLISION"
                continue
            }
            data.forEachIndexed { idx, raw ->
                if (idx >= totalCells) return@forEachIndexed
                val gid = raw and GID_FLAGS.inv() and 0xFFFFFFFFL
                if (gid <= 0L) return@forEachIndexed
                val ts = owner(gid) ?: return@forEachIndexed
                val local = (gid - ts.firstGid).toInt()
                // Tiled's flip flags become the placement's flip and turn (TileTransform), so a tile mirrored in Tiled stays mirrored.
                val turn = TileTransform.fromTiledFlags(raw)
                val plain = TilePlacement(
                    tilesetId = ts.tilesetId, srcTileX = local % ts.columns, srcTileY = local / ts.columns,
                    flipX = turn.flipX, rotation = turn.rotation
                )
                val stored = storedExtras[idx to mapLayer]
                cellLayers[idx][mapLayer] = when {
                    stored != null && stored.tilesetId == plain.tilesetId && stored.srcTileX == plain.srcTileX && stored.srcTileY == plain.srcTileY ->
                        stored.copy(flipX = plain.flipX, flipY = false, rotation = plain.rotation)
                    // Exports made before per-tile extras existed: the built-in tileset's water tile was the only animated one.
                    extrasText == null && plain.tilesetId == 1 && plain.srcTileX == 3 && plain.srcTileY == 0 ->
                        plain.copy(autotileMode = AutotileMode.ANIMATED_3_FRAME, animationFrames = 3)
                    else -> plain
                }
            }
        }

        if (!sawCollisionLayer) storedAttrs.forEach { (idx, attr) -> cellAttrs[idx] = attr }

        val npcSpawns = str("morganaNpcSpawns")
            ?.let { runCatching { dataJson.decodeFromString(ListSerializer(MapNpcSpawnSlot.serializer()), it) }.getOrNull() }
            .orEmpty()
        val eventIds = str("morganaEventIds")
            ?.let { runCatching { dataJson.decodeFromString(ListSerializer(Int.serializer()), it) }.getOrNull() }
            .orEmpty()

        val cells = List(totalCells) { idx -> MapCell(layers = cellLayers[idx].toMap(), attribute = cellAttrs[idx]) }

        val map = MapDefinition(
            id = id,
            name = name,
            revision = revision,
            width = doc.width,
            height = doc.height,
            // The world is 32 units per tile whatever size the art is (see GameDefinition.tileArtSize).
            moral = moral,
            bgmTrackId = bgm,
            ambientTrackId = ambientTrack,
            weather = weather,
            ambientLightHex = ambient,
            isIndoors = isIndoors,
            neighbors = MapNeighborLinks(
                northMapId = int("neighborNorth") ?: 0,
                southMapId = int("neighborSouth") ?: 0,
                eastMapId = int("neighborEast") ?: 0,
                westMapId = int("neighborWest") ?: 0
            ),
            cells = cells,
            npcSpawns = npcSpawns,
            eventIds = eventIds
        )
        return TiledImportResult(map, warnings, authoredInTiled = PROP_ATTRIBUTES !in propMap)
    }

    fun importFromTiledJson(jsonStr: String, tilesetColumns: Int = DEFAULT_TILESET_COLS): MapDefinition =
        importFromTiledJsonDetailed(jsonStr, tilesetColumns).map

    /** Parses a .tmj file as Tiled writes it (group layers flattened, base64/zlib/gzip layer data decoded) and imports it. */
    fun importFromTiledJsonDetailed(
        jsonStr: String,
        tilesetColumns: Int = DEFAULT_TILESET_COLS,
        tilesets: Map<Int, TilesetGrid> = emptyMap(),
        expectedTileArtSize: Int? = null
    ): TiledImportResult {
        val root = json.parseToJsonElement(jsonStr).jsonObject
        val layers = root["layers"]?.jsonArray?.let { flattenLayers(it) } ?: JsonArray(emptyList())
        val normalized = JsonObject(root + ("layers" to layers))
        val doc = json.decodeFromJsonElement(TiledMapDocument.serializer(), normalized)
        return importFromTiledDetailed(doc, tilesetColumns, tilesets, expectedTileArtSize)
    }

    /** Tiled group layers hold layers of their own; Morgana reads them all as one flat list, decoding encoded data. */
    private fun flattenLayers(layers: JsonArray): JsonArray = JsonArray(layers.flatMap { el ->
        val o = el.jsonObject
        val type = o["type"]?.jsonPrimitive?.contentOrNull
        if (type == "group") flattenLayers(o["layers"]?.jsonArray ?: JsonArray(emptyList())).toList()
        else listOf(decodeLayerData(o))
    })

    private fun decodeLayerData(layer: JsonObject): JsonObject {
        val data = layer["data"] as? JsonPrimitive ?: return layer
        if (!data.isString) return layer
        val encoding = layer["encoding"]?.jsonPrimitive?.contentOrNull
        require(encoding == "base64") { "layer ${layer["name"]}: unsupported encoding '$encoding'" }
        var bytes = Base64.getDecoder().decode(data.content.trim())
        bytes = when (val c = layer["compression"]?.jsonPrimitive?.contentOrNull.orEmpty()) {
            "" -> bytes
            "zlib" -> InflaterInputStream(ByteArrayInputStream(bytes)).use { it.readBytes() }
            "gzip" -> GZIPInputStream(ByteArrayInputStream(bytes)).use { it.readBytes() }
            else -> throw IllegalArgumentException("layer ${layer["name"]}: compression '$c' is not supported; use CSV, base64, zlib or gzip in Tiled")
        }
        val buf = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
        val gids = List(bytes.size / 4) { JsonPrimitive(buf.int.toLong() and 0xFFFFFFFFL) }
        return JsonObject(layer - "encoding" - "compression" + ("data" to JsonArray(gids)))
    }
}
