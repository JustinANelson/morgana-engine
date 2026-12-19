package com.morgana.artgen.spec

import com.morgana.artgen.NamedTile
import com.morgana.artgen.TileImage
import com.morgana.artgen.autotile.AutotileGenerator
import com.morgana.artgen.autotile.AutotileSheet
import com.morgana.artgen.autotile.AutotileStyle
import com.morgana.artgen.material.MaterialSpec
import com.morgana.artgen.material.MaterialTileGenerator
import com.morgana.artgen.material.PaletteRamp
import com.morgana.artgen.material.RmxpFinish
import com.morgana.artgen.material.TileFinish
import com.morgana.artgen.material.TileDecals
import com.morgana.artgen.structure.BuildingTheme
import com.morgana.artgen.structure.GeneratedProp
import com.morgana.artgen.structure.PropGenerator
import com.morgana.artgen.structure.StructureGenerator

/**
 * Output of rendering a [TilesetSpec]: named material/cliff/prop tiles, optional bundled sheet,
 * named autotile transition sheets, and full multi-tile [GeneratedProp] composites.
 */
data class RenderedTileset(
    val spec: TilesetSpec,
    val tiles: List<NamedTile>,
    val sheet: TileImage?,
    val autotiles: Map<String, AutotileSheet>,
    val props: Map<String, GeneratedProp> = emptyMap()
)

/**
 * Deterministic renderer that turns a [TilesetSpec] (or JSON string) into pixel-art tiles
 * and autotile sheets without I/O or external dependencies.
 */
object TilesetSpecRenderer {

    /**
     * Parses [json] into a [TilesetSpec] and renders it deterministically.
     */
    fun renderJson(json: String): RenderedTileset = render(TilesetSpecJson.parse(json))

    /**
     * Renders [spec] into a [RenderedTileset].
     */
    fun render(spec: TilesetSpec): RenderedTileset {
        val resolvedPalettes = resolvePalettes(spec)
        val rmxp = spec.finish == TileFinish.RMXP
        val materialGen = MaterialTileGenerator(seed = spec.seed, tileSize = spec.tileSize)
        val autotileGen = AutotileGenerator(seed = spec.seed, tileSize = spec.tileSize)
        val structureGen = StructureGenerator(tileSize = spec.tileSize)
        val propGen = PropGenerator(seed = spec.seed, tileSize = spec.tileSize)

        val tiles = mutableListOf<NamedTile>()
        val baseTilesByName = mutableMapOf<String, TileImage>()
        // Tone copies go after every material, so adding tones never moves a tile that was already on a sheet.
        val toneTiles = mutableListOf<NamedTile>()

        for (mat in spec.materials) {
            val palette = mat.inlinePalette?.toPaletteRamp()
                ?: resolvedPalettes[mat.palette!!.lowercase()]
                ?: throw SpecException("Unknown palette '${mat.palette}' for material '${mat.name}'")

            val effStyle = mat.style ?: spec.style
            val mSpec = MaterialSpec(
                name = mat.name,
                pattern = mat.pattern,
                palette = palette,
                accentColor = mat.accentColor?.let { SpecPalettes.parseHexRgba(it) },
                scale = mat.scale,
                detail = mat.detail,
                style = effStyle
            )

            fun maybeDecal(img: TileImage, variantSeed: Long): TileImage {
                val decorated = if (mat.decal != null) TileDecals.applyDecal(img, mat.decal, variantSeed, effStyle, palette) else img
                return if (rmxp) RmxpFinish.cleanTerrain(decorated, seamless = true) else decorated
            }

            val firstOfMaterial = tiles.size
            if (mat.block > 1) {
                // One seamless picture across the block, finished whole so the cut edges match, then cut into tiles.
                val ts = spec.tileSize
                val whole = materialGen.generateBlock(mSpec, mat.block)
                val finished = if (rmxp) RmxpFinish.cleanTerrain(whole, seamless = true) else whole
                for (by in 0 until mat.block) for (bx in 0 until mat.block) {
                    val img = finished.crop(bx * ts, by * ts, ts, ts)
                    tiles += NamedTile(if (bx == 0 && by == 0) mat.name else "${mat.name}_b${bx}_$by", img)
                    if (bx == 0 && by == 0) baseTilesByName[mat.name] = img
                }
            } else if (mat.frames > 1) {
                val frames = materialGen.generateAnimatedFrames(mSpec, mat.frames)
                frames.forEachIndexed { idx, frameImg ->
                    val withDecal = maybeDecal(frameImg, spec.seed + idx * 31L)
                    tiles += NamedTile("${mat.name}_f$idx", withDecal)
                    if (idx == 0) {
                        baseTilesByName[mat.name] = withDecal
                    }
                }
            } else if (mat.variants > 1) {
                for (v in 0 until mat.variants) {
                    val vSeed = spec.seed + v * 7919L
                    val vGen = if (v == 0) materialGen else MaterialTileGenerator(seed = vSeed, tileSize = spec.tileSize)
                    val img = maybeDecal(vGen.generateTile(mSpec), vSeed)
                    val tileName = if (v == 0) mat.name else "${mat.name}_v$v"
                    tiles += NamedTile(tileName, img)
                    if (v == 0) {
                        baseTilesByName[mat.name] = img
                    }
                }
            } else {
                val img = maybeDecal(materialGen.generateTile(mSpec), spec.seed)
                tiles += NamedTile(mat.name, img)
                baseTilesByName[mat.name] = img
            }
            for (k in 1..mat.tones) for (t in tiles.subList(firstOfMaterial, tiles.size)) {
                toneTiles += NamedTile("${t.name}_t$k", com.morgana.artgen.material.ToneShift.apply(t.image, k, mat.toneAmount))
            }
        }
        tiles += toneTiles

        for (cliff in spec.cliffs) {
            val top = baseTilesByName[cliff.topMaterial]
                ?: throw SpecException("Unknown topMaterial '${cliff.topMaterial}'")
            val face = baseTilesByName[cliff.faceMaterial]
                ?: throw SpecException("Unknown faceMaterial '${cliff.faceMaterial}'")
            val trimRgba = cliff.trimColor?.let { SpecPalettes.parseHexRgba(it) }
            val cliffStyle = cliff.style ?: spec.style
            tiles += when {
                cliff.townFacade -> structureGen.generateTownFacadeSet(
                    name = cliff.name,
                    roofMaterial = top,
                    wallMaterial = face,
                    style = cliffStyle,
                    windowGlow = cliff.castShadow,
                    timberColor = trimRgba ?: PaletteRamp.rgba(104, 58, 38)
                )
                cliff.naturalCliff -> structureGen.generateNaturalCliffSet(
                    name = cliff.name,
                    topMaterial = top,
                    faceMaterial = face,
                    style = cliffStyle,
                    lush = cliff.lush
                )
                cliff.a4Layout && cliff.castle -> com.morgana.artgen.structure.CastleWalls.generate(cliff.name, spec.tileSize)
                cliff.a4Layout -> structureGen.generateA4WallSet(
                    name = cliff.name,
                    topMaterial = top,
                    faceMaterial = face,
                    style = cliffStyle,
                    castShadow = cliff.castShadow,
                    trimColor = trimRgba
                )
                else -> structureGen.generateCliffSet(
                    name = cliff.name,
                    topMaterial = top,
                    faceMaterial = face,
                    style = cliffStyle,
                    castShadow = cliff.castShadow,
                    trimColor = trimRgba,
                    lush = cliff.lush
                )
            }
        }

        // Materials and cliffs are graded here, after the cliffs were built from the ungraded materials, so no pixel is
        // graded twice. Autotiles are graded below for the same reason.
        if (rmxp) tiles.replaceAll { NamedTile(it.name, RmxpFinish.grade(it.image, RmxpFinish.TERRAIN)) }

        val unitTiles = mutableListOf<NamedTile>()
        unitTiles += tiles
        val multiProps = mutableListOf<GeneratedProp>()

        val renderedProps = linkedMapOf<String, GeneratedProp>()
        for (prop in spec.props) {
            val primary = prop.primaryPalette?.let {
                resolvedPalettes[it.lowercase()] ?: throw SpecException("Unknown primaryPalette '$it'")
            }
            val secondary = prop.secondaryPalette?.let {
                resolvedPalettes[it.lowercase()] ?: throw SpecException("Unknown secondaryPalette '$it'")
            }
            if (prop.frames > 1) {
                for (f in 0 until prop.frames) {
                    val fName = if (f == 0) prop.name else "${prop.name}_f$f"
                    val raw = propGen.generateProp(
                        name = fName,
                        kind = prop.kind,
                        style = prop.style ?: spec.style,
                        primaryPalette = primary,
                        secondaryPalette = secondary,
                        buildingRoof = prop.roof,
                        buildingTheme = prop.buildingTheme ?: BuildingTheme.DEFAULT,
                        frame = f
                    )
                    val generated = if (rmxp) finishProp(raw, spec.tileSize) else raw
                    renderedProps[fName] = generated
                    tiles += generated.slicedTiles
                    if (generated.widthTiles == 1 && generated.heightTiles == 1) {
                        unitTiles += generated.slicedTiles
                    } else {
                        multiProps += generated
                    }
                }
            } else {
                val raw = propGen.generateProp(
                    name = prop.name,
                    kind = prop.kind,
                    style = prop.style ?: spec.style,
                    primaryPalette = primary,
                    secondaryPalette = secondary,
                    buildingRoof = prop.roof,
                    buildingTheme = prop.buildingTheme ?: BuildingTheme.DEFAULT,
                    frame = 0
                )
                val generated = if (rmxp) finishProp(raw, spec.tileSize) else raw
                renderedProps[prop.name] = generated
                tiles += generated.slicedTiles
                if (generated.widthTiles == 1 && generated.heightTiles == 1) {
                    unitTiles += generated.slicedTiles
                } else {
                    multiProps += generated
                }
            }
        }

        // Stamps last, so adding one never moves a tile already on a sheet.
        for (st in spec.stamps) {
            fun pal(n: String) = resolvedPalettes[n.lowercase()] ?: throw SpecException("Unknown palette '$n' for stamp '${st.name}'")
            val main = pal(st.palette)
            tiles += com.morgana.artgen.structure.StampGenerator(spec.seed, spec.tileSize).generate(
                st.name, st.kind, st.widthTiles, st.heightTiles, main, st.bandPalette?.let(::pal) ?: main,
                SpecPalettes.parseHexRgba(st.accentColor), st.ringWidth, st.stoneLength, st.centerRadius,
                finish = { if (rmxp) RmxpFinish.cleanTerrain(it, seamless = false) else it }
            )
        }

        val sheet = if (tiles.isNotEmpty()) {
            bundleWith2DProps(unitTiles, multiProps, spec.tileSize, spec.columns)
        } else {
            null
        }

        val autotiles = linkedMapOf<String, AutotileSheet>()
        for (auto in spec.autotiles) {
            val cols = auto.columns ?: AutotileGenerator.defaultColumns(auto.mode)
            val renderedAuto = if (auto.terrainPair != null) {
                autotileGen.generateTerrainAutotile(auto.terrainPair, auto.mode, cols)
            } else {
                val fg = baseTilesByName[auto.foregroundMaterial]
                    ?: throw SpecException("Unknown foregroundMaterial '${auto.foregroundMaterial}'")
                val bg = if (auto.backgroundMaterial.equals("transparent", ignoreCase = true)) {
                    TileImage(spec.tileSize, spec.tileSize)
                } else {
                    baseTilesByName[auto.backgroundMaterial]
                        ?: throw SpecException("Unknown backgroundMaterial '${auto.backgroundMaterial}'")
                }
                val style = auto.style?.toAutotileStyle(spec.style) ?: AutotileStyle(pixelStyle = spec.style)
                autotileGen.generateAutotile(fg, bg, auto.mode, style, cols)
            }
            autotiles[auto.name] = if (rmxp) {
                renderedAuto.copy(image = RmxpFinish.grade(renderedAuto.image, RmxpFinish.TERRAIN))
            } else {
                renderedAuto
            }
        }

        return RenderedTileset(
            spec = spec,
            tiles = tiles,
            sheet = sheet,
            autotiles = autotiles,
            props = renderedProps
        )
    }

    /** Applies [RmxpFinish.finishObject] to the whole prop picture (so the outline follows the real silhouette) and re-slices it. */
    private fun finishProp(prop: GeneratedProp, tileSize: Int): GeneratedProp {
        val full = RmxpFinish.finishObject(prop.fullImage)
        val slices = prop.slicedTiles.mapIndexed { idx, tile ->
            val col = idx % prop.widthTiles
            val row = idx / prop.widthTiles
            NamedTile(tile.name, full.crop(col * tileSize, row * tileSize, tileSize, tileSize))
        }
        return prop.copy(fullImage = full, slicedTiles = slices)
    }

    private fun resolvePalettes(spec: TilesetSpec): Map<String, PaletteRamp> {
        val merged = linkedMapOf<String, PaletteRamp>()
        merged.putAll(SpecPalettes.presets)
        spec.palettes.forEach { (name, paletteSpec) ->
            merged[name.lowercase()] = paletteSpec.toPaletteRamp()
        }
        return merged
    }

    private fun bundleWith2DProps(
        unitTiles: List<NamedTile>,
        multiProps: List<GeneratedProp>,
        tileSize: Int,
        columns: Int
    ): TileImage {
        val unitRows = if (unitTiles.isEmpty()) 0 else (unitTiles.size + columns - 1) / columns
        var curCol = 0
        var curRow = unitRows
        var bandHeight = 0
        val placements = mutableListOf<Triple<GeneratedProp, Int, Int>>()
        for (prop in multiProps) {
            if (prop.widthTiles <= columns && curCol + prop.widthTiles > columns) {
                curRow += bandHeight
                curCol = 0
                bandHeight = 0
            }
            placements += Triple(prop, curCol, curRow)
            curCol += prop.widthTiles
            bandHeight = maxOf(bandHeight, prop.heightTiles)
        }
        val totalRows = (curRow + bandHeight).coerceAtLeast(1)
        val sheet = TileImage(columns * tileSize, totalRows * tileSize)

        unitTiles.forEachIndexed { idx, named ->
            val col = idx % columns
            val row = idx / columns
            sheet.drawImage(named.image, 0, 0, tileSize, tileSize, col * tileSize, row * tileSize)
        }
        for ((prop, col, row) in placements) {
            sheet.drawImage(
                prop.fullImage,
                0,
                0,
                prop.fullImage.width,
                prop.fullImage.height,
                col * tileSize,
                row * tileSize
            )
        }
        return sheet
    }
}
