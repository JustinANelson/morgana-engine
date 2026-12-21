package com.morgana.gameart.sprite

import com.morgana.artgen.*
import com.morgana.artgen.material.*
import com.morgana.artgen.spec.*
import com.morgana.artgen.sprite.*
import com.morgana.artgen.structure.*
import com.morgana.artgen.export.*
import com.morgana.artgen.autotile.*
import com.morgana.gameart.export.*
import com.morgana.gameart.whiteriver.*

import com.morgana.artgen.NamedTile
import com.morgana.artgen.TileImage
import com.morgana.artgen.material.PalettePresets
import com.morgana.artgen.material.PaletteRamp
import com.morgana.artgen.material.PixelDither
import com.morgana.artgen.material.PixelStyle
import com.morgana.artgen.material.SpriteFinish
import kotlin.math.abs
import kotlin.math.hypot

/**
 * Town NPC definitions mapped to their Morgana Engine sprite IDs (`10..21`).
 */
enum class RpgNpcKind(val spriteId: Int, val displayName: String) {
    CAPTAIN(10, "General / Captain"),
    PHARMACIST(11, "Pharmacist"),
    BLACKSMITH(12, "Blacksmith / Armorer"),
    GEMWRIGHT(13, "Gemwright"),
    WAREHOUSEMAN(14, "Warehouseman"),
    WAYMASTER(15, "Waymaster"),
    GUILD_DIRECTOR(16, "Guild Director"),
    ASHGATE_WARDEN(17, "Ashgate Warden"),
    SALTMERE_ENVOY(18, "Saltmere Envoy"),
    CLASS_MASTER(19, "Ascension Master"),
    SKERRY_SCOUT(20, "Skerry Isle Scout"),
    TOWN_GUARD(21, "Town Guard")
}

/**
 * Monster & boss definitions mapped to their Morgana Engine sprite IDs (`101..122`).
 */
enum class RpgEnemyKind(val spriteId: Int, val key: String, val displayName: String, val isBoss: Boolean = false) {
    PHEASANT(101, "pheasant", "Stubblehen"),
    TURTLEDOVE(102, "turtledove", "Gleaning Dove"),
    ROBIN(103, "robin", "Thistlefinch"),
    APPARITION(104, "apparition", "Ghostlight"),
    POLTERGEIST(105, "poltergeist", "Lantern Imp"),
    WINGED_SNAKE(106, "winged_snake", "Gale Serpent"),
    BANDIT(107, "bandit", "Bandit"),
    RATLING(108, "ratling", "Tunnel Gnasher"),
    FIRE_SPIRIT(109, "fire_spirit", "Ember Wisp"),
    MACAQUE(110, "macaque", "Scree Scrambler"),
    GIANT_APE(111, "giant_ape", "Stonehide"),
    THUNDER_APE(112, "thunder_ape", "Thunderhide"),
    ELF_APE(113, "elf_ape", "Mistfur Stalker"),
    SAND_MONSTER(114, "sand_monster", "Glass Burrower"),
    HILL_MONSTER(115, "hill_monster", "Slag Hulk"),
    SCORPION(116, "scorpion", "Shardtail"),
    BLADE_GHOST(117, "blade_ghost", "Mirage Reaper"),
    BIRDMAN(118, "birdman", "Skerry Harpy"),
    HAWKING(119, "hawking", "Gale Raptor"),
    TERATO_DRAGON(120, "terato_dragon", "Terato Dragon", isBoss = true),
    SNOW_BANSHEE(121, "snow_banshee", "Mournwail", isBoss = true),
    SWORD_MASTER(122, "sword_master", "Hollow Knight", isBoss = true)
}

/**
 * Generates composited 32x48 RMXP-style NPC and enemy sprite sheets
 * matching the `4 cols x 36 rows` (9-action x 4-direction) layout and selective-outline style.
 */
class RpgSpriteGenerator(
    val seed: Long = 1337L,
    val cellWidth: Int = 32,
    val cellHeight: Int = 48
) {
    internal val dollGen = PaperDollSpriteGenerator(seed = seed, tileSize = cellWidth, tileHeight = cellHeight)

    /** [npcBaseLoadout] with its own hair and skin, so a town does not look like one person in twelve coats. */
    fun npcLoadout(kind: RpgNpcKind): PaperDollLoadout {
        val base = npcBaseLoadout(kind)
        val (hair, skin) = when (kind) {
            RpgNpcKind.CAPTAIN -> natural(122, 82, 48) to natural(226, 176, 140)
            RpgNpcKind.PHARMACIST -> natural(196, 166, 96) to natural(240, 200, 168)
            RpgNpcKind.BLACKSMITH -> natural(74, 48, 34) to natural(206, 150, 112)
            RpgNpcKind.GEMWRIGHT -> natural(168, 170, 188) to natural(232, 190, 158)
            RpgNpcKind.WAREHOUSEMAN -> natural(110, 70, 44) to natural(214, 160, 120)
            RpgNpcKind.WAYMASTER -> natural(206, 206, 210) to natural(222, 172, 138)
            RpgNpcKind.GUILD_DIRECTOR -> natural(40, 34, 44) to natural(196, 140, 106)
            RpgNpcKind.ASHGATE_WARDEN -> natural(150, 62, 44) to natural(228, 180, 146)
            RpgNpcKind.SALTMERE_ENVOY -> natural(60, 78, 112) to natural(176, 124, 94)
            RpgNpcKind.CLASS_MASTER -> natural(228, 222, 206) to natural(238, 196, 162)
            RpgNpcKind.SKERRY_SCOUT -> natural(172, 120, 64) to natural(204, 150, 112)
            RpgNpcKind.TOWN_GUARD -> natural(96, 82, 70) to natural(222, 172, 136)
        }
        return base.copy(hairPalette = hair, theme = base.theme.copy(hairPalette = hair, skinPalette = skin))
    }

    internal fun npcBaseLoadout(kind: RpgNpcKind): PaperDollLoadout {
        val baseTheme = PaperDollTheme(
            name = kind.name.lowercase(),
            ancestry = BodyAncestry.HUMAN,
            style = PixelStyle.MORGANA,
            proportions = PaperDollProportions.RMXP_32X48
        )
        return when (kind) {
            RpgNpcKind.CAPTAIN -> PaperDollLoadout(
                job = PaperDollJob.KNIGHT,
                hairStyle = HairStyle.NOBLE_PARTED,
                headgear = HeadgearKind.STEEL_HELMET,
                weapon = WeaponKind.KNIGHT_SWORD,
                shield = ShieldKind.CRUSADER_CROSS_SHIELD,
                torsoStyle = TorsoStyle.SKYRENDER,
                legsStyle = LegsStyle.GREAVES,
                feetStyle = FeetStyle.SABATONS,
                includeCape = true,
                attachments = listOf(AttachmentKind.CAPE, AttachmentKind.KNIGHT_PAULDRONS),
                theme = baseTheme.copy(
                    outfitPalette = PalettePresets.LACQUER_RED,
                    accentPalette = beakRamp,
                    secondaryPalette = PalettePresets.DARK_IRON
                )
            )
            RpgNpcKind.PHARMACIST -> PaperDollLoadout(
                job = PaperDollJob.PRIEST,
                hairStyle = HairStyle.LONG_FLOWING,
                headgear = HeadgearKind.NONE,
                weapon = WeaponKind.NONE,
                shield = ShieldKind.SPELLBOOK,
                torsoStyle = TorsoStyle.TRAVELER,
                legsStyle = LegsStyle.ROBE_SKIRT,
                feetStyle = FeetStyle.SANDALS,
                includeCape = false,
                attachments = listOf(AttachmentKind.POTION_POUCH, AttachmentKind.SILK_SASH),
                theme = baseTheme.copy(
                    outfitPalette = PalettePresets.JADE_GREEN,
                    accentPalette = PalettePresets.CREAM_MARBLE,
                    secondaryPalette = PalettePresets.WARM_TIMBER
                )
            )
            RpgNpcKind.BLACKSMITH -> PaperDollLoadout(
                job = PaperDollJob.SMITH,
                hairStyle = HairStyle.SHORT_BOB,
                headgear = HeadgearKind.GOGGLES,
                weapon = WeaponKind.HEAVY_AXE,
                shield = ShieldKind.NONE,
                torsoStyle = TorsoStyle.BRIGANDINE,
                legsStyle = LegsStyle.TROUSERS,
                feetStyle = FeetStyle.BOOTS,
                includeCape = false,
                attachments = listOf(AttachmentKind.UTILITY_BELT, AttachmentKind.SPIKED_PAULDRONS),
                theme = baseTheme.copy(
                    outfitPalette = PalettePresets.WARM_TIMBER,
                    accentPalette = PalettePresets.DARK_IRON,
                    secondaryPalette = PalettePresets.DRAGON_BRONZE
                )
            )
            RpgNpcKind.GEMWRIGHT -> PaperDollLoadout(
                job = PaperDollJob.WIZARD,
                hairStyle = HairStyle.NOBLE_PARTED,
                headgear = HeadgearKind.NONE,
                weapon = WeaponKind.HOLY_ROD,
                shield = ShieldKind.NONE,
                torsoStyle = TorsoStyle.TRAVELER,
                legsStyle = LegsStyle.ROBE_SKIRT,
                feetStyle = FeetStyle.BOOTS,
                includeCape = false,
                attachments = listOf(AttachmentKind.GLASSES, AttachmentKind.AMULET, AttachmentKind.SILK_SASH),
                theme = baseTheme.copy(
                    outfitPalette = PalettePresets.ARCANE_VIOLET,
                    accentPalette = beakRamp,
                    secondaryPalette = boneRamp
                )
            )
            RpgNpcKind.WAREHOUSEMAN -> PaperDollLoadout(
                job = PaperDollJob.SMITH,
                hairStyle = HairStyle.SHORT_BOB,
                headgear = HeadgearKind.BANDANA,
                weapon = WeaponKind.NONE,
                shield = ShieldKind.NONE,
                torsoStyle = TorsoStyle.TRAVELER,
                legsStyle = LegsStyle.TROUSERS,
                feetStyle = FeetStyle.BOOTS,
                includeCape = false,
                attachments = listOf(AttachmentKind.BACKPACK, AttachmentKind.SATCHEL, AttachmentKind.UTILITY_BELT),
                theme = baseTheme.copy(
                    outfitPalette = PalettePresets.DUNE_SANDSTONE,
                    accentPalette = PalettePresets.DRAGON_BRONZE,
                    secondaryPalette = PalettePresets.WARM_TIMBER
                )
            )
            RpgNpcKind.WAYMASTER -> PaperDollLoadout(
                job = PaperDollJob.PRIEST,
                hairStyle = HairStyle.BRAIDED_CROWN,
                headgear = HeadgearKind.PRIEST_MITRE,
                weapon = WeaponKind.ARCANE_STAFF,
                shield = ShieldKind.NONE,
                torsoStyle = TorsoStyle.TRAVELER,
                legsStyle = LegsStyle.ROBE_SKIRT,
                feetStyle = FeetStyle.SANDALS,
                includeCape = true,
                attachments = listOf(AttachmentKind.SILK_GARMENT, AttachmentKind.HALO),
                theme = baseTheme.copy(
                    outfitPalette = boneRamp,
                    accentPalette = PalettePresets.CREAM_MARBLE,
                    secondaryPalette = PalettePresets.JADE_GREEN
                )
            )
            RpgNpcKind.GUILD_DIRECTOR -> PaperDollLoadout(
                job = PaperDollJob.PRINCE,
                hairStyle = HairStyle.NOBLE_PARTED,
                headgear = HeadgearKind.NONE,
                weapon = WeaponKind.KATANA,
                shield = ShieldKind.NONE,
                torsoStyle = TorsoStyle.BRIGANDINE,
                legsStyle = LegsStyle.TROUSERS,
                feetStyle = FeetStyle.BOOTS,
                includeCape = true,
                attachments = listOf(AttachmentKind.ROYAL_CROWN, AttachmentKind.CAPE, AttachmentKind.SILK_SASH),
                theme = baseTheme.copy(
                    outfitPalette = PalettePresets.ABYSSAL_OBSIDIAN,
                    accentPalette = beakRamp,
                    secondaryPalette = PalettePresets.LACQUER_RED
                )
            )
            RpgNpcKind.ASHGATE_WARDEN -> PaperDollLoadout(
                job = PaperDollJob.PALADIN,
                hairStyle = HairStyle.SPIKY_HERO,
                headgear = HeadgearKind.BANDANA,
                weapon = WeaponKind.HOLY_SPEAR,
                shield = ShieldKind.ROUND_BUCKLER,
                torsoStyle = TorsoStyle.BRIGANDINE,
                legsStyle = LegsStyle.GREAVES,
                feetStyle = FeetStyle.BOOTS,
                includeCape = true,
                attachments = listOf(AttachmentKind.CAPE, AttachmentKind.KNIGHT_PAULDRONS),
                theme = baseTheme.copy(
                    outfitPalette = PalettePresets.HIGHLAND_GRASS,
                    accentPalette = PalettePresets.DARK_IRON,
                    secondaryPalette = PalettePresets.WARM_TIMBER
                )
            )
            RpgNpcKind.SALTMERE_ENVOY -> PaperDollLoadout(
                job = PaperDollJob.SHRINE_MAIDEN,
                hairStyle = HairStyle.TWIN_TAILS,
                headgear = HeadgearKind.SHRINE_RIBBON,
                weapon = WeaponKind.NONE,
                shield = ShieldKind.NONE,
                torsoStyle = TorsoStyle.TRAVELER,
                legsStyle = LegsStyle.ROBE_SKIRT,
                feetStyle = FeetStyle.SANDALS,
                includeCape = false,
                attachments = listOf(AttachmentKind.ROSE_FAN, AttachmentKind.SILK_SASH),
                theme = baseTheme.copy(
                    outfitPalette = beakRamp,
                    accentPalette = beakRamp,
                    secondaryPalette = PalettePresets.CREAM_MARBLE
                )
            )
            RpgNpcKind.CLASS_MASTER -> PaperDollLoadout(
                job = PaperDollJob.HERO,
                hairStyle = HairStyle.SPIKY_HERO,
                headgear = HeadgearKind.SKYRENDER_HELM,
                weapon = WeaponKind.KNIGHT_SWORD,
                shield = ShieldKind.NONE,
                torsoStyle = TorsoStyle.SKYRENDER,
                legsStyle = LegsStyle.GREAVES,
                feetStyle = FeetStyle.SABATONS,
                includeCape = true,
                attachments = listOf(AttachmentKind.CAPE, AttachmentKind.RUNE_CIRCLE),
                theme = baseTheme.copy(
                    outfitPalette = beakRamp,
                    accentPalette = PalettePresets.LACQUER_RED,
                    secondaryPalette = PalettePresets.ABYSSAL_OBSIDIAN
                )
            )
            RpgNpcKind.SKERRY_SCOUT -> PaperDollLoadout(
                job = PaperDollJob.HUNTER,
                hairStyle = HairStyle.SHORT_BOB,
                headgear = HeadgearKind.FEATHER_CAP,
                weapon = WeaponKind.COMPOSITE_BOW,
                shield = ShieldKind.NONE,
                torsoStyle = TorsoStyle.TRAVELER,
                legsStyle = LegsStyle.TROUSERS,
                feetStyle = FeetStyle.BOOTS,
                includeCape = true,
                attachments = listOf(AttachmentKind.CAPE, AttachmentKind.QUIVER),
                theme = baseTheme.copy(
                    outfitPalette = PalettePresets.FOREST_JADE,
                    accentPalette = PalettePresets.WARM_TIMBER,
                    secondaryPalette = PalettePresets.DRAGON_BRONZE
                )
            )
            RpgNpcKind.TOWN_GUARD -> PaperDollLoadout(
                job = PaperDollJob.KNIGHT,
                hairStyle = HairStyle.SHORT_BOB,
                headgear = HeadgearKind.IRON_HELMET,
                weapon = WeaponKind.HOLY_SPEAR,
                shield = ShieldKind.TOWER_SHIELD,
                torsoStyle = TorsoStyle.BRIGANDINE,
                legsStyle = LegsStyle.GREAVES,
                feetStyle = FeetStyle.SABATONS,
                includeCape = false,
                attachments = listOf(AttachmentKind.KNIGHT_PAULDRONS),
                theme = baseTheme.copy(
                    outfitPalette = PalettePresets.DARK_IRON,
                    accentPalette = PalettePresets.CREAM_MARBLE,
                    secondaryPalette = PalettePresets.WARM_TIMBER
                )
            )
        }
    }

    /**
     * Generates a composited `4 cols x 36 rows` (`128x1728`) RMXP sprite sheet for [kind].
     */
    fun generateNpcSheet(
        kind: RpgNpcKind,
        actions: List<PaperDollAction> = PaperDollAction.EXTENDED,
        directions: List<Direction8> = listOf(Direction8.S, Direction8.W, Direction8.E, Direction8.N)
    ): Pair<TileImage, List<NamedTile>> {
        val loadout = npcLoadout(kind)
        val uni = dollGen.generateUniversalSheet(
            name = "npc_${kind.spriteId}",
            loadout = loadout,
            actions = actions,
            directions = directions,
            style = PixelStyle.MORGANA,
            includeShadow = true
        )
        val tiles = buildGridTiles("${kind.spriteId}", actions, directions, uni.compositeSheet)
        return uni.compositeSheet to tiles
    }

    /**
     * Generates a composited `4 cols x 36 rows` (`128x1728`) RMXP sprite sheet for [kind].
     */
    fun generateEnemySheet(
        kind: RpgEnemyKind,
        actions: List<PaperDollAction> = PaperDollAction.EXTENDED,
        directions: List<Direction8> = listOf(Direction8.S, Direction8.W, Direction8.E, Direction8.N)
    ): Pair<TileImage, List<NamedTile>> {
        val cols = actions.maxOf { it.defaultFrames }
        val rows = actions.size * directions.size
        val sheet = TileImage(cols * cellWidth, rows * cellHeight)
        val tiles = mutableListOf<NamedTile>()
        var r = 0
        for (action in actions) {
            for (dir in directions) {
                for (f in 0 until action.defaultFrames) {
                    val frame = generateEnemyFrame(kind, dir, action, f)
                    sheet.drawImage(frame, 0, 0, cellWidth, cellHeight, f * cellWidth, r * cellHeight)
                    tiles += NamedTile("${kind.spriteId}_${action.name.lowercase()}_${dir.name.lowercase()}_f$f", frame)
                }
                for (c in action.defaultFrames until cols) {
                    tiles += NamedTile("${kind.spriteId}_${action.name.lowercase()}_${dir.name.lowercase()}_empty_c$c", TileImage(cellWidth, cellHeight))
                }
                r++
            }
        }
        return sheet to tiles
    }

    /** One composited NPC frame (with its ground shadow) in the house style, for sheets laid out by the caller. */
    fun generateNpcFrame(
        kind: RpgNpcKind,
        direction: Direction8 = Direction8.S,
        action: PaperDollAction = PaperDollAction.IDLE,
        frameIndex: Int = 0
    ): TileImage = dollGen.generateCharacterFrame(
        npcLoadout(kind), direction, action, frameIndex, style = PixelStyle.MORGANA, includeShadow = true
    )

    fun generateEnemyFrame(
        kind: RpgEnemyKind,
        direction: Direction8 = Direction8.S,
        action: PaperDollAction = PaperDollAction.IDLE,
        frameIndex: Int = 0
    ): TileImage {
        val baseDir = direction.mirrorFrom ?: direction
        val mirrored = direction.mirrorFrom != null
        val pal = enemyPalette(kind)
        val raw = renderEnemy32x48(kind, baseDir, action, frameIndex, pal)
        val outlined = SpriteFinish.finish(raw)
        val oriented = if (mirrored) mirrorX(outlined) else outlined

        val final32x48 = TileImage(32, 48)
        val phase = frameIndex % action.defaultFrames.coerceAtLeast(1)
        val shadowRx = if (action == PaperDollAction.JUMP && phase == 1) 7.0f else if (kind.isBoss) 11.0f else 8.5f
        SpriteFinish.softShadow(final32x48, 16f, 45.5f, shadowRx + 1f, 2.8f)
        composite(final32x48, oriented)

        val scaled = if (cellWidth == 32 && cellHeight == 48) final32x48 else scaleNearest(final32x48, cellWidth, cellHeight)
        return PixelDither.applyStyle(scaled, PixelStyle.MORGANA, pal)
    }

    internal fun buildGridTiles(
        prefix: String,
        actions: List<PaperDollAction>,
        directions: List<Direction8>,
        sheet: TileImage
    ): List<NamedTile> {
        val cols = actions.maxOf { it.defaultFrames }
        val tiles = mutableListOf<NamedTile>()
        var r = 0
        for (action in actions) {
            for (dir in directions) {
                for (f in 0 until action.defaultFrames) {
                    val cell = sheet.crop(f * cellWidth, r * cellHeight, cellWidth, cellHeight)
                    tiles += NamedTile("${prefix}_${action.name.lowercase()}_${dir.name.lowercase()}_f$f", cell)
                }
                for (c in action.defaultFrames until cols) {
                    tiles += NamedTile("${prefix}_${action.name.lowercase()}_${dir.name.lowercase()}_empty_c$c", TileImage(cellWidth, cellHeight))
                }
                r++
            }
        }
        return tiles
    }

    /** A hue-shifted five-step ramp around a muted natural colour, the same construction as the meadow and tree ramps. */
    internal fun natural(r: Int, g: Int, b: Int): PaletteRamp =
        PaletteRamp.fromBaseColor(PaletteRamp.rgba(r, g, b), steps = 6, hueShift = 0.05f, valueSpread = 0.30f)

    internal val beakRamp = natural(214, 164, 62)
    internal val boneRamp = natural(214, 206, 188)

    internal fun enemyPalette(kind: RpgEnemyKind): PaletteRamp = when (kind) {
        RpgEnemyKind.PHEASANT -> natural(158, 106, 62)
        RpgEnemyKind.TURTLEDOVE -> natural(196, 196, 204)
        RpgEnemyKind.ROBIN -> natural(186, 96, 72)
        RpgEnemyKind.APPARITION -> natural(136, 126, 196)
        RpgEnemyKind.POLTERGEIST -> natural(210, 160, 66)
        RpgEnemyKind.WINGED_SNAKE -> natural(92, 156, 108)
        RpgEnemyKind.BANDIT -> natural(78, 70, 104)
        RpgEnemyKind.RATLING -> natural(124, 116, 120)
        RpgEnemyKind.FIRE_SPIRIT -> natural(204, 92, 56)
        RpgEnemyKind.MACAQUE -> natural(136, 94, 60)
        RpgEnemyKind.GIANT_APE -> natural(150, 142, 132)
        RpgEnemyKind.THUNDER_APE -> natural(196, 164, 74)
        RpgEnemyKind.ELF_APE -> natural(108, 156, 112)
        RpgEnemyKind.SAND_MONSTER -> natural(194, 166, 118)
        RpgEnemyKind.HILL_MONSTER -> natural(152, 106, 70)
        RpgEnemyKind.SCORPION -> natural(150, 54, 62)
        RpgEnemyKind.BLADE_GHOST -> natural(122, 142, 202)
        RpgEnemyKind.BIRDMAN -> natural(132, 160, 92)
        RpgEnemyKind.HAWKING -> natural(76, 150, 140)
        RpgEnemyKind.TERATO_DRAGON -> natural(188, 66, 52)
        RpgEnemyKind.SNOW_BANSHEE -> natural(204, 222, 238)
        RpgEnemyKind.SWORD_MASTER -> natural(62, 62, 88)
    }

}
