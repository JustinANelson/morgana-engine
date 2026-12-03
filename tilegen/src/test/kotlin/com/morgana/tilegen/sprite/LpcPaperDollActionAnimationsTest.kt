package com.morgana.tilegen.sprite

import com.morgana.tilegen.material.PixelStyle
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class LpcPaperDollActionAnimationsTest {

    private val lpcGen = PaperDollSpriteGenerator(seed = 1337L, tileSize = 64, tileHeight = 64)
    private val lpcTheme = PaperDollThemes.NEUTRAL_THEME.copy(
        style = PixelStyle.MORGANA,
        proportions = PaperDollProportions.LPC_64X64
    )
    private val baseLoadout = PaperDollLoadout(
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
        theme = lpcTheme
    )

    private fun mainHand(loadout: PaperDollLoadout, action: PaperDollAction, frame: Int, dir: Direction8 = Direction8.W): List<Int> =
        lpcGen.generateLayeredFrame(loadout, dir, action, frame, PixelStyle.MORGANA)
            .first.getValue(PaperDollSlot.MAIN_HAND).pixels.toList()

    private fun offHand(loadout: PaperDollLoadout, action: PaperDollAction, frame: Int, dir: Direction8 = Direction8.S): List<Int> =
        lpcGen.generateLayeredFrame(loadout, dir, action, frame, PixelStyle.MORGANA)
            .first.getValue(PaperDollSlot.OFF_HAND).pixels.toList()

    @Test
    fun `shoot action has 6 distinct frames including release`() {
        assertEquals(6, PaperDollAction.SHOOT.defaultFrames)
        val archer = baseLoadout.copy(weapon = WeaponKind.COMPOSITE_BOW)
        val frames = (0 until 6).map { mainHand(archer, PaperDollAction.SHOOT, it, Direction8.W) }
        // Raise (0), half-draw (1), full-draw (2), release (4) should all differ
        assertFalse(frames[0] == frames[1])
        assertFalse(frames[1] == frames[2])
        assertFalse(frames[2] == frames[4])
        assertFalse(frames[0] == frames[4])
    }

    @Test
    fun `staff and wand differ and animate in cast and slash`() {
        val staff = baseLoadout.copy(weapon = WeaponKind.ARCANE_STAFF)
        val wand = baseLoadout.copy(weapon = WeaponKind.HOLY_ROD)
        assertFalse(mainHand(staff, PaperDollAction.IDLE, 0) == mainHand(wand, PaperDollAction.IDLE, 0))

        for (lo in listOf(staff, wand)) {
            val castFrames = (0 until 4).map { mainHand(lo, PaperDollAction.CAST, it, Direction8.W) }.toSet()
            assertTrue(castFrames.size >= 3, "Expected animated CAST frames for ${lo.weapon}")
            val slashFrames = (0 until 6).map { mainHand(lo, PaperDollAction.SLASH, it, Direction8.W) }.toSet()
            assertTrue(slashFrames.size >= 3, "Expected animated SLASH frames for ${lo.weapon}")
        }
    }

    @Test
    fun `pickaxe and heavy axe animate in both slash and harvest`() {
        for (wpn in listOf(WeaponKind.PICKAXE, WeaponKind.HEAVY_AXE)) {
            val lo = baseLoadout.copy(weapon = wpn)
            val slashFrames = (0 until 6).map { mainHand(lo, PaperDollAction.SLASH, it, Direction8.W) }.toSet()
            assertTrue(slashFrames.size >= 4, "Expected animated SLASH frames for $wpn")
            val harvestFrames = (0 until 4).map { mainHand(lo, PaperDollAction.HARVEST, it, Direction8.W) }.toSet()
            assertTrue(harvestFrames.size >= 4, "Expected animated HARVEST frames for $wpn")
        }
    }

    @Test
    fun `offhand weapons, spellbook, and buckler animate during actions`() {
        val blade = baseLoadout.copy(shield = ShieldKind.OFFHAND_BLADE)
        assertTrue((0 until 6).map { offHand(blade, PaperDollAction.SLASH, it, Direction8.W) }.toSet().size >= 3)

        val book = baseLoadout.copy(shield = ShieldKind.SPELLBOOK)
        assertFalse(offHand(book, PaperDollAction.IDLE, 0, Direction8.S) == offHand(book, PaperDollAction.CAST, 1, Direction8.S))

        val buckler = baseLoadout.copy(shield = ShieldKind.ROUND_BUCKLER)
        assertFalse(offHand(buckler, PaperDollAction.IDLE, 0, Direction8.S) == offHand(buckler, PaperDollAction.SLASH, 2, Direction8.S))
    }

    @Test
    fun `mount renderer animates ride, walk, jump, and hurt across directions`() {
        for (action in listOf(PaperDollAction.RIDE, PaperDollAction.WALK, PaperDollAction.JUMP, PaperDollAction.HURT)) {
            val f0 = LpcMountRenderer.renderHorseFrame(MountPalette.BAY_HORSE, Direction8.W, 0, action).pixels.toList()
            val f1 = LpcMountRenderer.renderHorseFrame(MountPalette.BAY_HORSE, Direction8.W, 1, action).pixels.toList()
            assertFalse(f0 == f1, "Mount $action should animate between frame 0 and 1")

            val e0 = LpcMountRenderer.renderHorseFrame(MountPalette.BAY_HORSE, Direction8.E, 0, action).pixels.toList()
            val e1 = LpcMountRenderer.renderHorseFrame(MountPalette.BAY_HORSE, Direction8.E, 1, action).pixels.toList()
            assertFalse(e0 == e1, "Mount $action mirrored E should animate between frame 0 and 1")
        }
    }

    @Test
    fun `equipment pack includes gloves and engine strip sheet matches 2112x256 layout`() {
        val packGen = PaperDollSpriteGenerator(seed = 42L, tileSize = 32, tileHeight = 32)
        val pack = packGen.generateEquipmentPack(
            actions = listOf(PaperDollAction.IDLE, PaperDollAction.WALK),
            directions = listOf(Direction8.S)
        )
        assertTrue("gloves_leather" in pack)
        assertTrue("gloves_gauntlet" in pack)
        assertTrue("gloves_wraps" in pack)

        val strip = lpcGen.generateEngineStripSheet(baseLoadout.copy(weapon = WeaponKind.KNIGHT_SWORD))
        assertEquals(33 * 64, strip.width)
        assertEquals(4 * 64, strip.height)
    }
}
