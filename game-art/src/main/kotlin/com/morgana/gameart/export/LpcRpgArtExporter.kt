package com.morgana.gameart.export

import com.morgana.gameart.sprite.RpgEnemyKind
import com.morgana.gameart.sprite.RpgNpcKind
import com.morgana.gameart.sprite.RpgSpriteGenerator
import com.morgana.artgen.TileImage
import com.morgana.artgen.export.PngEncoder
import com.morgana.artgen.material.PalettePresets
import com.morgana.artgen.material.PaletteRamp
import com.morgana.artgen.material.PixelStyle
import com.morgana.artgen.material.RmxpFinish
import com.morgana.artgen.sprite.AttachmentKind
import com.morgana.artgen.sprite.BodyAncestry
import com.morgana.artgen.sprite.Direction8
import com.morgana.artgen.sprite.FeetStyle
import com.morgana.artgen.sprite.GloveStyle
import com.morgana.artgen.sprite.HairStyle
import com.morgana.artgen.sprite.HeadgearKind
import com.morgana.artgen.sprite.LegsStyle
import com.morgana.artgen.sprite.LpcMountRenderer
import com.morgana.artgen.sprite.MountPalette
import com.morgana.artgen.sprite.PaperDollAction
import com.morgana.artgen.sprite.PaperDollJob
import com.morgana.artgen.sprite.PaperDollLoadout
import com.morgana.artgen.sprite.PaperDollProportions
import com.morgana.artgen.sprite.PaperDollSlot
import com.morgana.artgen.sprite.PaperDollTheme
import com.morgana.artgen.sprite.PaperDollThemes
import com.morgana.artgen.sprite.PaperDollSpriteGenerator
import com.morgana.artgen.sprite.ShieldKind
import com.morgana.artgen.sprite.TorsoStyle
import com.morgana.artgen.sprite.WeaponKind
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
                    layers[com.morgana.artgen.sprite.PaperDollSlot.BODY]?.let { put(com.morgana.artgen.sprite.PaperDollSlot.BODY, it) }
                    layers[com.morgana.artgen.sprite.PaperDollSlot.EYES]?.let { put(com.morgana.artgen.sprite.PaperDollSlot.EYES, it) }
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
                        layers[com.morgana.artgen.sprite.PaperDollSlot.HAIR_BACK]?.let { put(com.morgana.artgen.sprite.PaperDollSlot.HAIR_BACK, it) }
                        layers[com.morgana.artgen.sprite.PaperDollSlot.HAIR_FRONT]?.let { put(com.morgana.artgen.sprite.PaperDollSlot.HAIR_FRONT, it) }
                    }
                    doll.compositeLayers(hairOnly, dir, action, includeShadow = false)
                })
            }

            // 50..52.png: Basic shirts/tunics (TORSO only)
            val shirtStyles = listOf(
                50 to TorsoStyle.TRAVELER,
                51 to TorsoStyle.VEST,
                52 to TorsoStyle.COAT
            )
            for ((id, torso) in shirtStyles) {
                val loadout = baseNeutral.copy(torsoStyle = torso)
                writePng("paperdolls", id, sheet(shoot = false) { dir, action, f ->
                    val (layers, _) = doll.generateLayeredFrame(loadout, dir, action, f, PixelStyle.MORGANA)
                    layers[com.morgana.artgen.sprite.PaperDollSlot.TORSO] ?: TileImage(CELL_W, CELL_H)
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
                        layers[com.morgana.artgen.sprite.PaperDollSlot.LEGS]?.let { put(com.morgana.artgen.sprite.PaperDollSlot.LEGS, it) }
                        layers[com.morgana.artgen.sprite.PaperDollSlot.FEET]?.let { put(com.morgana.artgen.sprite.PaperDollSlot.FEET, it) }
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

}
