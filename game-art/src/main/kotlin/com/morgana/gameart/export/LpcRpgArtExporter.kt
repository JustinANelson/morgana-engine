package com.morgana.gameart.export

import com.morgana.gameart.sprite.RpgEnemyKind
import com.morgana.gameart.sprite.RpgNpcKind
import com.morgana.gameart.sprite.RpgSpriteGenerator
import com.morgana.tilegen.TileImage
import com.morgana.tilegen.export.PngEncoder
import com.morgana.tilegen.material.PalettePresets
import com.morgana.tilegen.material.PaletteRamp
import com.morgana.tilegen.material.PixelStyle
import com.morgana.tilegen.material.RmxpFinish
import com.morgana.tilegen.sprite.AttachmentKind
import com.morgana.tilegen.sprite.BodyAncestry
import com.morgana.tilegen.sprite.Direction8
import com.morgana.tilegen.sprite.FeetStyle
import com.morgana.tilegen.sprite.GloveStyle
import com.morgana.tilegen.sprite.HairStyle
import com.morgana.tilegen.sprite.HeadgearKind
import com.morgana.tilegen.sprite.LegsStyle
import com.morgana.tilegen.sprite.LpcMountRenderer
import com.morgana.tilegen.sprite.MountPalette
import com.morgana.tilegen.sprite.PaperDollAction
import com.morgana.tilegen.sprite.PaperDollJob
import com.morgana.tilegen.sprite.PaperDollLoadout
import com.morgana.tilegen.sprite.PaperDollProportions
import com.morgana.tilegen.sprite.PaperDollSlot
import com.morgana.tilegen.sprite.PaperDollTheme
import com.morgana.tilegen.sprite.PaperDollThemes
import com.morgana.tilegen.sprite.PaperDollSpriteGenerator
import com.morgana.tilegen.sprite.ShieldKind
import com.morgana.tilegen.sprite.TorsoStyle
import com.morgana.tilegen.sprite.WeaponKind
import java.nio.file.Files
import java.nio.file.Path

/**
 * Exports native 64x64 LPC-style player/NPC sprites, modular paper-doll gear layers,
 * and procedural RPG icons into a game's `<gameDir>/assets/` directory (`sprites/`, `paperdolls/`, `icons/`).
 */
object LpcRpgArtExporter {
    const val CELL_W = 64
    const val CELL_H = 64

    private data class State(val name: String, val action: PaperDollAction, val frames: Int)

    private val STATES = listOf(
        State("idle", PaperDollAction.IDLE, 2),
        State("walk", PaperDollAction.WALK, 4),
        State("attack", PaperDollAction.SLASH, 6),
        State("cast", PaperDollAction.CAST, 4),
        State("harvest", PaperDollAction.HARVEST, 4),
        State("jump", PaperDollAction.JUMP, 3),
        State("hurt", PaperDollAction.HURT, 2),
        State("pickup", PaperDollAction.PICKUP, 4),
        State("ride", PaperDollAction.RIDE, 4)
    )
    val COLUMNS: Int = STATES.sumOf { it.frames }
    private val DIRECTIONS = listOf(Direction8.S, Direction8.W, Direction8.E, Direction8.N)

    private val GEAR_LAYERS = setOf(
        PaperDollSlot.HEADGEAR,
        PaperDollSlot.MAIN_HAND,
        PaperDollSlot.OFF_HAND,
        PaperDollSlot.AURA_FRONT,
        PaperDollSlot.AURA_BACK,
        PaperDollSlot.SHADOW,
        PaperDollSlot.BACK_ATTACHMENT,
        PaperDollSlot.CAPE,
        PaperDollSlot.HANDS,
        PaperDollSlot.TORSO,
        PaperDollSlot.FEET
    )

    class Gear(
        val id: Int,
        val slot: PaperDollSlot,
        val shoot: Boolean = false,
        val extraSlot: PaperDollSlot? = null,
        val wear: (PaperDollLoadout) -> PaperDollLoadout
    )

    val GEAR: List<Gear> = listOf(
        Gear(1, PaperDollSlot.MAIN_HAND, shoot = true) { it.copy(weapon = WeaponKind.COMPOSITE_BOW) },
        Gear(2, PaperDollSlot.BACK_ATTACHMENT, shoot = true) { it.copy(attachments = listOf(AttachmentKind.QUIVER)) },
        Gear(3, PaperDollSlot.MAIN_HAND) { it.copy(weapon = WeaponKind.SINGLE_BLADE) },
        Gear(4, PaperDollSlot.MAIN_HAND) { it.copy(weapon = WeaponKind.KNIGHT_SWORD) },
        Gear(5, PaperDollSlot.MAIN_HAND) { it.copy(weapon = WeaponKind.ARCANE_STAFF) },
        Gear(6, PaperDollSlot.MAIN_HAND) { it.copy(weapon = WeaponKind.HOLY_ROD) },
        Gear(7, PaperDollSlot.OFF_HAND) { it.copy(shield = ShieldKind.ROUND_BUCKLER) },
        Gear(8, PaperDollSlot.OFF_HAND) { it.copy(shield = ShieldKind.CRUSADER_CROSS_SHIELD) },
        Gear(9, PaperDollSlot.OFF_HAND) { it.copy(shield = ShieldKind.OFFHAND_BLADE) },
        Gear(10, PaperDollSlot.OFF_HAND) { it.copy(shield = ShieldKind.SPELLBOOK) },
        Gear(11, PaperDollSlot.TORSO) { it.copy(torsoStyle = TorsoStyle.BRIGANDINE) },
        Gear(12, PaperDollSlot.TORSO, shoot = true) { it.copy(torsoStyle = TorsoStyle.TRAVELER) },
        Gear(13, PaperDollSlot.TORSO) { it.copy(torsoStyle = TorsoStyle.SKYRENDER) },
        Gear(14, PaperDollSlot.HEADGEAR) { it.copy(headgear = HeadgearKind.IRON_HELMET) },
        Gear(15, PaperDollSlot.HEADGEAR) { it.copy(headgear = HeadgearKind.FEATHER_CAP) },
        Gear(16, PaperDollSlot.HEADGEAR) { it.copy(headgear = HeadgearKind.WIZARD_HAT) },
        Gear(17, PaperDollSlot.HEADGEAR) { it.copy(headgear = HeadgearKind.PRIEST_MITRE) },
        Gear(18, PaperDollSlot.HANDS) { it.copy(gloves = GloveStyle.GAUNTLET) },
        Gear(19, PaperDollSlot.HANDS, shoot = true) { it.copy(gloves = GloveStyle.LEATHER) },
        Gear(20, PaperDollSlot.HANDS) { it.copy(gloves = GloveStyle.WRAPS) },
        Gear(21, PaperDollSlot.LEGS, extraSlot = PaperDollSlot.FEET) { it.copy(legsStyle = LegsStyle.GREAVES, feetStyle = FeetStyle.SABATONS) },
        Gear(22, PaperDollSlot.LEGS, extraSlot = PaperDollSlot.FEET) { it.copy(legsStyle = LegsStyle.TROUSERS, feetStyle = FeetStyle.BOOTS) },
        Gear(23, PaperDollSlot.LEGS, extraSlot = PaperDollSlot.FEET) { it.copy(legsStyle = LegsStyle.ROBE_SKIRT, feetStyle = FeetStyle.SANDALS) },
        Gear(24, PaperDollSlot.CAPE) { it.copy(includeCape = true) },
        Gear(26, PaperDollSlot.MAIN_HAND) { it.copy(weapon = WeaponKind.PICKAXE) },
        Gear(27, PaperDollSlot.MAIN_HAND) { it.copy(weapon = WeaponKind.HEAVY_AXE) },
        Gear(28, PaperDollSlot.MAIN_HAND) { it.copy(weapon = WeaponKind.KATANA) },
        Gear(29, PaperDollSlot.MAIN_HAND) { it.copy(weapon = WeaponKind.HOLY_SPEAR) },
        Gear(30, PaperDollSlot.OFF_HAND) { it.copy(shield = ShieldKind.TOWER_SHIELD) },
        Gear(31, PaperDollSlot.OFF_HAND) { it.copy(shield = ShieldKind.DAWNBRAND_SHIELD) },
        Gear(32, PaperDollSlot.HEADGEAR) { it.copy(headgear = HeadgearKind.STEEL_HELMET) },
        Gear(33, PaperDollSlot.HEADGEAR) { it.copy(headgear = HeadgearKind.SKYRENDER_HELM) }
    )

    enum class Part { SPRITES, PAPERDOLLS, ICONS, PROJECTILES, ANIMATIONS, APPEARANCE }

    /** Base bodies that worn paper-doll layers are drawn over; the finish leaves them alone. */
    val PLAYER_BODY_SPRITES = setOf(1, 11)

    /**
     * Draws [parts] into `[gameDir]/assets`. With [finish], icons and projectiles get [RmxpFinish.finishIcon] and the
     * NPC and monster sprites [RmxpFinish.finishSprite]; the player bodies (1, 11), paper dolls and appearance layers
     * are left as drawn, because they are neutral layers the engine tints and lays over one another.
     */
    fun exportAll(
        gameDir: Path,
        seed: Long = 1337L,
        parts: Set<Part> = Part.entries.toSet(),
        finish: Boolean = false
    ): List<Path> {
        val assetsDir = gameDir.resolve("assets")
        val written = mutableListOf<Path>()

        fun writePng(sub: String, id: Int, img: TileImage) {
            val dir = assetsDir.resolve(sub)
            Files.createDirectories(dir)
            val path = dir.resolve("$id.png")
            val finished = when {
                !finish -> img
                sub == "icons" || sub == "projectiles" -> RmxpFinish.finishIcon(img)
                sub == "sprites" && id !in PLAYER_BODY_SPRITES -> RmxpFinish.finishSprite(img)
                else -> img
            }
            PngEncoder.writeToFile(finished, path)
            written.add(path)
        }

        val doll = PaperDollSpriteGenerator(seed = seed, tileSize = CELL_W, tileHeight = CELL_H)

        // 1.png: Player base body (underclothes + skin + hair, no gear layers)
        val naturalSkin = PaletteRamp.fromBaseColor(
            PaletteRamp.rgba(226, 178, 144),
            steps = 6,
            hueShift = 0.05f,
            valueSpread = 0.28f
        )
        val darkHair = PaletteRamp.fromBaseColor(
            PaletteRamp.rgba(56, 46, 62),
            steps = 6,
            hueShift = 0.05f,
            valueSpread = 0.30f
        )
        val undercloth = PaletteRamp.fromBaseColor(PaletteRamp.rgba(164, 158, 148), steps = 6)
        val baseTheme = PaperDollTheme(
            name = "lpc_player_base",
            ancestry = BodyAncestry.HUMAN,
            skinPalette = naturalSkin,
            hairPalette = darkHair,
            outfitPalette = undercloth,
            accentPalette = PalettePresets.DARK_IRON,
            secondaryPalette = undercloth,
            style = PixelStyle.MORGANA,
            proportions = PaperDollProportions.LPC_64X64
        )
        val playerBase = PaperDollLoadout(
            job = PaperDollJob.HERO,
            hairStyle = HairStyle.NOBLE_PARTED,
            headgear = HeadgearKind.NONE,
            weapon = WeaponKind.NONE,
            shield = ShieldKind.NONE,
            torsoStyle = TorsoStyle.TRAVELER,
            legsStyle = LegsStyle.TROUSERS,
            feetStyle = FeetStyle.BAREFOOT,
            gloves = GloveStyle.NONE,
            includeCape = false,
            attachments = emptyList(),
            theme = baseTheme
        )
        if (Part.SPRITES in parts) {
            val playerSheet = sheet(shoot = false) { dir, action, f ->
                val (layers, _) = doll.generateLayeredFrame(playerBase, dir, action, f, PixelStyle.MORGANA)
                doll.compositeLayers(layers.filterKeys { it !in GEAR_LAYERS }, dir, action, includeShadow = false)
            }
            writePng("sprites", 1, playerSheet)

            // 11.png: Ranger player base body (uses SHOOT pose on attack frames to sync with bows)
            val rangerSheet = sheet(shoot = true) { dir, action, f ->
                val (layers, _) = doll.generateLayeredFrame(playerBase, dir, action, f, PixelStyle.MORGANA)
                doll.compositeLayers(layers.filterKeys { it !in GEAR_LAYERS }, dir, action, includeShadow = false)
            }
            writePng("sprites", 11, rangerSheet)
        }

        // 2.png..8.png: LPC 64x64 NPCs & humanoid enemies
        val npcSpecs: List<Pair<Int, PaperDollLoadout>> = listOf(
            // 2: Town Guide
            2 to playerBase.copy(
                job = PaperDollJob.SMITH,
                torsoStyle = TorsoStyle.TRAVELER,
                feetStyle = FeetStyle.BOOTS,
                includeCape = true,
                theme = baseTheme.copy(
                    outfitPalette = PaletteRamp.fromBaseColor(PaletteRamp.rgba(68, 108, 156), steps = 6),
                    accentPalette = PaletteRamp.fromBaseColor(PaletteRamp.rgba(196, 162, 82), steps = 6)
                )
            ),
            // 3: Apothecary
            3 to playerBase.copy(
                job = PaperDollJob.PRIEST,
                torsoStyle = TorsoStyle.SKYRENDER,
                headgear = HeadgearKind.FEATHER_CAP,
                feetStyle = FeetStyle.SANDALS,
                theme = baseTheme.copy(
                    outfitPalette = PaletteRamp.fromBaseColor(PaletteRamp.rgba(86, 134, 102), steps = 6),
                    accentPalette = PaletteRamp.fromBaseColor(PaletteRamp.rgba(164, 118, 184), steps = 6)
                )
            ),
            // 4: Blacksmith
            4 to playerBase.copy(
                job = PaperDollJob.SMITH,
                torsoStyle = TorsoStyle.BRIGANDINE,
                gloves = GloveStyle.GAUNTLET,
                feetStyle = FeetStyle.BOOTS,
                theme = baseTheme.copy(
                    outfitPalette = PaletteRamp.fromBaseColor(PaletteRamp.rgba(112, 82, 62), steps = 6),
                    accentPalette = PalettePresets.DARK_IRON
                )
            ),
            // 5: Carpenter & Tailor
            5 to playerBase.copy(
                job = PaperDollJob.HUNTER,
                torsoStyle = TorsoStyle.TRAVELER,
                feetStyle = FeetStyle.BOOTS,
                theme = baseTheme.copy(
                    outfitPalette = PaletteRamp.fromBaseColor(PaletteRamp.rgba(148, 112, 74), steps = 6),
                    accentPalette = PaletteRamp.fromBaseColor(PaletteRamp.rgba(182, 148, 92), steps = 6)
                )
            ),
            // 6: Bandit
            6 to playerBase.copy(
                job = PaperDollJob.ASSASSIN,
                torsoStyle = TorsoStyle.TRAVELER,
                headgear = HeadgearKind.BANDANA,
                weapon = WeaponKind.SINGLE_BLADE,
                feetStyle = FeetStyle.BOOTS,
                theme = baseTheme.copy(
                    outfitPalette = PaletteRamp.fromBaseColor(PaletteRamp.rgba(96, 72, 66), steps = 6),
                    accentPalette = PaletteRamp.fromBaseColor(PaletteRamp.rgba(156, 62, 58), steps = 6)
                )
            ),
            // 7: Corrupted Marauder
            7 to playerBase.copy(
                job = PaperDollJob.KNIGHT,
                torsoStyle = TorsoStyle.BRIGANDINE,
                headgear = HeadgearKind.IRON_HELMET,
                weapon = WeaponKind.KNIGHT_SWORD,
                shield = ShieldKind.ROUND_BUCKLER,
                feetStyle = FeetStyle.SABATONS,
                theme = baseTheme.copy(
                    outfitPalette = PaletteRamp.fromBaseColor(PaletteRamp.rgba(82, 76, 94), steps = 6),
                    accentPalette = PaletteRamp.fromBaseColor(PaletteRamp.rgba(148, 56, 78), steps = 6)
                )
            ),
            // 8: Brute
            8 to playerBase.copy(
                job = PaperDollJob.PALADIN,
                torsoStyle = TorsoStyle.BRIGANDINE,
                headgear = HeadgearKind.STEEL_HELMET,
                weapon = WeaponKind.KNIGHT_SWORD,
                gloves = GloveStyle.GAUNTLET,
                feetStyle = FeetStyle.SABATONS,
                theme = baseTheme.copy(
                    outfitPalette = PaletteRamp.fromBaseColor(PaletteRamp.rgba(124, 58, 52), steps = 6),
                    accentPalette = PalettePresets.DARK_IRON
                )
            ),
            // 17: Warden / Outpost Commander
            17 to playerBase.copy(
                job = PaperDollJob.PALADIN,
                torsoStyle = TorsoStyle.BRIGANDINE,
                headgear = HeadgearKind.STEEL_HELMET,
                weapon = WeaponKind.KNIGHT_SWORD,
                shield = ShieldKind.TOWER_SHIELD,
                feetStyle = FeetStyle.SABATONS,
                includeCape = true,
                theme = baseTheme.copy(
                    outfitPalette = PaletteRamp.fromBaseColor(PaletteRamp.rgba(58, 86, 128), steps = 6),
                    accentPalette = PaletteRamp.fromBaseColor(PaletteRamp.rgba(212, 174, 76), steps = 6)
                )
            ),
            // 18: Innkeeper / Hearthkeeper
            18 to playerBase.copy(
                job = PaperDollJob.PRIEST,
                torsoStyle = TorsoStyle.TRAVELER,
                feetStyle = FeetStyle.BOOTS,
                theme = baseTheme.copy(
                    outfitPalette = PaletteRamp.fromBaseColor(PaletteRamp.rgba(148, 68, 72), steps = 6),
                    accentPalette = PaletteRamp.fromBaseColor(PaletteRamp.rgba(226, 208, 176), steps = 6)
                )
            ),
            // 19: Shoal Corsair / Raider
            19 to playerBase.copy(
                job = PaperDollJob.ASSASSIN,
                torsoStyle = TorsoStyle.TRAVELER,
                headgear = HeadgearKind.BANDANA,
                weapon = WeaponKind.KATANA,
                feetStyle = FeetStyle.BOOTS,
                theme = baseTheme.copy(
                    outfitPalette = PaletteRamp.fromBaseColor(PaletteRamp.rgba(44, 92, 102), steps = 6),
                    accentPalette = PaletteRamp.fromBaseColor(PaletteRamp.rgba(174, 56, 56), steps = 6)
                )
            ),
            // 20: Dune Nomad / Ravager
            20 to playerBase.copy(
                job = PaperDollJob.HUNTER,
                torsoStyle = TorsoStyle.TRAVELER,
                headgear = HeadgearKind.GOGGLES,
                weapon = WeaponKind.SINGLE_BLADE,
                feetStyle = FeetStyle.BOOTS,
                includeCape = true,
                theme = baseTheme.copy(
                    outfitPalette = PaletteRamp.fromBaseColor(PaletteRamp.rgba(176, 134, 78), steps = 6),
                    accentPalette = PaletteRamp.fromBaseColor(PaletteRamp.rgba(216, 186, 124), steps = 6)
                )
            ),
            // 21: Ashen Cultist / Dread Sorcerer
            21 to playerBase.copy(
                job = PaperDollJob.WIZARD,
                torsoStyle = TorsoStyle.SKYRENDER,
                headgear = HeadgearKind.WIZARD_HAT,
                weapon = WeaponKind.ARCANE_STAFF,
                feetStyle = FeetStyle.SANDALS,
                theme = baseTheme.copy(
                    outfitPalette = PaletteRamp.fromBaseColor(PaletteRamp.rgba(52, 46, 56), steps = 6),
                    accentPalette = PaletteRamp.fromBaseColor(PaletteRamp.rgba(196, 68, 52), steps = 6)
                )
            ),
            // 22: Obsidian / Ironspine Knight
            22 to playerBase.copy(
                job = PaperDollJob.KNIGHT,
                torsoStyle = TorsoStyle.BRIGANDINE,
                headgear = HeadgearKind.SKYRENDER_HELM,
                weapon = WeaponKind.HEAVY_AXE,
                shield = ShieldKind.DAWNBRAND_SHIELD,
                gloves = GloveStyle.GAUNTLET,
                feetStyle = FeetStyle.SABATONS,
                theme = baseTheme.copy(
                    outfitPalette = PaletteRamp.fromBaseColor(PaletteRamp.rgba(48, 44, 66), steps = 6),
                    accentPalette = PaletteRamp.fromBaseColor(PaletteRamp.rgba(138, 112, 184), steps = 6)
                )
            )
        )
        if (Part.SPRITES in parts) {
            for ((id, loadout) in npcSpecs.map { (id, l) -> id to dressed(l) }) {
                val npcSheet = sheet(shoot = false) { dir, action, f ->
                    val (layers, _) = doll.generateLayeredFrame(loadout, dir, action, f, PixelStyle.MORGANA)
                    doll.compositeLayers(layers, dir, action, includeShadow = false)
                }
                writePng("sprites", id, npcSheet)
            }

            // 9.png (Forest Wolf) & 10.png (Training Dummy) at native 64x64
            writePng("sprites", 9, sheet(shoot = false) { dir, action, f ->
                drawWolfFrame(dir, action, f)
            })
            writePng("sprites", 10, sheet(shoot = false) { dir, action, f ->
                drawDummyFrame(dir, action, f)
            })
            // 23..26: Native 64x64 biome monsters
            writePng("sprites", 23, sheet(shoot = false) { dir, action, f ->
                drawScorpidFrame(dir, action, f)
            })
            writePng("sprites", 24, sheet(shoot = false) { dir, action, f ->
                drawWolfFrame(
                    dir, action, f,
                    fur = PaletteRamp.fromBaseColor(PaletteRamp.rgba(216, 228, 240), steps = 6),
                    belly = PaletteRamp.fromBaseColor(PaletteRamp.rgba(242, 248, 255), steps = 5),
                    eye = PaletteRamp.rgba(90, 224, 255, 255)
                )
            })
            writePng("sprites", 25, sheet(shoot = false) { dir, action, f ->
                drawGolemFrame(dir, action, f)
            })
            writePng("sprites", 26, sheet(shoot = false) { dir, action, f ->
                drawBehemothFrame(dir, action, f)
            })
        }

        // Icons, Projectiles, and Skill/Spell Animations
        if (Part.ICONS in parts) {
            RoguelikeIconArt.allIcons().forEach { (id, img) -> writePng("icons", id, img) }
            ProceduralRpgIconArt.generateAllItemIcons(gameDir).forEach { (id, img) -> writePng("icons", id, img) }
            ProceduralRpgIconArt.generateAllSkillIcons().forEach { (id, img) -> writePng("icons", id, img) }
            writePng("icons", 340, ProceduralRpgIconArt.horseMountIcon())
        }
        if (Part.PROJECTILES in parts) {
            RoguelikeIconArt.allProjectiles().forEach { (id, img) -> writePng("projectiles", id, img) }
            writePng("projectiles", 5, ProceduralRpgIconArt.emberArrowProjectile())
        }
        if (Part.ANIMATIONS in parts) {
            VfxArt.all().forEach { (id, img) -> writePng("animations", id, img) }
        }

        // Paperdoll gear layers (neutral white/greyscale so paperdollTintHex tints cleanly)
        if (Part.PAPERDOLLS in parts) {
            val neutralBase = neutralLoadout()
            for (gear in GEAR) {
                val loadout = gear.wear(neutralBase)
                val img = sheet(gear.shoot) { dir, action, f ->
                    val (layers, _) = doll.generateLayeredFrame(loadout, dir, action, f, PixelStyle.MORGANA)
                    val primary = layers[gear.slot] ?: TileImage(CELL_W, CELL_H)
                    val extra = gear.extraSlot?.let { layers[it] }
                    if (extra == null) {
                        primary
                    } else {
                        doll.compositeLayers(
                            mapOf(gear.slot to primary, gear.extraSlot to extra),
                            dir,
                            action,
                            includeShadow = false
                        )
                    }
                }
                writePng("paperdolls", gear.id, img)
            }

            // Mount paperdoll sheets (drawn underneath the seated rider)
            writePng("paperdolls", 25, sheet(shoot = false) { dir, action, f ->
                LpcMountRenderer.renderHorseFrame(MountPalette.BAY_HORSE, dir, f, action)
            })
            writePng("paperdolls", 34, sheet(shoot = false) { dir, action, f ->
                LpcMountRenderer.renderHorseFrame(MountPalette.WARHORSE, dir, f, action)
            })
            writePng("paperdolls", 35, sheet(shoot = false) { dir, action, f ->
                LpcMountRenderer.renderHorseFrame(MountPalette.FROST_STEED, dir, f, action)
            })
        }

        // Modular neutral-tinted character creation & in-game styling layers (body, hair, basic shirts, basic pants)
        if (Part.APPEARANCE in parts) {
            val neutralRamp = PaletteRamp.fromBaseColor(PaletteRamp.rgba(225, 225, 225), steps = 6)
            val neutralSkin = PaletteRamp.fromBaseColor(PaletteRamp.rgba(232, 232, 232), steps = 6)
            val neutralTheme = PaperDollThemes.NEUTRAL_THEME.copy(
                skinPalette = neutralSkin,
                hairPalette = neutralRamp,
                outfitPalette = neutralRamp,
                accentPalette = neutralRamp,
                style = PixelStyle.MORGANA,
                proportions = PaperDollProportions.LPC_64X64
            )
            val baseNeutral = neutralLoadout().copy(theme = neutralTheme)

            // 70.png: Hairless, unclothed base body (BODY + EYES only) for skin-tone tinting
            writePng("paperdolls", 70, sheet(shoot = false) { dir, action, f ->
                val (layers, _) = doll.generateLayeredFrame(baseNeutral, dir, action, f, PixelStyle.MORGANA)
                val bodyOnly = buildMap {
                    layers[com.morgana.tilegen.sprite.PaperDollSlot.BODY]?.let { put(com.morgana.tilegen.sprite.PaperDollSlot.BODY, it) }
                    layers[com.morgana.tilegen.sprite.PaperDollSlot.EYES]?.let { put(com.morgana.tilegen.sprite.PaperDollSlot.EYES, it) }
                }
                doll.compositeLayers(bodyOnly, dir, action, includeShadow = false)
            })

            // 40..45.png: Hairstyles (HAIR_BACK + HAIR_FRONT only)
            val hairStyles = listOf(
                40 to HairStyle.SPIKY_HERO,
                41 to HairStyle.NOBLE_PARTED,
                42 to HairStyle.LONG_FLOWING,
                43 to HairStyle.TWIN_TAILS,
                44 to HairStyle.SHORT_BOB,
                45 to HairStyle.BRAIDED_CROWN
            )
            for ((id, style) in hairStyles) {
                val loadout = baseNeutral.copy(hairStyle = style)
                writePng("paperdolls", id, sheet(shoot = false) { dir, action, f ->
                    val (layers, _) = doll.generateLayeredFrame(loadout, dir, action, f, PixelStyle.MORGANA)
                    val hairOnly = buildMap {
                        layers[com.morgana.tilegen.sprite.PaperDollSlot.HAIR_BACK]?.let { put(com.morgana.tilegen.sprite.PaperDollSlot.HAIR_BACK, it) }
                        layers[com.morgana.tilegen.sprite.PaperDollSlot.HAIR_FRONT]?.let { put(com.morgana.tilegen.sprite.PaperDollSlot.HAIR_FRONT, it) }
                    }
                    doll.compositeLayers(hairOnly, dir, action, includeShadow = false)
                })
            }

            // 50..52.png: Basic shirts/tunics (TORSO only)
            val shirtStyles = listOf(
                50 to TorsoStyle.TRAVELER,
                51 to TorsoStyle.BRIGANDINE,
                52 to TorsoStyle.SKYRENDER
            )
            for ((id, torso) in shirtStyles) {
                val loadout = baseNeutral.copy(torsoStyle = torso)
                writePng("paperdolls", id, sheet(shoot = false) { dir, action, f ->
                    val (layers, _) = doll.generateLayeredFrame(loadout, dir, action, f, PixelStyle.MORGANA)
                    layers[com.morgana.tilegen.sprite.PaperDollSlot.TORSO] ?: TileImage(CELL_W, CELL_H)
                })
            }

            // 60..62.png: Basic pants + footwear (LEGS + FEET only)
            val pantsStyles = listOf(
                Triple(60, LegsStyle.TROUSERS, FeetStyle.BOOTS),
                Triple(61, LegsStyle.SHORTS, FeetStyle.SANDALS),
                Triple(62, LegsStyle.ROBE_SKIRT, FeetStyle.SANDALS)
            )
            for ((id, legs, feet) in pantsStyles) {
                val loadout = baseNeutral.copy(legsStyle = legs, feetStyle = feet)
                writePng("paperdolls", id, sheet(shoot = false) { dir, action, f ->
                    val (layers, _) = doll.generateLayeredFrame(loadout, dir, action, f, PixelStyle.MORGANA)
                    val legsOnly = buildMap {
                        layers[com.morgana.tilegen.sprite.PaperDollSlot.LEGS]?.let { put(com.morgana.tilegen.sprite.PaperDollSlot.LEGS, it) }
                        layers[com.morgana.tilegen.sprite.PaperDollSlot.FEET]?.let { put(com.morgana.tilegen.sprite.PaperDollSlot.FEET, it) }
                    }
                    doll.compositeLayers(legsOnly, dir, action, includeShadow = false)
                })
            }
        }

        return written
    }

    /**
     * A loadout that actually wears its theme's colours. `PaperDollLoadout` keeps its own outfit, accent and hair palettes,
     * which [PaperDollLoadout.effectiveTheme] lays over the theme; `copy(theme = ...)` keeps the old ones, so every NPC
     * derived from the player base came out in the base's grey undercloth. This takes them from the theme, and gives the
     * NPC trousers in a dark, muted step of its outfit colour instead of the shared grey.
     */
    internal fun dressed(loadout: PaperDollLoadout): PaperDollLoadout {
        val theme = loadout.theme
        val mid = theme.outfitPalette.mid
        val r = (mid ushr 24) and 0xFF
        val g = (mid ushr 16) and 0xFF
        val b = (mid ushr 8) and 0xFF
        val grey = (r + g + b) / 3
        fun trouser(c: Int) = ((c * 0.6f + grey * 0.4f) * 0.62f).toInt().coerceIn(0, 255)
        val trousers = PaletteRamp.fromBaseColor(PaletteRamp.rgba(trouser(r), trouser(g), trouser(b)), steps = 6)
        return loadout.copy(
            outfitPalette = theme.outfitPalette,
            accentPalette = theme.accentPalette,
            hairPalette = theme.hairPalette,
            theme = theme.copy(secondaryPalette = trousers)
        )
    }

    private fun neutralLoadout(): PaperDollLoadout = PaperDollLoadout(
        job = PaperDollJob.HERO,
        hairStyle = HairStyle.NOBLE_PARTED,
        headgear = HeadgearKind.NONE,
        weapon = WeaponKind.NONE,
        shield = ShieldKind.NONE,
        torsoStyle = TorsoStyle.TRAVELER,
        legsStyle = LegsStyle.TROUSERS,
        feetStyle = FeetStyle.BOOTS,
        gloves = GloveStyle.NONE,
        includeCape = false,
        attachments = emptyList(),
        theme = PaperDollThemes.NEUTRAL_THEME.copy(
            style = PixelStyle.MORGANA,
            proportions = PaperDollProportions.LPC_64X64
        )
    )

    private inline fun sheet(
        shoot: Boolean,
        renderCell: (Direction8, PaperDollAction, Int) -> TileImage
    ): TileImage {
        val out = TileImage(COLUMNS * CELL_W, DIRECTIONS.size * CELL_H)
        for ((row, dir) in DIRECTIONS.withIndex()) {
            var col = 0
            for (state in STATES) {
                val action = if (shoot && state.action == PaperDollAction.SLASH) PaperDollAction.SHOOT else state.action
                for (f in 0 until state.frames) {
                    val cell = renderCell(dir, action, f)
                    out.drawImage(cell, 0, 0, CELL_W, CELL_H, col * CELL_W, row * CELL_H)
                    col++
                }
            }
        }
        return out
    }

    // -------------------------------------------------------------------------
    // Native 64x64 Forest Wolf & Training Dummy
    // -------------------------------------------------------------------------

    private fun drawWolfFrame(
        dir: Direction8,
        action: PaperDollAction,
        frame: Int,
        fur: PaletteRamp = PaletteRamp.fromBaseColor(PaletteRamp.rgba(116, 118, 128), steps = 6),
        belly: PaletteRamp = PaletteRamp.fromBaseColor(PaletteRamp.rgba(182, 184, 192), steps = 5),
        eye: Int = PaletteRamp.rgba(235, 192, 62, 255)
    ): TileImage {
        val raw = TileImage(CELL_W, CELL_H)
        val outline = PaletteRamp.rgba(28, 28, 36, 255)
        val nose = PaletteRamp.rgba(32, 30, 38, 255)

        val lunge = if (action == PaperDollAction.SLASH && frame in 1..2) -4 else 0
        val bob = if (action == PaperDollAction.WALK && frame % 2 == 1) -1 else if (action == PaperDollAction.IDLE && frame % 2 == 1) 1 else 0
        val stride = if (action == PaperDollAction.WALK) when (frame % 4) { 0 -> 3; 2 -> -3; else -> 0 } else 0

        fun box(x: Int, y: Int, w: Int, h: Int, ramp: PaletteRamp, bias: Float = 0f) {
            for (ry in 0 until h) for (rx in 0 until w) {
                val t = (0.85f - (rx / w.coerceAtLeast(1).toFloat()) * 0.35f - (ry / h.coerceAtLeast(1).toFloat()) * 0.4f - bias).coerceIn(0.1f, 0.95f)
                raw.setPixel(x + rx, y + ry, ramp.sample(t))
            }
        }

        when (dir) {
            Direction8.S -> {
                val cy = 40 + bob
                // Back legs
                box(24, cy + 8, 4, 10, fur, 0.25f)
                box(36, cy + 8, 4, 10, fur, 0.25f)
                // Body
                box(25, cy, 14, 11, fur)
                box(28, cy + 6, 8, 5, belly)
                // Front legs
                box(26, cy + 9 - (if (stride > 0) 2 else 0), 3, 10, fur)
                box(35, cy + 9 - (if (stride < 0) 2 else 0), 3, 10, fur)
                // Head & ears
                box(26, cy - 8, 12, 10, fur)
                box(26, cy - 12, 3, 4, fur)
                box(35, cy - 12, 3, 4, fur)
                // Snout & eyes
                box(29, cy - 2, 6, 4, belly)
                raw.setPixel(31, cy, nose); raw.setPixel(32, cy, nose)
                raw.setPixel(28, cy - 4, eye); raw.setPixel(35, cy - 4, eye)
            }
            Direction8.N -> {
                val cy = 40 + bob
                box(25, cy, 14, 12, fur, 0.1f)
                box(26, cy + 10, 3, 9, fur)
                box(35, cy + 10, 3, 9, fur)
                box(26, cy - 8, 12, 10, fur, 0.1f)
                box(26, cy - 12, 3, 4, fur)
                box(35, cy - 12, 3, 4, fur)
                // Tail
                box(30, cy + 6, 4, 9, fur, 0.2f)
            }
            else -> {
                // Side view facing W (mirror for E)
                val cx = 32 + lunge
                val cy = 42 + bob
                // Far legs
                box(cx - 8 - stride, cy + 7, 3, 10, fur, 0.25f)
                box(cx + 6 + stride, cy + 7, 3, 10, fur, 0.25f)
                // Torso + chest ruff
                box(cx - 10, cy, 20, 9, fur)
                box(cx - 9, cy + 5, 16, 4, belly)
                // Tail
                box(cx + 9, cy - 2, 7, 4, fur, 0.1f)
                // Near legs
                box(cx - 9 + stride, cy + 7, 3, 11, fur)
                box(cx + 5 - stride, cy + 7, 3, 11, fur)
                // Head, ears, snout
                box(cx - 16, cy - 7, 10, 9, fur)
                box(cx - 10, cy - 11, 3, 4, fur)
                box(cx - 21, cy - 3, 6, 4, fur)
                raw.setPixel(cx - 21, cy - 3, nose)
                raw.setPixel(cx - 14, cy - 4, eye)
            }
        }

        val shaped = if (dir == Direction8.E) mirrorHorizontal(raw) else raw
        return outline64(shaped, outline)
    }

    private fun drawDummyFrame(dir: Direction8, action: PaperDollAction, frame: Int): TileImage {
        val raw = TileImage(CELL_W, CELL_H)
        val wood = PaletteRamp.fromBaseColor(PaletteRamp.rgba(134, 94, 58), steps = 5)
        val straw = PaletteRamp.fromBaseColor(PaletteRamp.rgba(212, 182, 104), steps = 5)
        val target = PaletteRamp.fromBaseColor(PaletteRamp.rgba(196, 68, 58), steps = 4)
        val outline = PaletteRamp.rgba(34, 24, 18, 255)

        val wobble = if (action == PaperDollAction.HURT) (if (frame % 2 == 0) -2 else 2) else 0
        val cx = 32 + wobble

        fun box(x: Int, y: Int, w: Int, h: Int, ramp: PaletteRamp) {
            for (ry in 0 until h) for (rx in 0 until w) {
                val t = (0.85f - (rx / w.coerceAtLeast(1).toFloat()) * 0.35f - (ry / h.coerceAtLeast(1).toFloat()) * 0.4f).coerceIn(0.12f, 0.95f)
                raw.setPixel(x + rx, y + ry, ramp.sample(t))
            }
        }

        // Wooden base & post
        box(26, 56, 12, 4, wood)
        box(30, 38, 4, 20, wood)
        // Crossbar arms
        box(cx - 11, 31, 22, 3, wood)
        // Straw torso
        box(cx - 6, 28, 12, 14, straw)
        // Painted target on front/side
        if (dir != Direction8.N) {
            box(cx - 3, 32, 6, 6, target)
            raw.setPixel(cx - 1, 34, straw.highlight); raw.setPixel(cx, 34, straw.highlight)
            raw.setPixel(cx - 1, 35, straw.highlight); raw.setPixel(cx, 35, straw.highlight)
        }
        // Straw head
        box(cx - 5, 16, 10, 11, straw)
        box(cx - 2, 26, 4, 3, wood)

        return outline64(raw, outline)
    }

    private fun drawScorpidFrame(dir: Direction8, action: PaperDollAction, frame: Int): TileImage {
        val raw = TileImage(CELL_W, CELL_H)
        val shell = PaletteRamp.fromBaseColor(PaletteRamp.rgba(168, 74, 48), steps = 6)
        val belly = PaletteRamp.fromBaseColor(PaletteRamp.rgba(216, 146, 86), steps = 5)
        val sting = PaletteRamp.fromBaseColor(PaletteRamp.rgba(224, 196, 82), steps = 4)
        val outline = PaletteRamp.rgba(32, 18, 16, 255)
        val eye = PaletteRamp.rgba(255, 224, 88, 255)

        val lunge = if (action == PaperDollAction.SLASH && frame in 1..2) -4 else 0
        val bob = if (action == PaperDollAction.WALK && frame % 2 == 1) -1 else 0
        val stride = if (action == PaperDollAction.WALK) when (frame % 4) { 0 -> 2; 2 -> -2; else -> 0 } else 0

        fun box(x: Int, y: Int, w: Int, h: Int, ramp: PaletteRamp, bias: Float = 0f) {
            for (ry in 0 until h) for (rx in 0 until w) {
                val t = (0.85f - (rx / w.coerceAtLeast(1).toFloat()) * 0.35f - (ry / h.coerceAtLeast(1).toFloat()) * 0.4f - bias).coerceIn(0.1f, 0.95f)
                raw.setPixel(x + rx, y + ry, ramp.sample(t))
            }
        }

        when (dir) {
            Direction8.S -> {
                val cy = 42 + bob
                // Legs
                for (i in 0..2) {
                    box(20 - i, cy + 2 + i * 3 + (if ((i + stride) % 2 == 0) 0 else -1), 4, 3, shell, 0.2f)
                    box(40 + i, cy + 2 + i * 3 + (if ((i - stride) % 2 == 0) 0 else -1), 4, 3, shell, 0.2f)
                }
                // Tail curving up behind
                box(29, cy - 10, 6, 12, shell, 0.1f)
                box(30, cy - 15, 5, 6, belly)
                box(31, cy - 18, 3, 4, sting)
                // Carapace
                box(24, cy, 16, 12, shell)
                box(26, cy + 3, 12, 6, belly)
                // Pincers
                box(16, cy + 4 - lunge / 2, 7, 6, shell)
                box(41, cy + 4 - lunge / 2, 7, 6, shell)
                box(17, cy + 9 - lunge / 2, 4, 4, belly)
                box(43, cy + 9 - lunge / 2, 4, 4, belly)
                raw.setPixel(28, cy + 8, eye); raw.setPixel(35, cy + 8, eye)
            }
            Direction8.N -> {
                val cy = 42 + bob
                for (i in 0..2) {
                    box(20 - i, cy + 2 + i * 3, 4, 3, shell, 0.2f)
                    box(40 + i, cy + 2 + i * 3, 4, 3, shell, 0.2f)
                }
                box(24, cy, 16, 12, shell, 0.1f)
                box(28, cy - 12, 8, 14, shell)
                box(30, cy - 16, 4, 5, sting)
                box(17, cy + 1, 6, 5, shell, 0.15f)
                box(41, cy + 1, 6, 5, shell, 0.15f)
            }
            else -> {
                val cx = 32 + lunge
                val cy = 43 + bob
                // Far & near legs
                box(cx - 8 - stride, cy + 7, 3, 6, shell, 0.25f)
                box(cx - 1 + stride, cy + 7, 3, 6, shell, 0.25f)
                box(cx + 6 - stride, cy + 7, 3, 6, shell, 0.25f)
                // Segmented body
                box(cx - 10, cy, 20, 9, shell)
                box(cx - 8, cy + 3, 14, 5, belly)
                // Curved stinger tail
                box(cx + 7, cy - 8, 5, 10, shell)
                box(cx + 3, cy - 13, 6, 5, belly)
                box(cx - 1, cy - 14, 4, 4, sting)
                // Forward pincer
                box(cx - 18, cy + 1, 8, 6, shell)
                box(cx - 21, cy + 3, 4, 4, belly)
                raw.setPixel(cx - 9, cy + 3, eye)
            }
        }

        val shaped = if (dir == Direction8.E) mirrorHorizontal(raw) else raw
        return outline64(shaped, outline)
    }

    private fun drawGolemFrame(dir: Direction8, action: PaperDollAction, frame: Int): TileImage {
        val raw = TileImage(CELL_W, CELL_H)
        val rock = PaletteRamp.fromBaseColor(PaletteRamp.rgba(88, 84, 92), steps = 6)
        val slate = PaletteRamp.fromBaseColor(PaletteRamp.rgba(128, 122, 134), steps = 5)
        val ember = PaletteRamp.fromBaseColor(PaletteRamp.rgba(246, 128, 42), steps = 4)
        val outline = PaletteRamp.rgba(24, 20, 26, 255)
        val glow = PaletteRamp.rgba(255, 198, 72, 255)

        val punch = if (action == PaperDollAction.SLASH && frame in 1..2) -4 else 0
        val bob = if (action == PaperDollAction.WALK && frame % 2 == 1) -1 else 0
        val stride = if (action == PaperDollAction.WALK) when (frame % 4) { 0 -> 2; 2 -> -2; else -> 0 } else 0

        fun box(x: Int, y: Int, w: Int, h: Int, ramp: PaletteRamp, bias: Float = 0f) {
            for (ry in 0 until h) for (rx in 0 until w) {
                val t = (0.85f - (rx / w.coerceAtLeast(1).toFloat()) * 0.35f - (ry / h.coerceAtLeast(1).toFloat()) * 0.4f - bias).coerceIn(0.1f, 0.95f)
                raw.setPixel(x + rx, y + ry, ramp.sample(t))
            }
        }

        when (dir) {
            Direction8.S, Direction8.N -> {
                val cy = 22 + bob
                // Heavy legs
                box(22, cy + 24 + (if (stride > 0) -1 else 0), 7, 12, rock, 0.15f)
                box(35, cy + 24 + (if (stride < 0) -1 else 0), 7, 12, rock, 0.15f)
                // Broad torso & shoulders
                box(18, cy + 6, 28, 19, rock)
                box(14, cy + 4, 10, 10, slate)
                box(40, cy + 4, 10, 10, slate)
                // Arms & fists
                box(12, cy + 13 + punch, 7, 15, rock)
                box(45, cy + 13 + punch, 7, 15, rock)
                // Head
                box(25, cy - 2, 14, 10, slate)
                if (dir == Direction8.S) {
                    box(28, cy + 12, 8, 7, ember)
                    raw.setPixel(28, cy + 3, glow); raw.setPixel(29, cy + 3, glow)
                    raw.setPixel(34, cy + 3, glow); raw.setPixel(35, cy + 3, glow)
                }
            }
            else -> {
                val cx = 32 + punch
                val cy = 22 + bob
                box(cx - 5 - stride, cy + 24, 7, 12, rock, 0.2f)
                box(cx - 2 + stride, cy + 24, 7, 12, rock)
                box(cx - 10, cy + 5, 20, 20, rock)
                box(cx - 8, cy - 2, 13, 10, slate)
                box(cx - 14, cy + 10 + punch, 8, 16, slate)
                box(cx - 11, cy + 12, 4, 6, ember)
                raw.setPixel(cx - 6, cy + 3, glow); raw.setPixel(cx - 5, cy + 3, glow)
            }
        }

        val shaped = if (dir == Direction8.E) mirrorHorizontal(raw) else raw
        return outline64(shaped, outline)
    }

    private fun drawBehemothFrame(dir: Direction8, action: PaperDollAction, frame: Int): TileImage {
        val raw = TileImage(CELL_W, CELL_H)
        val frost = PaletteRamp.fromBaseColor(PaletteRamp.rgba(128, 178, 214), steps = 6)
        val ice = PaletteRamp.fromBaseColor(PaletteRamp.rgba(198, 234, 250), steps = 5)
        val core = PaletteRamp.fromBaseColor(PaletteRamp.rgba(72, 212, 246), steps = 4)
        val outline = PaletteRamp.rgba(22, 34, 52, 255)
        val eye = PaletteRamp.rgba(164, 248, 255, 255)

        val slam = if (action == PaperDollAction.SLASH && frame in 1..2) -4 else 0
        val bob = if (action == PaperDollAction.WALK && frame % 2 == 1) -1 else 0
        val stride = if (action == PaperDollAction.WALK) when (frame % 4) { 0 -> 2; 2 -> -2; else -> 0 } else 0

        fun box(x: Int, y: Int, w: Int, h: Int, ramp: PaletteRamp, bias: Float = 0f) {
            for (ry in 0 until h) for (rx in 0 until w) {
                val t = (0.85f - (rx / w.coerceAtLeast(1).toFloat()) * 0.35f - (ry / h.coerceAtLeast(1).toFloat()) * 0.4f - bias).coerceIn(0.1f, 0.95f)
                raw.setPixel(x + rx, y + ry, ramp.sample(t))
            }
        }

        when (dir) {
            Direction8.S, Direction8.N -> {
                val cy = 18 + bob
                // Legs
                box(21, cy + 28 + (if (stride > 0) -1 else 0), 8, 12, frost, 0.15f)
                box(35, cy + 28 + (if (stride < 0) -1 else 0), 8, 12, frost, 0.15f)
                // Massive chest & ice crystal shoulders
                box(16, cy + 8, 32, 21, frost)
                box(12, cy + 3, 10, 12, ice)
                box(42, cy + 3, 10, 12, ice)
                box(15, cy - 2, 5, 6, ice)
                box(44, cy - 2, 5, 6, ice)
                // Heavy arms
                box(10, cy + 14 + slam, 8, 17, frost)
                box(46, cy + 14 + slam, 8, 17, frost)
                // Head & horns
                box(24, cy, 16, 10, ice)
                if (dir == Direction8.S) {
                    box(27, cy + 14, 10, 8, core)
                    raw.setPixel(27, cy + 4, eye); raw.setPixel(28, cy + 4, eye)
                    raw.setPixel(35, cy + 4, eye); raw.setPixel(36, cy + 4, eye)
                }
            }
            else -> {
                val cx = 32 + slam
                val cy = 18 + bob
                box(cx - 6 - stride, cy + 28, 8, 12, frost, 0.2f)
                box(cx - 2 + stride, cy + 28, 8, 12, frost)
                box(cx - 11, cy + 7, 22, 22, frost)
                box(cx + 4, cy + 1, 7, 10, ice)
                box(cx - 9, cy, 14, 10, ice)
                box(cx - 15, cy + 12 + slam, 8, 18, ice)
                box(cx - 12, cy + 14, 4, 7, core)
                raw.setPixel(cx - 7, cy + 4, eye); raw.setPixel(cx - 6, cy + 4, eye)
            }
        }

        val shaped = if (dir == Direction8.E) mirrorHorizontal(raw) else raw
        return outline64(shaped, outline)
    }

    private fun mirrorHorizontal(src: TileImage): TileImage {
        val out = TileImage(CELL_W, CELL_H)
        for (y in 0 until CELL_H) for (x in 0 until CELL_W) {
            out.setPixel(CELL_W - 1 - x, y, src.getPixel(x, y))
        }
        return out
    }

    private fun outline64(src: TileImage, outlineRgba: Int): TileImage {
        val dst = TileImage(CELL_W, CELL_H)
        for (y in 0 until CELL_H) for (x in 0 until CELL_W) {
            val c = src.getPixel(x, y)
            if ((c and 0xFF) != 0) {
                dst.setPixel(x, y, c)
            } else {
                val hasNeighbor =
                    ((src.getPixel(x - 1, y) and 0xFF) != 0) ||
                        ((src.getPixel(x + 1, y) and 0xFF) != 0) ||
                        ((src.getPixel(x, y - 1) and 0xFF) != 0) ||
                        ((src.getPixel(x, y + 1) and 0xFF) != 0)
                if (hasNeighbor) dst.setPixel(x, y, outlineRgba)
            }
        }
        return dst
    }
}
