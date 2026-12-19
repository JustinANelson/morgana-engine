package com.morgana.artgen.cli

import com.morgana.artgen.NamedTile
import com.morgana.artgen.TileImage
import com.morgana.artgen.sprite.PaperDollProportions
import com.morgana.artgen.autotile.AutotileGenerator
import com.morgana.artgen.autotile.AutotileMode
import com.morgana.artgen.autotile.TerrainPair
import com.morgana.artgen.export.ExportResult
import com.morgana.artgen.export.GameTilesetExporter
import com.morgana.artgen.export.PaperDollExporter
import com.morgana.artgen.export.PngEncoder
import com.morgana.artgen.export.TilesetExporter
import com.morgana.artgen.material.MaterialPattern
import com.morgana.artgen.material.MaterialSpec
import com.morgana.artgen.material.MaterialTileGenerator
import com.morgana.artgen.material.PixelStyle
import com.morgana.artgen.spec.PaperDollSpecJson
import com.morgana.artgen.spec.SpecPalettes
import com.morgana.artgen.spec.TilesetSpecJson
import com.morgana.artgen.spec.TilesetSpecRenderer
import com.morgana.artgen.sprite.AttachmentKind
import com.morgana.artgen.sprite.BodyAncestry
import com.morgana.artgen.sprite.Direction8
import com.morgana.artgen.sprite.JrpgMonsterKind
import com.morgana.artgen.sprite.PaperDollAction
import com.morgana.artgen.sprite.PaperDollJob
import com.morgana.artgen.sprite.PaperDollLoadout
import com.morgana.artgen.sprite.PaperDollSpriteGenerator
import com.morgana.artgen.sprite.PaperDollTheme
import com.morgana.artgen.sprite.PaperDollThemes
import com.morgana.artgen.structure.BuildingGenerator
import com.morgana.artgen.structure.BuildingKind
import com.morgana.artgen.structure.BuildingRoof
import com.morgana.artgen.structure.BuildingTheme
import com.morgana.artgen.structure.DungeonTheme
import com.morgana.artgen.structure.DungeonTilesetGenerator
import com.morgana.artgen.structure.GroundDetail
import com.morgana.artgen.structure.GroundDetailGenerator
import com.morgana.artgen.structure.PavingGenerator
import com.morgana.artgen.structure.PlazaGenerator
import com.morgana.artgen.structure.PavingKind
import com.morgana.artgen.structure.PropGenerator
import com.morgana.artgen.structure.PropKind
import java.io.PrintStream
import java.nio.file.Files
import java.nio.file.Path
import java.nio.file.Paths
import kotlin.system.exitProcess

/**
 * Command-line interface for generating and exporting tilesets, autotile sheets, materials, props, and sprites.
 */
object ArtGenCli {

    private val paletteMap = SpecPalettes.presets

    fun run(args: Array<String>, out: PrintStream = System.out, err: PrintStream = System.err): Int {
        if (args.isEmpty() || args[0] in setOf("-h", "--help", "help")) {
            printUsage(out)
            return 0
        }

        val cmd = args[0].lowercase()
        val flags = parseFlags(args.drop(1))

        return try {
            when (cmd) {
                "list" -> {
                    out.println("Dungeon themes: ${DungeonTheme.entries.joinToString { it.name.lowercase() }}")
                    out.println("Terrain pairs: ${TerrainPair.entries.joinToString { it.name.lowercase() }}")
                    out.println("Autotile modes: blob47, cardinal16")
                    out.println("Material patterns: ${MaterialPattern.entries.joinToString { it.name.lowercase() }}")
                    out.println("Prop kinds: ${PropKind.entries.joinToString { it.name.lowercase() }}")
                    out.println("Paper-doll jobs: ${PaperDollJob.entries.joinToString { it.name.lowercase() }}")
                    out.println("Paper-doll themes: ${PaperDollThemes.presets.keys.sorted().joinToString()}")
                    out.println("Paper-doll ancestries: ${BodyAncestry.entries.joinToString { it.name.lowercase() }}")
                    out.println("Paper-doll actions: ${PaperDollAction.entries.joinToString { it.name.lowercase() }}")
                    out.println("Paper-doll attachments: ${AttachmentKind.entries.joinToString { it.name.lowercase() }}")
                    out.println("JRPG monsters: ${JrpgMonsterKind.entries.joinToString { it.name.lowercase() }}")
                    out.println("Pixel styles: ${PixelStyle.entries.joinToString { it.name.lowercase() }}")
                    out.println("Palettes: ${paletteMap.keys.sorted().joinToString()}")
                    0
                }
                "autotile" -> {
                    val target = args.getOrNull(1)?.takeIf { !it.startsWith("--") }
                        ?: error("Missing terrain pair name. Use 'list' to see available terrain pairs.")
                    val pair = TerrainPair.valueOf(target.uppercase())
                    val mode = when ((flags["mode"] ?: "blob47").lowercase()) {
                        "blob47", "blob_47", "47" -> AutotileMode.BLOB_47
                        "cardinal16", "cardinal_16", "16" -> AutotileMode.CARDINAL_16
                        else -> error("Unknown mode '${flags["mode"]}'. Expected blob47 or cardinal16.")
                    }
                    val size = flags["size"]?.toInt() ?: 32
                    val seed = flags["seed"]?.toLong() ?: 1337L
                    val outDir = Paths.get(flags["out"] ?: "build/tilesets/autotile_${pair.name.lowercase()}")
                    val split = "split" in flags

                    val gen = AutotileGenerator(seed = seed, tileSize = size)
                    val sheet = gen.generateTerrainAutotile(pair, mode)
                    val result = TilesetExporter.exportAutotile(
                        name = "${pair.name.lowercase()}_${mode.name.lowercase()}",
                        autotile = sheet,
                        outDir = outDir,
                        splitTiles = split
                    )
                    reportResult(out, result)
                    0
                }
                "material" -> {
                    val target = args.getOrNull(1)?.takeIf { !it.startsWith("--") }
                        ?: error("Missing material pattern. Use 'list' to see available patterns.")
                    val pattern = MaterialPattern.valueOf(target.uppercase())
                    val size = flags["size"]?.toInt() ?: 32
                    val seed = flags["seed"]?.toLong() ?: 1337L
                    val frames = flags["frames"]?.toInt() ?: 1
                    val style = PixelStyle.valueOf((flags["style"] ?: "standard").uppercase())
                    val paletteName = (flags["palette"] ?: defaultPaletteFor(pattern)).lowercase()
                    val palette = paletteMap[paletteName]
                        ?: error("Unknown palette '$paletteName'. Use 'list' to see available palettes.")
                    val outDir = Paths.get(flags["out"] ?: "build/tilesets/material_${pattern.name.lowercase()}")
                    val split = "split" in flags

                    val gen = MaterialTileGenerator(seed = seed, tileSize = size)
                    val spec = MaterialSpec(name = pattern.name.lowercase(), pattern = pattern, palette = palette, style = style)
                    val namedTiles = if (frames > 1) {
                        gen.generateAnimatedFrames(spec, frames).mapIndexed { idx, img ->
                            NamedTile("${spec.name}_f$idx", img)
                        }
                    } else {
                        listOf(NamedTile(spec.name, gen.generateTile(spec)))
                    }
                    val columns = namedTiles.size.coerceAtMost(8)
                    val sheet = TileImage.bundle(namedTiles.map { it.image }, columns = columns, tileSize = size)
                    val result = TilesetExporter.exportNamedSheet(
                        name = "${spec.name}_${paletteName}",
                        sheet = sheet,
                        tiles = namedTiles,
                        tileSize = size,
                        columns = columns,
                        outDir = outDir,
                        splitTiles = split
                    )
                    reportResult(out, result)
                    0
                }
                "schema" -> {
                    out.println(TilesetSpecJson.jsonSchema())
                    0
                }
                "prop" -> {
                    val target = args.getOrNull(1)?.takeIf { !it.startsWith("--") }
                        ?: error("Missing prop kind. Use 'list' to see available prop kinds.")
                    val kind = PropKind.valueOf(target.uppercase())
                    val size = flags["size"]?.toInt() ?: 32
                    val seed = flags["seed"]?.toLong() ?: 1337L
                    val style = PixelStyle.valueOf((flags["style"] ?: "standard").uppercase())
                    val outDir = Paths.get(flags["out"] ?: "build/tilesets/prop_${kind.name.lowercase()}")
                    val split = "split" in flags

                    val prop = PropGenerator(seed = seed, tileSize = size)
                        .generateProp(kind.name.lowercase(), kind, style = style)
                    val result = TilesetExporter.exportNamedSheet(
                        name = kind.name.lowercase(),
                        sheet = prop.fullImage,
                        tiles = prop.slicedTiles,
                        tileSize = size,
                        columns = prop.widthTiles,
                        outDir = outDir,
                        splitTiles = split
                    )
                    reportResult(out, result)
                    0
                }
                "spec" -> {
                    val target = args.getOrNull(1)?.takeIf { !it.startsWith("--") }
                        ?: error("Missing spec JSON file path.")
                    val specPath = Paths.get(target)
                    require(Files.isRegularFile(specPath)) { "Spec file not found: $specPath" }
                    val json = Files.readString(specPath)
                    val rendered = TilesetSpecRenderer.renderJson(json)
                    val outDir = Paths.get(flags["out"] ?: "build/tilesets/${rendered.spec.name}")
                    val split = "split" in flags
                    val results = TilesetExporter.exportRenderedSpec(rendered, outDir, splitTiles = split)
                    results.forEach { reportResult(out, it) }
                    0
                }
                "gametilesets" -> {
                    // gametilesets --game <folder> --specs <dir|a.json,b.json> [--first-id 100]
                    val game = flags["game"] ?: error("Missing --game <game folder> for 'gametilesets'")
                    val specArg = flags["specs"] ?: error("Missing --specs <folder or comma-separated spec files> for 'gametilesets'")
                    val files = specArg.split(',').map { Paths.get(it.trim()) }.flatMap { p ->
                        if (Files.isDirectory(p)) Files.list(p).use { st -> st.filter { it.toString().endsWith(".json") }.sorted().toList() } else listOf(p)
                    }
                    require(files.isNotEmpty()) { "No spec files found in '$specArg'" }
                    val layout = if (flags["layout"].equals("rpgmaker", ignoreCase = true)) GameTilesetExporter.Layout.RPG_MAKER else GameTilesetExporter.Layout.PER_SPEC
                    val result = GameTilesetExporter.export(Paths.get(game), files, flags["first-id"]?.toInt() ?: 100, layout)
                    out.println("Wrote ${result.written.size} tilesets (ids ${result.written.firstOrNull()?.fileName ?: "-"} ..) into $game/assets/tilesets and $game/tilesets.index.json")
                    if (result.removed.isNotEmpty()) out.println("Removed ${result.removed.size} stale owned tilesets")
                    out.println("${result.tiles.size} tiles, ${result.props.size} props, ${result.autotiles.size} autotiles indexed; next free id ${result.nextFreeId}")
                    0
                }
                "preview" -> {
                    // preview [--root a,b] [--port 7070] [--lan]: local web dashboard over the PNGs under the roots
                    val roots = (flags["root"] ?: ".").split(',').filter { it.isNotBlank() }.map { Paths.get(it.trim()) }
                    val port = flags["port"]?.toInt() ?: 7070
                    val server = com.morgana.artgen.export.SpritePreviewServer(roots, port, lan = "lan" in flags)
                    val addr = server.start()
                    Runtime.getRuntime().addShutdownHook(Thread { server.stop() })
                    out.println("artgen preview on http://localhost:${addr.port}/  (roots: ${roots.joinToString { it.toAbsolutePath().normalize().toString() }})")
                    if ("lan" in flags) out.println("Listening on every network interface: open http://<this PC's LAN address>:${addr.port}/ on your phone.")
                    out.println("Ctrl+C to stop.")
                    server.await()
                    0
                }
                "heroes" -> {
                    // heroes --spec <file.json> --game <folder> [--update-ui-heights]: bodies to assets/sprites/<id>.png, gear to assets/paperdolls/<id>.png
                    val specPath = Paths.get(flags["spec"] ?: error("Missing --spec <hero spec JSON> for 'heroes'"))
                    val game = Paths.get(flags["game"] ?: error("Missing --game <game folder> for 'heroes'"))
                    val spec = com.morgana.artgen.sprite.hero.HeroSpecJson.parse(Files.readString(specPath))
                    val r = com.morgana.artgen.export.HeroSheetExporter.export(game, spec)
                    out.println("Wrote ${r.written.size} sheets (${spec.bodies.size} bodies, ${spec.gear.size} gear) into $game/assets")
                    out.println("uiHeights: " + r.uiHeights.entries.joinToString(", ") { "\"${it.key}\": ${it.value}" })
                    if ("update-ui-heights" in flags) com.morgana.artgen.export.GameJsonUiHeightsUpdater.update(game, r.uiHeights)
                    0
                }
                "appearance" -> {
                    // appearance --game <folder> [--first-id 100] [--build slim|average|broad] [--cell 32x48] [--write-game-json]
                    val game = Paths.get(flags["game"] ?: error("Missing --game <game folder> for 'appearance'"))
                    val firstId = flags["first-id"]?.toInt() ?: 100
                    val build = com.morgana.artgen.sprite.hero.HeroBuild.valueOf((flags["build"] ?: "average").uppercase())
                    val cellParts = (flags["cell"] ?: "32x48").lowercase().split('x')
                    val cellW = cellParts.getOrNull(0)?.toIntOrNull() ?: 32
                    val cellH = cellParts.getOrNull(1)?.toIntOrNull() ?: 48
                    val writeGameJson = "write-game-json" in flags
                    val r = com.morgana.artgen.export.AppearanceKitExporter.export(
                        gameDir = game,
                        firstId = firstId,
                        build = build,
                        cellWidth = cellW,
                        cellHeight = cellH,
                        writeGameJson = writeGameJson
                    )
                    out.println("Wrote ${r.writtenFiles.size} Paperdoll v2 appearance sheets into ${r.paperdollDir}")
                    out.println("gearIds: " + r.gearIds.entries.joinToString(", ") { "${it.key}=${it.value}" })
                    if (r.updatedGameJson != null) {
                        out.println("Updated appearance catalog in ${r.updatedGameJson}")
                    } else {
                        out.println("appearance:\n${r.catalogJson}")
                    }
                    0
                }
                "season-variants" -> {
                    // season-variants --in <sheet.png> --out <dir> [--seasons summer,fall,winter]
                    val inPath = Paths.get(flags["in"] ?: error("Missing --in <sheet.png> for 'season-variants'"))
                    val outDir = Paths.get(flags["out"] ?: error("Missing --out <dir> for 'season-variants'"))
                    val seasons = (flags["seasons"] ?: "summer,fall,winter").split(',')
                        .map { it.trim().uppercase() }
                        .filter { it.isNotEmpty() }
                        .map { com.morgana.artgen.material.SeasonKind.valueOf(it) }
                    val written = com.morgana.artgen.material.SeasonVariantGenerator.exportVariants(inPath, outDir, seasons)
                    out.println("Wrote ${written.size} seasonal variant(s) into $outDir")
                    0
                }
                "hero-poses" -> {
                    // hero-poses --spec <file.json> --body <id> --out <poses.json> [--sheet <guide.png>]: the poser's joints per frame
                    val specPath = Paths.get(flags["spec"] ?: error("Missing --spec <hero spec JSON> for 'hero-poses'"))
                    val spec = com.morgana.artgen.sprite.hero.HeroSpecJson.parse(Files.readString(specPath))
                    val id = (flags["body"] ?: error("Missing --body <id> for 'hero-poses'")).toInt()
                    val body = spec.bodies.firstOrNull { it.id == id } ?: error("No body $id in $specPath")
                    val outPath = Paths.get(flags["out"] ?: error("Missing --out <poses.json> for 'hero-poses'"))
                    outPath.toAbsolutePath().parent?.let { Files.createDirectories(it) }
                    Files.writeString(outPath, com.morgana.artgen.sprite.hero.HeroPoseExport.json(body.look, spec.frames, spec.cellWidth, spec.cellHeight))
                    flags["sheet"]?.let {
                        val sheetPath = Paths.get(it)
                        sheetPath.toAbsolutePath().parent?.let { d -> Files.createDirectories(d) }
                        com.morgana.artgen.export.PngEncoder.writeToFile(
                            com.morgana.artgen.sprite.hero.HeroRenderer.sheet(body.look, spec.frames, cellW = spec.cellWidth, cellH = spec.cellHeight),
                            sheetPath
                        )
                    }
                    out.println("Wrote joints for body $id to $outPath")
                    0
                }
                "icons" -> {
                    val specPath = Paths.get(flags["spec"] ?: error("Missing --spec <icon spec JSON> for 'icons'"))
                    val game = Paths.get(flags["game"] ?: error("Missing --game <game folder> for 'icons'"))
                    val spec = com.morgana.artgen.icon.IconSpecJson.parse(Files.readString(specPath))
                    val r = com.morgana.artgen.export.IconSheetExporter.export(game, spec)
                    out.println("Wrote ${r.written.size} icon/projectile files (${spec.icons.size} icons, ${spec.projectiles.size} projectiles) into $game/assets")
                    0
                }
                "vfx" -> {
                    val specPath = Paths.get(flags["spec"] ?: error("Missing --spec <vfx spec JSON> for 'vfx'"))
                    val game = Paths.get(flags["game"] ?: error("Missing --game <game folder> for 'vfx'"))
                    val spec = com.morgana.artgen.vfx.VfxSpecJson.parse(Files.readString(specPath))
                    val r = com.morgana.artgen.export.VfxSheetExporter.export(game, spec)
                    out.println("Wrote ${r.written.size} animation strips into $game/assets/animations")
                    0
                }
                "objects" -> {
                    val specPath = Paths.get(flags["spec"] ?: error("Missing --spec <object spec JSON> for 'objects'"))
                    val game = Paths.get(flags["game"] ?: error("Missing --game <game folder> for 'objects'"))
                    val spec = com.morgana.artgen.sprite.ObjectSpriteSpecJson.parse(Files.readString(specPath))
                    val r = com.morgana.artgen.export.ObjectSpriteExporter.export(game, spec)
                    out.println("Wrote ${r.written.size} object sprite sheets into $game/assets/sprites")
                    out.println("uiHeights: " + r.uiHeights.entries.joinToString(", ") { "\"${it.key}\": ${it.value}" })
                    if ("update-ui-heights" in flags) com.morgana.artgen.export.GameJsonUiHeightsUpdater.update(game, r.uiHeights)
                    0
                }
                "monsters" -> {
                    val specPath = Paths.get(flags["spec"] ?: error("Missing --spec <monster spec JSON> for 'monsters'"))
                    val game = Paths.get(flags["game"] ?: error("Missing --game <game folder> for 'monsters'"))
                    val spec = com.morgana.artgen.sprite.MonsterSpecJson.parse(Files.readString(specPath))
                    val r = com.morgana.artgen.export.MonsterSheetExporter.export(game, spec)
                    out.println("Wrote ${r.written.size} monster sprite sheets into $game/assets/sprites")
                    out.println("uiHeights: " + r.uiHeights.entries.joinToString(", ") { "\"${it.key}\": ${it.value}" })
                    if ("update-ui-heights" in flags) com.morgana.artgen.export.GameJsonUiHeightsUpdater.update(game, r.uiHeights)
                    0
                }
                "batch" -> {
                    val manifestPath = Paths.get(flags["manifest"] ?: error("Missing --manifest <manifest.json> for 'batch'"))
                    val game = Paths.get(flags["game"] ?: error("Missing --game <game folder> for 'batch'"))
                    val baseDir = manifestPath.toAbsolutePath().normalize().parent
                    val root = com.morgana.artgen.spec.JsonParser(Files.readString(manifestPath)).parse() as? com.morgana.artgen.spec.JsonValue.Obj
                        ?: error("Manifest must be a JSON object")
                    val allHeights = linkedMapOf<Int, Int>()

                    (root.entries["tilesets"] as? com.morgana.artgen.spec.JsonValue.Obj)?.let { ts ->
                        val orderRel = (ts.entries["order"] as? com.morgana.artgen.spec.JsonValue.Str)?.value
                            ?: error("manifest.tilesets.order is required")
                        val orderFile = baseDir.resolve(orderRel)
                        val files = Files.readAllLines(orderFile)
                            .map { it.trim() }
                            .filter { it.isNotEmpty() }
                            .map { orderFile.parent.resolve(it) }
                        val firstId = (ts.entries["firstId"] as? com.morgana.artgen.spec.JsonValue.Num)?.value?.toInt() ?: 100
                        val layoutStr = (ts.entries["layout"] as? com.morgana.artgen.spec.JsonValue.Str)?.value ?: "rpgmaker"
                        val layout = if (layoutStr.equals("rpgmaker", ignoreCase = true)) GameTilesetExporter.Layout.RPG_MAKER else GameTilesetExporter.Layout.PER_SPEC
                        val res = GameTilesetExporter.export(game, files, firstId, layout)
                        out.println("Wrote ${res.written.size} tilesets (${res.tiles.size} tiles, ${res.props.size} props, ${res.autotiles.size} autotiles)")
                    }
                    (root.entries["heroes"] as? com.morgana.artgen.spec.JsonValue.Str)?.value?.let { rel ->
                        val spec = com.morgana.artgen.sprite.hero.HeroSpecJson.parse(Files.readString(baseDir.resolve(rel)))
                        val r = com.morgana.artgen.export.HeroSheetExporter.export(game, spec)
                        allHeights.putAll(r.uiHeights)
                        out.println("Wrote ${r.written.size} hero/paperdoll sheets")
                    }
                    (root.entries["monsters"] as? com.morgana.artgen.spec.JsonValue.Str)?.value?.let { rel ->
                        val spec = com.morgana.artgen.sprite.MonsterSpecJson.parse(Files.readString(baseDir.resolve(rel)))
                        val r = com.morgana.artgen.export.MonsterSheetExporter.export(game, spec)
                        allHeights.putAll(r.uiHeights)
                        out.println("Wrote ${r.written.size} monster sheets")
                    }
                    (root.entries["objects"] as? com.morgana.artgen.spec.JsonValue.Str)?.value?.let { rel ->
                        val spec = com.morgana.artgen.sprite.ObjectSpriteSpecJson.parse(Files.readString(baseDir.resolve(rel)))
                        val r = com.morgana.artgen.export.ObjectSpriteExporter.export(game, spec)
                        allHeights.putAll(r.uiHeights)
                        out.println("Wrote ${r.written.size} object sheets")
                    }
                    (root.entries["icons"] as? com.morgana.artgen.spec.JsonValue.Str)?.value?.let { rel ->
                        val spec = com.morgana.artgen.icon.IconSpecJson.parse(Files.readString(baseDir.resolve(rel)))
                        val r = com.morgana.artgen.export.IconSheetExporter.export(game, spec)
                        out.println("Wrote ${r.written.size} icon/projectile files")
                    }
                    (root.entries["vfx"] as? com.morgana.artgen.spec.JsonValue.Str)?.value?.let { rel ->
                        val spec = com.morgana.artgen.vfx.VfxSpecJson.parse(Files.readString(baseDir.resolve(rel)))
                        val r = com.morgana.artgen.export.VfxSheetExporter.export(game, spec)
                        out.println("Wrote ${r.written.size} animation strips")
                    }
                    if (allHeights.isNotEmpty()) {
                        out.println("uiHeights: " + allHeights.entries.sortedBy { it.key }.joinToString(", ") { "\"${it.key}\": ${it.value}" })
                        if ("update-ui-heights" in flags) {
                            com.morgana.artgen.export.GameJsonUiHeightsUpdater.update(game, allHeights)?.let {
                                out.println("Updated uiHeights in $it")
                            }
                        }
                    }
                    0
                }
                "paperdoll" -> {
                    val target = (args.getOrNull(1)?.takeIf { !it.startsWith("--") } ?: "all").lowercase()
                    val size = flags["size"]?.toInt() ?: 32
                    val height = flags["height"]?.toInt() ?: size
                    val seed = flags["seed"]?.toLong() ?: 1337L
                    val style = PixelStyle.valueOf((flags["style"] ?: "painted_25d").uppercase())
                    val frames = flags["frames"]?.toInt() ?: 2
                    val directions8 = "directions" in flags || target == "all" || target == "jobs"
                    val outRoot = Paths.get(flags["out"] ?: "build/tilesets/paperdoll")
                    val split = "split" in flags

                    val gen = PaperDollSpriteGenerator(seed = seed, tileSize = size, tileHeight = height)
                    when (target) {
                        "jobs", "all" -> {
                            val (sheet, tiles) = gen.generateAllJobsSheet(
                                include8Directions = directions8,
                                frameCount = frames,
                                style = style
                            )
                            val res = TilesetExporter.exportNamedSheet(
                                name = "paperdoll_jobs_all",
                                sheet = sheet,
                                tiles = tiles,
                                tileSize = size,
                                columns = 10,
                                outDir = if (target == "all") outRoot.resolve("jobs") else outRoot,
                                splitTiles = split
                            )
                            reportResult(out, res)
                        }
                    }
                    when (target) {
                        "monsters", "all" -> {
                            val (sheet, tiles) = gen.generateAllMonstersSheet(
                                frameCount = frames,
                                style = style
                            )
                            val res = TilesetExporter.exportNamedSheet(
                                name = "paperdoll_monsters_all",
                                sheet = sheet,
                                tiles = tiles,
                                tileSize = size,
                                columns = 8,
                                outDir = if (target == "all") outRoot.resolve("monsters") else outRoot,
                                splitTiles = split
                            )
                            reportResult(out, res)
                        }
                    }
                    if (target == "pack") {
                        val themeName = flags["theme"] ?: "highland_hero"
                        val baseTheme = PaperDollThemes.resolve(themeName)
                            ?: error("Unknown paper-doll theme '$themeName'")
                        val ancestry = flags["ancestry"]?.let { BodyAncestry.valueOf(it.uppercase()) } ?: baseTheme.ancestry
                        val proportions = when {
                            size == 64 && height == 64 -> PaperDollProportions.LPC_64X64
                            height == 48 && size == 32 -> PaperDollProportions.RMXP_32X48
                            else -> baseTheme.proportions
                        }
                        val theme = baseTheme.copy(
                            ancestry = ancestry,
                            skinPalette = if (flags["ancestry"] != null) PaperDollTheme.defaultSkinFor(ancestry) else baseTheme.skinPalette,
                            eyeColor = if (flags["ancestry"] != null) PaperDollTheme.defaultEyeFor(ancestry) else baseTheme.eyeColor,
                            style = style,
                            proportions = proportions
                        )
                        val actions = parsePaperDollActions(flags["actions"])
                            ?: listOf(PaperDollAction.IDLE, PaperDollAction.WALK, PaperDollAction.SLASH)
                        val dirs = if (directions8) Direction8.entries else listOf(Direction8.S, Direction8.W, Direction8.E, Direction8.N)
                        val pack = gen.generateEquipmentPack(theme = theme, actions = actions, directions = dirs, style = style)
                        val cols = actions.maxOf { it.defaultFrames }
                        for ((key, pair) in pack) {
                            val (sheet, tiles) = pair
                            val res = TilesetExporter.exportNamedSheet(
                                name = key,
                                sheet = sheet,
                                tiles = tiles,
                                tileSize = size,
                                columns = cols,
                                outDir = outRoot.resolve("pack"),
                                splitTiles = split,
                                exportEngineFormats = false,
                                exportPreview = false,
                                cellHeight = height
                            )
                            reportResult(out, res)
                        }
                    } else if (target == "spec") {
                        val specPath = args.getOrNull(2)?.takeIf { !it.startsWith("--") }
                            ?: error("Missing spec JSON path for 'paperdoll spec <file.json>'")
                        val spec = PaperDollSpecJson.parse(Files.readString(Paths.get(specPath)))
                        val effectiveH = if ("height" in flags) height else spec.tileHeight
                        val effectiveW = if ("size" in flags) size else spec.tileSize
                        val specGen = PaperDollSpriteGenerator(seed = spec.seed, tileSize = effectiveW, tileHeight = effectiveH)
                        val loadout = spec.toLoadout()
                        if (flags["layout"]?.lowercase() == "strip") {
                            Files.createDirectories(outRoot)
                            val comp = specGen.generateEngineStripSheet(
                                loadout = loadout,
                                style = loadout.effectiveTheme().style,
                                includeShadow = spec.includeShadow
                            )
                            val compPath = outRoot.resolve("${spec.name}_strip.png")
                            com.morgana.artgen.export.PngEncoder.writeToFile(comp, compPath)
                            if (spec.exportLayers) {
                                val layersDir = outRoot.resolve("layers")
                                Files.createDirectories(layersDir)
                                for (slot in com.morgana.artgen.sprite.PaperDollSlot.entries) {
                                    if (!spec.includeShadow && slot == com.morgana.artgen.sprite.PaperDollSlot.SHADOW) continue
                                    val layerImg = specGen.generateEngineStripSheet(
                                        loadout = loadout,
                                        style = loadout.effectiveTheme().style,
                                        includeShadow = false,
                                        slots = setOf(slot)
                                    )
                                    com.morgana.artgen.export.PngEncoder.writeToFile(layerImg, layersDir.resolve("${slot.layerName}.png"))
                                }
                            }
                            out.println("Exported strip paper-doll '${spec.name}' -> $compPath (${comp.width}x${comp.height})")
                        } else {
                            val uni = specGen.generateUniversalSheet(
                                name = spec.name,
                                loadout = loadout,
                                actions = spec.actions,
                                directions = spec.resolvedDirections(),
                                style = loadout.effectiveTheme().style,
                                includeShadow = spec.includeShadow
                            )
                            val res = PaperDollExporter.exportUniversal(uni, outRoot, exportLayers = spec.exportLayers)
                            out.println("Exported paper-doll '${spec.name}' -> ${res.compositePng} (${res.layerPngs.size} layers, manifest=${res.manifestJson})")
                        }
                    } else if (target !in setOf("jobs", "monsters", "all")) {
                        val job = PaperDollJob.valueOf(target.uppercase())
                        val stripLayout = flags["layout"]?.lowercase() == "strip"
                        val universalMode = stripLayout || "layers" in flags || "actions" in flags || "theme" in flags || "ancestry" in flags || "attachments" in flags
                        if (universalMode) {
                            val baseTheme = flags["theme"]?.let {
                                PaperDollThemes.resolve(it) ?: error("Unknown paper-doll theme '$it'")
                            } ?: PaperDollTheme.fromJob(job)
                            val ancestry = flags["ancestry"]?.let { BodyAncestry.valueOf(it.uppercase()) } ?: baseTheme.ancestry
                            val proportions = when {
                                size == 64 && height == 64 -> PaperDollProportions.LPC_64X64
                                height == 48 && size == 32 -> PaperDollProportions.RMXP_32X48
                                else -> baseTheme.proportions
                            }
                            val theme = baseTheme.copy(
                                ancestry = ancestry,
                                skinPalette = if (flags["ancestry"] != null && flags["theme"] == null) PaperDollTheme.defaultSkinFor(ancestry) else baseTheme.skinPalette,
                                eyeColor = if (flags["ancestry"] != null && flags["theme"] == null) PaperDollTheme.defaultEyeFor(ancestry) else baseTheme.eyeColor,
                                style = style,
                                proportions = proportions
                            )
                            val attachments = flags["attachments"]?.split(',')
                                ?.map { it.trim() }?.filter { it.isNotEmpty() }
                                ?.map { AttachmentKind.valueOf(it.uppercase()) }
                                ?: PaperDollLoadout.defaultAttachmentsFor(job)
                            val loadout = PaperDollLoadout(
                                job = job,
                                theme = theme,
                                attachments = attachments
                            )
                            if (stripLayout) {
                                Files.createDirectories(outRoot)
                                val comp = gen.generateEngineStripSheet(loadout = loadout, style = style)
                                val compPath = outRoot.resolve("${job.name.lowercase()}_strip.png")
                                com.morgana.artgen.export.PngEncoder.writeToFile(comp, compPath)
                                val layersDir = outRoot.resolve("layers")
                                Files.createDirectories(layersDir)
                                for (slot in com.morgana.artgen.sprite.PaperDollSlot.entries) {
                                    val layerImg = gen.generateEngineStripSheet(loadout = loadout, style = style, slots = setOf(slot))
                                    com.morgana.artgen.export.PngEncoder.writeToFile(layerImg, layersDir.resolve("${slot.layerName}.png"))
                                }
                                out.println("Exported strip paper-doll '${job.name.lowercase()}' -> $compPath (${comp.width}x${comp.height})")
                            } else {
                                val actions = parsePaperDollActions(flags["actions"]) ?: PaperDollAction.ALL
                                val dirs = if (directions8) Direction8.entries else listOf(Direction8.S, Direction8.W, Direction8.E, Direction8.N)
                                val uni = gen.generateUniversalSheet(
                                    name = job.name.lowercase(),
                                    loadout = loadout,
                                    actions = actions,
                                    directions = dirs,
                                    style = style
                                )
                                val res = PaperDollExporter.exportUniversal(uni, outRoot, exportLayers = true)
                                out.println("Exported paper-doll '${job.name.lowercase()}' -> ${res.compositePng} (${res.layerPngs.size} layers, manifest=${res.manifestJson})")
                            }
                        } else {
                            val loadout = PaperDollLoadout.forJob(job)
                            val dirs = if (directions8) Direction8.entries else listOf(Direction8.S)
                            val tiles = dirs.flatMap { dir ->
                                gen.generateCharacterFrames(job.name.lowercase(), loadout, dir, frames, style)
                            }
                            val cols = tiles.size.coerceAtMost(8)
                            val rows = (tiles.size + cols - 1) / cols
                            val sheet = com.morgana.artgen.TileImage(cols * size, rows * size)
                            tiles.forEachIndexed { idx, nt ->
                                sheet.drawImage(nt.image, 0, 0, size, size, (idx % cols) * size, (idx / cols) * size)
                            }
                            val res = TilesetExporter.exportNamedSheet(
                                name = job.name.lowercase(),
                                sheet = sheet,
                                tiles = tiles,
                                tileSize = size,
                                columns = cols,
                                outDir = outRoot,
                                splitTiles = split
                            )
                            reportResult(out, res)
                        }
                    }
                    0
                }
                "dungeon" -> {
                    // dungeon [crypt|ember_forge|mossy_ruins] [--seed 1337] [--out build/tilesets/dungeon_<theme>] [--split]
                    val target = (args.getOrNull(1)?.takeIf { !it.startsWith("--") } ?: "crypt").lowercase()
                    val theme = DungeonTheme.valueOf(target.uppercase())
                    val seed = flags["seed"]?.toLong() ?: 1337L
                    val outDir = Paths.get(flags["out"] ?: "build/tilesets/dungeon_${theme.name.lowercase()}")
                    val split = "split" in flags
                    val bundle = DungeonTilesetGenerator(seed = seed, theme = theme).generateBundle()
                    val res = TilesetExporter.exportNamedSheet(
                        name = "dungeon_${theme.name.lowercase()}",
                        sheet = bundle.sheet,
                        tiles = bundle.tiles,
                        tileSize = bundle.tileSize,
                        columns = bundle.columns,
                        outDir = outDir,
                        splitTiles = split
                    )
                    reportResult(out, res)
                    val propsDir = outDir.resolve("props")
                    Files.createDirectories(propsDir)
                    for ((propName, propImg) in bundle.props) {
                        val p = propsDir.resolve("$propName.png")
                        PngEncoder.writeToFile(propImg, p)
                    }
                    val showcasePng = outDir.resolve("dungeon_${theme.name.lowercase()}_showcase.png")
                    PngEncoder.writeToFile(bundle.showcase, showcasePng)
                    out.println("Wrote ${bundle.props.size} multi-tile props in $propsDir")
                    out.println("Wrote showcase scene: $showcasePng")
                    0
                }
                "plaza" -> {
                    // plaza [--seed 1337] [--out build/tilesets/plaza]: fountain, well, lamp post, bench, planter on one 7 x 4 sheet
                    val (sheet, at) = PlazaGenerator(flags["seed"]?.toLong() ?: 1337L).sheet()
                    val dir = Paths.get(flags["out"] ?: "build/tilesets/plaza")
                    java.nio.file.Files.createDirectories(dir)
                    PngEncoder.writeToFile(sheet, dir.resolve("plaza.png"))
                    out.println("Wrote ${dir.resolve("plaza.png")}")
                    for ((kind, pos) in at) out.println("  ${kind.label}: ${kind.widthTiles} x ${kind.heightTiles} tiles at (${pos.first}, ${pos.second}); blocked from tile row ${kind.blockedFromRow}, rows above are fringe")
                    0
                }
                "grounddetail" -> {
                    // grounddetail [--seed 1337] [--out build/tilesets/grounddetail]: 4 x 4 decal sheet
                    val dir = Paths.get(flags["out"] ?: "build/tilesets/grounddetail")
                    java.nio.file.Files.createDirectories(dir)
                    PngEncoder.writeToFile(GroundDetailGenerator(flags["seed"]?.toLong() ?: 1337L).sheet(), dir.resolve("grounddetail.png"))
                    out.println("Wrote ${dir.resolve("grounddetail.png")}")
                    GroundDetail.entries.forEachIndexed { i, g -> out.println("  (${i % 4}, ${i / 4}) ${g.name.lowercase()}: ${g.label}") }
                    0
                }
                "paving" -> {
                    // paving [--variants 4] [--seed 1337] [--out build/tilesets/paving]: one sheet, a row per kind
                    val variants = flags["variants"]?.toInt() ?: 4
                    val gen = PavingGenerator(flags["seed"]?.toLong() ?: 1337L)
                    val tiles = PavingKind.entries.flatMap { gen.generate(it, variants) }
                    val sheet = TileImage.bundle(tiles.map { it.image }, columns = variants)
                    val res = TilesetExporter.exportNamedSheet(
                        name = "paving", sheet = sheet, tiles = tiles, tileSize = 32, columns = variants,
                        outDir = Paths.get(flags["out"] ?: "build/tilesets/paving"), exportEngineFormats = false, exportPreview = false
                    )
                    reportResult(out, res)
                    PavingKind.entries.forEachIndexed { i, k -> out.println("  row $i: ${k.label}") }
                    0
                }
                "building" -> {
                    // building <kind|all> [--seed 1337] [--out build/tilesets/buildings]
                    val target = (args.getOrNull(1)?.takeIf { !it.startsWith("--") } ?: "all").lowercase()
                    val kinds = if (target == "all") BuildingKind.entries else listOf(BuildingKind.valueOf(target.uppercase()))
                    val gen = BuildingGenerator(flags["seed"]?.toLong() ?: 1337L, flags["theme"]?.let { BuildingTheme.valueOf(it.uppercase()) } ?: BuildingTheme.DEFAULT)
                    val outRoot = Paths.get(flags["out"] ?: "build/tilesets/buildings")
                    val roof = flags["roof"]?.let { BuildingRoof.valueOf(it.uppercase()) }
                    for (kind in kinds) {
                        val fileName = flags["name"] ?: kind.name.lowercase()
                        val built = gen.generate(kind, fileName, roof)
                        val res = TilesetExporter.exportNamedSheet(
                            name = fileName, sheet = built.image, tiles = built.tiles, tileSize = 32,
                            columns = kind.widthTiles, outDir = outRoot, exportEngineFormats = false, exportPreview = false
                        )
                        reportResult(out, res)
                        out.println("  ${kind.label}: ${kind.widthTiles} x ${kind.heightTiles} tiles, door in column ${built.doorColumn} of the bottom (blocked) row; rows above are fringe")
                    }
                    0
                }
                else -> {
                    err.println("Unknown command: $cmd")
                    printUsage(err)
                    1
                }
            }
        } catch (e: IllegalArgumentException) {
            err.println("Error: ${e.message}")
            1
        } catch (e: IllegalStateException) {
            err.println("Error: ${e.message}")
            1
        }
    }

    private fun defaultPaletteFor(pattern: MaterialPattern): String = when (pattern) {
        MaterialPattern.ORGANIC_FBM -> "meadow_grass"
        MaterialPattern.COBBLESTONE -> "slate_stone"
        MaterialPattern.BRICK_MASONRY -> "terracotta_brick"
        MaterialPattern.WOOD_PLANKS -> "timber_wood"
        MaterialPattern.WATER_CAUSTICS -> "ocean_water"
        MaterialPattern.METAL_PLATING -> "void_metal"
        MaterialPattern.DIAGONAL_PAVER -> "ruins_marble"
        MaterialPattern.GLAZED_ROOF_TILE -> "lacquer_red"
        MaterialPattern.JADE_COURTYARD -> "jade_green"
        MaterialPattern.HERRINGBONE_COBBLE -> "dark_iron"
        MaterialPattern.OBSIDIAN_CRAG -> "abyssal_obsidian"
        MaterialPattern.LEAF_CANOPY_CLUSTER -> "highland_grass"
        MaterialPattern.HALF_TIMBER_PLASTER -> "pale_limestone"
        MaterialPattern.SHINGLE_THATCH_ROOF -> "scarlet_roof"
        MaterialPattern.SANCTUARY_COURTYARD -> "cream_marble"
        MaterialPattern.ASPHALT_ROAD -> "urban_asphalt"
        MaterialPattern.HAZARD_GRATE -> "gunmetal_steel"
        MaterialPattern.CYBER_CIRCUIT -> "crt_green"
        MaterialPattern.TUFTED_GROUND -> "meadow_grass"
        MaterialPattern.ROUNDED_STONES -> "earth_dirt"
        MaterialPattern.FLAT_WATER -> "calm_water"
        MaterialPattern.FLAT_PAVER -> "slate_stone"
        MaterialPattern.FLAT_PLANKS -> "timber_wood"
        MaterialPattern.ASHLAR -> "slate_stone"
        MaterialPattern.FURROWED_SOIL -> "earth_dirt"
        MaterialPattern.SMOOTH_GROUND -> "earth_dirt"
        MaterialPattern.SANDSTONE_FLAGS -> "pale_limestone"
    }

    private fun parseFlags(tokens: List<String>): Map<String, String> {
        val map = LinkedHashMap<String, String>()
        var i = 0
        while (i < tokens.size) {
            val tok = tokens[i]
            if (tok.startsWith("--")) {
                val key = tok.removePrefix("--")
                val next = tokens.getOrNull(i + 1)
                if (next != null && !next.startsWith("--")) {
                    map[key] = next
                    i += 2
                } else {
                    map[key] = "true"
                    i += 1
                }
            } else {
                i += 1
            }
        }
        return map
    }

    private fun parsePaperDollActions(raw: String?): List<PaperDollAction>? {
        if (raw.isNullOrBlank()) return null
        return raw.split(',')
            .map { it.trim().lowercase() }
            .filter { it.isNotEmpty() }
            .flatMap { token ->
                when (token) {
                    "all" -> PaperDollAction.ALL
                    "lpc", "lpc_standard" -> PaperDollAction.LPC_STANDARD
                    "extended" -> PaperDollAction.EXTENDED
                    else -> listOf(PaperDollAction.valueOf(token.uppercase()))
                }
            }.distinct()
    }

    private fun reportResult(out: PrintStream, result: ExportResult) {
        out.println("Wrote sheet: ${result.sheetPng}")
        out.println("Wrote metadata: ${result.metadataJson}")
        result.tiledTsx?.let { out.println("Wrote Tiled TSX: $it") }
        result.godotTres?.let { out.println("Wrote Godot TRES: $it") }
        result.previewHtml?.let { out.println("Wrote Preview HTML: $it") }
        if (result.splitTileFiles.isNotEmpty()) {
            out.println("Wrote ${result.splitTileFiles.size} individual tile PNGs.")
        }
    }

    private fun printUsage(out: PrintStream) {
        out.println(
            """
            ArtGen CLI
            Usage:
              list
              autotile <terrainPair> [--mode blob47|cardinal16] [--size 32] [--seed 1337] [--out <dir>] [--split]
              material <pattern> [--palette <name>] [--size 32] [--frames 1] [--style <style>] [--seed 1337] [--out <dir>] [--split]
              prop <kind> [--size 32] [--style <style>] [--seed 1337] [--out <dir>] [--split]
              plaza [--seed 1337] [--out <dir>]   (fountain, well, lamp post, bench, planter)
              grounddetail [--seed 1337] [--out <dir>]   (pebbles, weeds, worn dirt, puddles, ruts, hay, dirt spill)
              paving [--variants 4] [--seed 1337] [--out <dir>]   (town cobble and flagstone tiles, a row per kind)
              building <kind|all> [--theme default|desert|ember|port] [--roof red|brown|slate|green|thatch] [--name <file>] [--seed 1337] [--out <dir>]   (large town buildings: cottage_large inn smithy shop chapel guardhouse great_hall)
              dungeon [crypt|ember_forge|mossy_ruins] [--seed 1337] [--out <dir>] [--split]   (high-craft 2.5D dungeon tileset, sculpted props & showcase room)
              paperdoll <jobs|monsters|all|pack|spec|jobName> [--size 32] [--frames 2] [--directions] [--layers] [--theme <name>] [--ancestry <name>] [--actions <list|all|lpc>] [--attachments <list>] [--style painted_25d|jrpg_32bit] [--seed 1337] [--out <dir>] [--split]
              spec <file.json> [--out <dir>] [--split]
              gametilesets --game <game folder> --specs <folder|a.json,b.json> [--first-id 100] [--layout rpgmaker]   (writes owned tilesets from the id up, plus tilesets.index.json; rpgmaker writes A1 to E role sheets per spec, ten ids apart)
              heroes --spec <hero spec.json> --game <game folder> [--update-ui-heights]   (draws posed 32x48 / 48x64 character bodies to assets/sprites/<id>.png and worn-gear overlays to assets/paperdolls/<id>.png; writes only the ids the spec lists)
              appearance --game <game folder> [--first-id 100] [--build slim|average|broad] [--cell 32x48] [--write-game-json]   (exports tintable Paperdoll v2 cozy appearance sheets: body, eyes, hair, sweaters, overalls, sundresses, shorts/skirts, straw sunhat, apron, and appearance catalog JSON)
              season-variants --in <sheet.png> --out <dir> [--seasons summer,fall,winter]   (derives Summer, Fall, and Winter palette-swapped tileset/prop sheets from a base PNG)
              hero-poses --spec <hero spec.json> --body <id> --out <poses.json> [--sheet <guide.png>]   (writes the poser's joints per frame as screen positions, for motion transfer onto other art)
              icons --spec <icon spec.json> --game <game folder>   (draws item icons to assets/icons/<id>.png and projectiles to assets/projectiles/<id>.png)
              vfx --spec <vfx spec.json> --game <game folder>   (draws horizontal animation strips to assets/animations/<id>.png)
              objects --spec <object spec.json> --game <game folder> [--update-ui-heights]   (draws 23x4 world-object sprite sheets to assets/sprites/<id>.png)
              monsters --spec <monster spec.json> --game <game folder> [--update-ui-heights]   (draws 23x4 monster sprite sheets to assets/sprites/<id>.png)
              batch --manifest <manifest.json> --game <game folder> [--update-ui-heights]   (runs tilesets, heroes, monsters, objects, icons, and vfx in one invocation)
              preview [--root <dir>[,<dir>...]] [--port 7070] [--lan]   (local web dashboard: browse PNG sheets under the roots, play <name>.anim.json animations and engine hero sheets per direction, walk test, auto-refresh; --lan lets a phone on the same network connect)
              schema
            """.trimIndent()
        )
    }
}

fun main(args: Array<String>) {
    val code = ArtGenCli.run(args)
    if (code != 0) exitProcess(code)
}
