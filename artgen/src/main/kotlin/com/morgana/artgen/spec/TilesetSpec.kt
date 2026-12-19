package com.morgana.artgen.spec

import com.morgana.artgen.autotile.AutotileEdge
import com.morgana.artgen.autotile.AutotileMode
import com.morgana.artgen.autotile.AutotileStyle
import com.morgana.artgen.autotile.TerrainPair
import com.morgana.artgen.material.DecalKind
import com.morgana.artgen.material.MaterialPattern
import com.morgana.artgen.material.PalettePresets
import com.morgana.artgen.material.PaletteRamp
import com.morgana.artgen.material.PixelStyle
import com.morgana.artgen.structure.BuildingRoof
import com.morgana.artgen.structure.BuildingTheme
import com.morgana.artgen.structure.PropKind

/**
 * Registry of built-in named [PaletteRamp] presets addressable from LLM tileset specs.
 */
object SpecPalettes {
    val presets: Map<String, PaletteRamp> = mapOf(
        "meadow_grass" to PalettePresets.MEADOW_GRASS,
        "autumn_grass" to PalettePresets.AUTUMN_GRASS,
        "earth_dirt" to PalettePresets.EARTH_DIRT,
        "slate_stone" to PalettePresets.SLATE_STONE,
        "ocean_water" to PalettePresets.OCEAN_WATER,
        "calm_water" to PalettePresets.CALM_WATER,
        "desert_sand" to PalettePresets.DESERT_SAND,
        "timber_wood" to PalettePresets.TIMBER_WOOD,
        "frost_snow" to PalettePresets.FROST_SNOW,
        "lava_magma" to PalettePresets.LAVA_MAGMA,
        "void_metal" to PalettePresets.VOID_METAL,
        "terracotta_brick" to PalettePresets.TERRACOTTA_BRICK,
        "gameboy_dmg" to PalettePresets.GAMEBOY_DMG,
        "nes_overworld" to PalettePresets.NES_OVERWORLD,
        "nes_dungeon" to PalettePresets.NES_DUNGEON,
        "pico8_forest" to PalettePresets.PICO8_FOREST,
        "pico8_water" to PalettePresets.PICO8_WATER,
        "classic_rpg_grass" to PalettePresets.CLASSIC_RPG_GRASS,
        "classic_rpg_earth" to PalettePresets.CLASSIC_RPG_EARTH,
        "classic_rpg_stone" to PalettePresets.CLASSIC_RPG_STONE,
        "ruins_marble" to PalettePresets.RUINS_MARBLE,
        "ruins_slate" to PalettePresets.RUINS_SLATE,
        "ruins_gold" to PalettePresets.RUINS_GOLD,
        "ruins_terra" to PalettePresets.RUINS_TERRA,
        "ruins_blue" to PalettePresets.RUINS_BLUE,
        "jade_green" to PalettePresets.JADE_GREEN,
        "lacquer_red" to PalettePresets.LACQUER_RED,
        "celestial_gold" to PalettePresets.CELESTIAL_GOLD,
        "mystic_silk" to PalettePresets.MYSTIC_SILK,
        "dragon_bronze" to PalettePresets.DRAGON_BRONZE,
        "abyssal_obsidian" to PalettePresets.ABYSSAL_OBSIDIAN,
        "rift_crimson" to PalettePresets.RIFT_CRIMSON,
        "dark_iron" to PalettePresets.DARK_IRON,
        "ancient_leaf" to PalettePresets.ANCIENT_LEAF,
        "relic_amber" to PalettePresets.RELIC_AMBER,
        "highland_grass" to PalettePresets.HIGHLAND_GRASS,
        "warm_timber" to PalettePresets.WARM_TIMBER,
        "pale_limestone" to PalettePresets.PALE_LIMESTONE,
        "scarlet_roof" to PalettePresets.SCARLET_ROOF,
        "rune_gold" to PalettePresets.RUNE_GOLD,
        "cream_marble" to PalettePresets.CREAM_MARBLE,
        "forest_jade" to PalettePresets.FOREST_JADE,
        "arcane_violet" to PalettePresets.ARCANE_VIOLET,
        "dune_sandstone" to PalettePresets.DUNE_SANDSTONE,
        "pastel_pink" to PalettePresets.PASTEL_PINK,
        "gunmetal_steel" to PalettePresets.GUNMETAL_STEEL,
        "urban_asphalt" to PalettePresets.URBAN_ASPHALT,
        "crt_green" to PalettePresets.CRT_GREEN,
        "siren_blue" to PalettePresets.SIREN_BLUE,
        "hazard_amber" to PalettePresets.HAZARD_AMBER,
        "neon_crimson" to PalettePresets.NEON_CRIMSON,
        "neon_violet" to PalettePresets.NEON_VIOLET,
        "toxic_sludge" to PalettePresets.TOXIC_SLUDGE,
        "dungeon_flagstone" to PalettePresets.DUNGEON_FLAGSTONE,
        "dungeon_cobble_wall" to PalettePresets.DUNGEON_COBBLE_WALL,
        "dungeon_teal_water" to PalettePresets.DUNGEON_TEAL_WATER,
        "dungeon_sculpted_slate" to PalettePresets.DUNGEON_SCULPTED_SLATE,
        "dungeon_treasure_gold" to PalettePresets.DUNGEON_TREASURE_GOLD,
        "dungeon_bone" to PalettePresets.DUNGEON_BONE,
        "dungeon_spectral_flame" to PalettePresets.DUNGEON_SPECTRAL_FLAME,
        "dungeon_chest_wood" to PalettePresets.DUNGEON_CHEST_WOOD
    )

    /**
     * Parses `#RRGGBB` or `#RRGGBBAA` hex strings into packed RGBA8888 integers.
     */
    fun parseHexRgba(hex: String): Int {
        val trimmed = hex.trim()
        val raw = if (trimmed.startsWith("#")) trimmed.substring(1) else trimmed
        return when (raw.length) {
            6 -> {
                val rgb = raw.toLongOrNull(16)
                    ?: throw SpecException("Invalid hex color '$hex'")
                ((rgb.toInt() shl 8) or 0xFF)
            }
            8 -> {
                val rgba = raw.toLongOrNull(16)
                    ?: throw SpecException("Invalid hex color '$hex'")
                rgba.toInt()
            }
            else -> throw SpecException("Hex color '$hex' must be #RRGGBB or #RRGGBBAA")
        }
    }

    /**
     * Formats a packed RGBA8888 integer as `#RRGGBBAA` (or `#RRGGBB` when opaque).
     */
    fun formatHexRgba(rgba: Int): String {
        val r = (rgba ushr 24) and 0xFF
        val g = (rgba ushr 16) and 0xFF
        val b = (rgba ushr 8) and 0xFF
        val a = rgba and 0xFF
        return if (a == 255) {
            "#%02X%02X%02X".format(r, g, b)
        } else {
            "#%02X%02X%02X%02X".format(r, g, b, a)
        }
    }
}

/**
 * Palette definition in a [TilesetSpec]: either an explicit list of hex color stops
 * or a generated hue-shifted ramp from a single [baseColor].
 */
data class PaletteSpec(
    val colors: List<String>? = null,
    val baseColor: String? = null,
    val steps: Int = 5,
    val hueShift: Float = 0.06f,
    val valueSpread: Float = 0.35f
) {
    init {
        val hasColors = !colors.isNullOrEmpty()
        val hasBase = !baseColor.isNullOrBlank()
        if (hasColors == hasBase) {
            throw SpecException("PaletteSpec must specify either 'colors' or 'baseColor' (not both or neither)")
        }
        if (hasColors && colors.size < 2) {
            throw SpecException("PaletteSpec 'colors' requires at least 2 color stops")
        }
        if (steps < 2) {
            throw SpecException("PaletteSpec 'steps' must be >= 2, got $steps")
        }
    }

    /**
     * Resolves this spec into a concrete [PaletteRamp].
     */
    fun toPaletteRamp(): PaletteRamp {
        return if (!colors.isNullOrEmpty()) {
            PaletteRamp(colors.map { SpecPalettes.parseHexRgba(it) }.toIntArray())
        } else {
            PaletteRamp.fromBaseColor(
                baseRgba = SpecPalettes.parseHexRgba(baseColor!!),
                steps = steps,
                hueShift = hueShift,
                valueSpread = valueSpread
            )
        }
    }
}

/**
 * Specification for a single procedural material tile (or animated frame sequence) in a [TilesetSpec].
 */
data class MaterialTileSpec(
    val name: String,
    val pattern: MaterialPattern,
    val palette: String? = null,
    val inlinePalette: PaletteSpec? = null,
    val accentColor: String? = null,
    val scale: Float = 1f,
    val detail: Float = 0.5f,
    val frames: Int = 1,
    val variants: Int = 1,
    val decal: DecalKind? = null,
    val style: PixelStyle? = null,
    /** Tone copies `<name>_t1` to `_t<tones>` of every tile of this material (0 to 6; see [com.morgana.artgen.material.ToneShift]). */
    val tones: Int = 0,
    /** How strong the tone copies are (0.01 to 0.3). */
    val toneAmount: Float = 0.06f,
    /**
     * Draw the pattern once across [block] x [block] tiles and cut it (1 to 8; only for patterns in
     * [com.morgana.artgen.material.MaterialTileGenerator.BLOCK_PATTERNS]): tile (x, y) of the block is `<name>_b<x>_<y>`,
     * and (0, 0) is `<name>`. A map builder lays them out by position, so the pattern shows no tile grid.
     */
    val block: Int = 1
) {
    init {
        if (name.isBlank()) throw SpecException("MaterialTileSpec 'name' must not be blank")
        if (tones !in 0..com.morgana.artgen.material.ToneShift.MAX) throw SpecException("Material '$name' tones must be 0..6, got $tones")
        if (toneAmount !in 0.01f..0.3f) throw SpecException("Material '$name' toneAmount must be 0.01..0.3, got $toneAmount")
        if (block !in 1..8) throw SpecException("Material '$name' block must be 1..8, got $block")
        if (block > 1 && pattern !in com.morgana.artgen.material.MaterialTileGenerator.BLOCK_PATTERNS) {
            throw SpecException("Material '$name' pattern $pattern cannot be drawn across a block (block must be 1)")
        }
        if (block > 1 && (frames > 1 || variants > 1)) throw SpecException("Material '$name' with block > 1 must have 1 frame and 1 variant")
        if ((palette == null) == (inlinePalette == null)) {
            throw SpecException("Material '$name' must specify either 'palette' name or 'inlinePalette'")
        }
        if (scale <= 0f) throw SpecException("Material '$name' scale must be positive, got $scale")
        if (detail !in 0f..1f) throw SpecException("Material '$name' detail must be in 0..1, got $detail")
        if (frames < 1) throw SpecException("Material '$name' frames must be >= 1, got $frames")
        if (variants < 1) throw SpecException("Material '$name' variants must be >= 1, got $variants")
    }
}

/**
 * A stamp (meta-tile) in a [TilesetSpec]: one design drawn across [widthTiles] x [heightTiles] tiles and cut into tiles
 * `<name>_s<x>_<y>` (see [com.morgana.artgen.structure.StampGenerator]). [palette] is the main stone, [bandPalette] the
 * contrasting stone (default: the main one), [accentColor] the inlay; [ringWidth], [stoneLength] and [centerRadius] are in
 * pixels.
 */
data class StampSpec(
    val name: String,
    val kind: com.morgana.artgen.structure.StampKind = com.morgana.artgen.structure.StampKind.RADIAL_PAVING,
    val widthTiles: Int,
    val heightTiles: Int,
    val palette: String,
    val bandPalette: String? = null,
    val accentColor: String = "#84EBDA",
    val ringWidth: Float = 13f,
    val stoneLength: Float = 15f,
    val centerRadius: Float = 28f
) {
    init {
        if (name.isBlank()) throw SpecException("StampSpec 'name' must not be blank")
        if (widthTiles !in 1..16 || heightTiles !in 1..16) throw SpecException("Stamp '$name' must be 1..16 tiles each way, got ${widthTiles}x$heightTiles")
        if (ringWidth !in 4f..64f) throw SpecException("Stamp '$name' ringWidth must be 4..64, got $ringWidth")
        if (stoneLength !in 4f..64f) throw SpecException("Stamp '$name' stoneLength must be 4..64, got $stoneLength")
        if (centerRadius !in 0f..256f) throw SpecException("Stamp '$name' centerRadius must be 0..256, got $centerRadius")
        SpecPalettes.parseHexRgba(accentColor)
    }
}

/**
 * Optional transition style overrides for an [AutotileLayerSpec].
 */
data class AutotileStyleSpec(
    val margin: Float = 5f,
    val rimWidth: Float = 2f,
    val wobbleAmplitude: Float = 3.5f,
    val rimColor: String? = null,
    val pixelStyle: PixelStyle? = null,
    val edge: AutotileEdge = AutotileEdge.SOFT,
    val shadow: Float = 0.25f
) {
    init {
        if (shadow !in 0f..1f) throw SpecException("AutotileStyleSpec shadow must be in 0..1, got $shadow")
        if (margin < 0f) throw SpecException("AutotileStyleSpec margin must be non-negative, got $margin")
        if (rimWidth < 0f) throw SpecException("AutotileStyleSpec rimWidth must be non-negative, got $rimWidth")
        if (wobbleAmplitude < 0f) throw SpecException("AutotileStyleSpec wobbleAmplitude must be non-negative, got $wobbleAmplitude")
    }

    fun toAutotileStyle(inheritedStyle: PixelStyle = PixelStyle.STANDARD): AutotileStyle = AutotileStyle(
        margin = margin,
        rimWidth = rimWidth,
        wobbleAmplitude = wobbleAmplitude,
        rimColor = rimColor?.let { SpecPalettes.parseHexRgba(it) },
        pixelStyle = pixelStyle ?: inheritedStyle,
        edge = edge,
        shadow = shadow
    )
}

/**
 * Specification for generating an autotile transition sheet in a [TilesetSpec].
 * Supports either a built-in [terrainPair] or a custom [foregroundMaterial] over [backgroundMaterial].
 */
data class AutotileLayerSpec(
    val name: String,
    val mode: AutotileMode = AutotileMode.BLOB_47,
    val columns: Int? = null,
    val terrainPair: TerrainPair? = null,
    val foregroundMaterial: String? = null,
    val backgroundMaterial: String? = null,
    val style: AutotileStyleSpec? = null
) {
    init {
        if (name.isBlank()) throw SpecException("AutotileLayerSpec 'name' must not be blank")
        if (columns != null && columns <= 0) {
            throw SpecException("Autotile '$name' columns must be positive, got $columns")
        }
        val hasPair = terrainPair != null
        val hasCustom = foregroundMaterial != null && backgroundMaterial != null
        if (!hasPair && !hasCustom) {
            throw SpecException(
                "Autotile '$name' must specify either 'terrainPair' or both 'foregroundMaterial' and 'backgroundMaterial'"
            )
        }
        if (hasPair && (foregroundMaterial != null || backgroundMaterial != null)) {
            throw SpecException(
                "Autotile '$name' cannot specify both 'terrainPair' and custom foreground/background materials"
            )
        }
    }
}

/**
 * Specification for a modular 3/4-perspective cliff or wall set in a [TilesetSpec].
 */
data class CliffLayerSpec(
    val name: String,
    val topMaterial: String,
    val faceMaterial: String,
    val castShadow: Boolean = true,
    val trimColor: String? = null,
    val style: PixelStyle? = null,
    val a4Layout: Boolean = false,
    val townFacade: Boolean = false,
    /** Plain 6-tile cliffs only: the cap overhangs the face with a ragged, outlined grass lip. */
    val lush: Boolean = false,
    /** `a4Layout` only: draw the set as a castle rampart (flagstone, merlons, brick face) instead of the dark-void wall. */
    val castle: Boolean = false,
    /** 15-tile natural outdoor cliff set: overhanging lush cap, striated rock face, climbable stairs, and base drop shadows. */
    val naturalCliff: Boolean = false
) {
    init {
        if (name.isBlank()) throw SpecException("CliffLayerSpec 'name' must not be blank")
        if (topMaterial.isBlank()) throw SpecException("Cliff '$name' topMaterial must not be blank")
        if (faceMaterial.isBlank()) throw SpecException("Cliff '$name' faceMaterial must not be blank")
    }
}

/**
 * Specification for a multi-tile or single-tile 3/4-perspective prop in a [TilesetSpec].
 */
data class PropLayerSpec(
    val name: String,
    val kind: PropKind,
    val primaryPalette: String? = null,
    val secondaryPalette: String? = null,
    val style: PixelStyle? = null,
    /** Roof colour for a building kind (`INN`, `SMITHY`...); ignored by other kinds. */
    val roof: BuildingRoof? = null,
    /** Wall colours for a building kind; ignored by other kinds. */
    val buildingTheme: BuildingTheme? = null,
    /** Number of animation frames (1..16). Frame 0..N-1 are packed side-by-side when > 1 (e.g. spinning windmill). */
    val frames: Int = 1
) {
    init {
        if (name.isBlank()) throw SpecException("PropLayerSpec 'name' must not be blank")
        if (frames !in 1..16) throw SpecException("Prop '$name' frames must be 1..16, got $frames")
    }
}

/**
 * Top-level structured tileset specification that an LLM can emit as JSON and
 * [TilesetSpecRenderer] can deterministically render into tiles and autotile sheets.
 */
data class TilesetSpec(
    val name: String,
    val seed: Long = 1337L,
    val tileSize: Int = 32,
    val columns: Int = 8,
    val style: PixelStyle = PixelStyle.STANDARD,
    val palettes: Map<String, PaletteSpec> = emptyMap(),
    val materials: List<MaterialTileSpec> = emptyList(),
    val autotiles: List<AutotileLayerSpec> = emptyList(),
    val cliffs: List<CliffLayerSpec> = emptyList(),
    val props: List<PropLayerSpec> = emptyList(),
    val stamps: List<StampSpec> = emptyList(),
    /** When set, the game exporter writes a glow mask `<id>_glow.png` beside every sheet that has glowing pixels. */
    val glow: com.morgana.artgen.material.GlowSpec? = null,
    /** Sheet-wide finishing pass ([com.morgana.artgen.material.RmxpFinish] for `RMXP`); `NONE` keeps the raw drawing. */
    val finish: com.morgana.artgen.material.TileFinish = com.morgana.artgen.material.TileFinish.NONE
) {
    init {
        validate()
    }

    private fun isKnownPalette(paletteName: String): Boolean {
        val key = paletteName.lowercase()
        return key in SpecPalettes.presets ||
            paletteName in palettes ||
            key in palettes.keys.map { it.lowercase() }
    }

    private fun validate() {
        if (name.isBlank()) throw SpecException("TilesetSpec 'name' must not be blank")
        if (tileSize < 8 || tileSize % 2 != 0) {
            throw SpecException("TilesetSpec 'tileSize' must be an even integer >= 8, got $tileSize")
        }
        if (columns <= 0) {
            throw SpecException("TilesetSpec 'columns' must be positive, got $columns")
        }
        if (materials.isEmpty() && autotiles.isEmpty() && cliffs.isEmpty() && props.isEmpty()) {
            throw SpecException("TilesetSpec '$name' must define at least one material, autotile, cliff, or prop")
        }

        val stampNames = mutableSetOf<String>()
        for (st in stamps) {
            if (!stampNames.add(st.name)) throw SpecException("Duplicate stamp name '${st.name}' in TilesetSpec '$name'")
            for (pal in listOfNotNull(st.palette, st.bandPalette)) {
                if (!isKnownPalette(pal)) throw SpecException("Stamp '${st.name}' references unknown palette '$pal'")
            }
        }

        val materialNames = mutableSetOf<String>()
        for (mat in materials) {
            if (!materialNames.add(mat.name)) {
                throw SpecException("Duplicate material name '${mat.name}' in TilesetSpec '$name'")
            }
            if (mat.palette != null && !isKnownPalette(mat.palette)) {
                throw SpecException(
                    "Material '${mat.name}' references unknown palette '${mat.palette}'"
                )
            }
            mat.accentColor?.let { SpecPalettes.parseHexRgba(it) }
        }

        val autotileNames = mutableSetOf<String>()
        for (auto in autotiles) {
            if (!autotileNames.add(auto.name)) {
                throw SpecException("Duplicate autotile name '${auto.name}' in TilesetSpec '$name'")
            }
            if (auto.foregroundMaterial != null && auto.foregroundMaterial !in materialNames) {
                throw SpecException(
                    "Autotile '${auto.name}' references unknown foregroundMaterial '${auto.foregroundMaterial}'"
                )
            }
            if (auto.backgroundMaterial != null &&
                !auto.backgroundMaterial.equals("transparent", ignoreCase = true) &&
                auto.backgroundMaterial !in materialNames
            ) {
                throw SpecException(
                    "Autotile '${auto.name}' references unknown backgroundMaterial '${auto.backgroundMaterial}'"
                )
            }
            auto.style?.rimColor?.let { SpecPalettes.parseHexRgba(it) }
        }

        val cliffNames = mutableSetOf<String>()
        for (cliff in cliffs) {
            if (!cliffNames.add(cliff.name)) {
                throw SpecException("Duplicate cliff name '${cliff.name}' in TilesetSpec '$name'")
            }
            if (cliff.topMaterial !in materialNames) {
                throw SpecException("Cliff '${cliff.name}' references unknown topMaterial '${cliff.topMaterial}'")
            }
            if (cliff.faceMaterial !in materialNames) {
                throw SpecException("Cliff '${cliff.name}' references unknown faceMaterial '${cliff.faceMaterial}'")
            }
            cliff.trimColor?.let { SpecPalettes.parseHexRgba(it) }
        }

        val propNames = mutableSetOf<String>()
        for (prop in props) {
            if (!propNames.add(prop.name)) {
                throw SpecException("Duplicate prop name '${prop.name}' in TilesetSpec '$name'")
            }
            if (prop.primaryPalette != null && !isKnownPalette(prop.primaryPalette)) {
                throw SpecException("Prop '${prop.name}' references unknown primaryPalette '${prop.primaryPalette}'")
            }
            if (prop.secondaryPalette != null && !isKnownPalette(prop.secondaryPalette)) {
                throw SpecException("Prop '${prop.name}' references unknown secondaryPalette '${prop.secondaryPalette}'")
            }
        }

        palettes.values.forEach { it.toPaletteRamp() }
    }
}
