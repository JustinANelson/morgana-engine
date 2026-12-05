package com.morgana.server.tools

import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.TilesetCatalog
import com.morgana.domain.validation.ContentCollection
import com.morgana.domain.validation.ContentValidator
import com.morgana.domain.validation.IssueSeverity
import com.morgana.persistence.ContentLoader
import com.morgana.persistence.TiledMapConverter
import com.morgana.persistence.TilesetGrid
import com.morgana.persistence.WorldContentRepository
import java.nio.file.Files
import java.nio.file.Path
import javax.imageio.ImageIO

/*
 * `tiled-export` and `tiled-import`: the command-line side of the Tiled round trip (see TiledMapConverter and
 * wiki/content/tiled_conversion.md). Export writes only the .tmj files it is asked for; import writes one map file, and
 * only after the imported map passes content validation and the map on disk has not changed since the export.
 */

/** The shape of every `assets/tilesets/<id>.png` in [gameDir], with its path relative to [from] for Tiled to show. */
internal fun tilesetGrids(gameDir: Path, from: Path?, tileSize: Int = 32): Map<Int, TilesetGrid> {
    val dir = gameDir.resolve("assets").resolve("tilesets")
    if (!Files.isDirectory(dir)) return emptyMap()
    return Files.list(dir).use { s -> s.filter { it.fileName.toString().endsWith(".png") }.toList() }.mapNotNull { png ->
        val id = png.fileName.toString().removeSuffix(".png").toIntOrNull() ?: return@mapNotNull null
        val img = runCatching { ImageIO.read(png.toFile()) }.getOrNull() ?: return@mapNotNull null
        if (img.width < tileSize || img.height < tileSize) return@mapNotNull null
        val image = from?.let { runCatching { it.toAbsolutePath().relativize(png.toAbsolutePath()).toString().replace('\\', '/') }.getOrNull() }
            ?: png.toAbsolutePath().toString().replace('\\', '/')
        id to TilesetGrid(id, img.width / tileSize, img.height / tileSize, image)
    }.toMap()
}

/** The game's `tileArtSize` (32 when it has no game.json). */
private fun tileArtSizeOf(dataDir: Path): Int = gameDefinitionFor(dataDir).tileArtSize

private fun dataDirOf(gameDir: Path): Path =
    listOf("data", "world").map { gameDir.resolve(it) }.firstOrNull { Files.isDirectory(it) } ?: gameDir.resolve("data")

/** Writes map [mapIds] (every map when empty) of [gameDir] as Tiled files into [outDir] (default `<game>/tiled`). */
internal fun tiledExportCommand(gameDir: Path, mapIds: List<Int>, outDir: Path?): Int {
    val repo = WorldContentRepository(dataDirOf(gameDir))
    val maps = if (mapIds.isEmpty()) repo.maps.findAll().sortedBy { it.id } else mapIds.map { id ->
        repo.maps.findById(id) ?: run { System.err.println("No map $id in ${dataDirOf(gameDir)}"); return 1 }
    }
    if (maps.isEmpty()) { System.err.println("No maps in ${dataDirOf(gameDir)}"); return 1 }
    val out = outDir ?: gameDir.resolve("tiled")
    Files.createDirectories(out)
    val artSize = tileArtSizeOf(dataDirOf(gameDir))
    val grids = tilesetGrids(gameDir, out, artSize)
    for (map in maps) {
        val file = out.resolve("map_%03d.tmj".format(map.id))
        Files.writeString(file, TiledMapConverter.exportToTiledJson(map, tilesets = grids, tileArtSize = artSize) + "\n")
        val missing = map.cells.flatMap { it.layers.values }.map { it.tilesetId }.toSet() - grids.keys
        println("Wrote $file" + if (missing.isEmpty()) "" else "  (built-in tilesets ${missing.sorted()} have no PNG in assets/tilesets; Tiled shows them without pictures)")
    }
    return 0
}

/**
 * Reads [file] and saves it as a map of [gameDir]. The map id comes from the file (or [mapIdOverride]). An existing map is
 * replaced only when its revision is still the one the file was exported from, or with [force]; the saved map's revision
 * is one above both.
 */
internal fun tiledImportCommand(gameDir: Path, file: Path, mapIdOverride: Int?, force: Boolean): Int {
    if (!Files.isRegularFile(file)) { System.err.println("No such file: $file"); return 2 }
    val dataDir = dataDirOf(gameDir)
    val result = try {
        val artSize = tileArtSizeOf(dataDir)
        TiledMapConverter.importFromTiledJsonDetailed(Files.readString(file), tilesets = tilesetGrids(gameDir, null, artSize), expectedTileArtSize = artSize)
    } catch (e: Exception) {
        System.err.println("Cannot read $file: ${e.message}")
        return 1
    }
    result.warnings.forEach { println("warning: $it") }
    var map: MapDefinition = result.map.let { if (mapIdOverride != null) it.copy(id = mapIdOverride) else it }
    val loaded = ContentLoader.load(dataDir)
    if (result.authoredInTiled) {
        // Drawn in Tiled from scratch: tiles the game's tileset documents mark as blocking block their cells.
        val (blocked, count) = TilesetCatalog(loaded.catalog.tilesets.values).withTileCollision(map)
        map = blocked
        if (count > 0) println("$count cell(s) blocked by their tiles (tileset documents, `blocks: true`)")
    }

    val repo = WorldContentRepository(dataDir)
    val existing = repo.maps.findById(map.id)
    if (existing != null) {
        if (existing.revision != result.map.revision && !force) {
            System.err.println(
                "Map ${map.id} changed since this file was exported (revision ${existing.revision} on disk, ${result.map.revision} in the file). " +
                    "Export it again, or pass --force to replace it anyway."
            )
            return 1
        }
        // Keep the fields Tiled has no place for.
        map = map.copy(
            revision = maxOf(existing.revision, map.revision) + 1,
            weatherIntensity = existing.weatherIntensity, zoneId = existing.zoneId, instanced = existing.instanced,
            instanceOwner = existing.instanceOwner, generator = existing.generator, scaling = existing.scaling,
            worldX = existing.worldX, worldY = existing.worldY
        )
    }

    val catalog = loaded.catalog.copy(maps = loaded.catalog.maps + (map.id to map))
    val issues = ContentValidator.validate(catalog, gameDefinitionFor(dataDir)).issues
        .filter { it.collection == ContentCollection.MAPS && it.id == map.id }
    issues.forEach { println(it) }
    if (issues.any { it.severity == IssueSeverity.ERROR }) {
        System.err.println("Map ${map.id} was not saved: fix the errors above.")
        return 1
    }
    repo.maps.save(map.id, map)
    println("Saved map ${map.id} '${map.name}' (revision ${map.revision}) to ${dataDir.resolve("maps").resolve("map_%03d.json".format(map.id))}")
    return 0
}
