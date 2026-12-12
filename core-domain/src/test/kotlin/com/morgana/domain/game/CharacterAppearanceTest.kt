package com.morgana.domain.game

import com.morgana.domain.item.EquipmentLoadout
import com.morgana.domain.item.EquipmentSlot
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemStack
import com.morgana.domain.item.ItemType
import com.morgana.domain.item.PaperdollComposer
import com.morgana.domain.item.PaperdollSlot
import com.morgana.domain.spatial.Direction
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class CharacterAppearanceTest {

    private fun sampleCatalog() = CharacterAppearanceCatalog(
        bodySpriteId = 70,
        skinTones = listOf(
            AppearanceColorOption("fair", "Fair", "#f5d0b5"),
            AppearanceColorOption("umber", "Umber", "#6e442c")
        ),
        eyeSpriteId = 35,
        eyeColors = listOf(
            AppearanceColorOption("crimson", "Crimson", "#c8283c"),
            AppearanceColorOption("emerald", "Emerald", "#2fa866")
        ),
        hairStyles = listOf(
            AppearanceLayerOption("spiky", "Spiky", 40),
            AppearanceLayerOption("long", "Long", 42)
        ),
        hairColors = listOf(
            AppearanceColorOption("raven", "Raven", "#323442"),
            AppearanceColorOption("blonde", "Blonde", "#e8c468")
        ),
        shirtStyles = listOf(
            AppearanceLayerOption("traveler", "Traveler Tunic", 50),
            AppearanceLayerOption("coat", "Noble Coat", 52)
        ),
        shirtColors = listOf(
            AppearanceColorOption("crimson", "Crimson", "#b83a3a"),
            AppearanceColorOption("navy", "Navy", "#3a5a96")
        ),
        pantsStyles = listOf(
            AppearanceLayerOption("trousers", "Trousers & Boots", 60),
            AppearanceLayerOption("skirt", "Robe Skirt", 62)
        ),
        pantsColors = listOf(
            AppearanceColorOption("charcoal", "Charcoal", "#3c404c"),
            AppearanceColorOption("leather", "Leather", "#7c5436")
        )
    )

    @Test
    fun `defaultChoice and normalize fall back to first valid options`() {
        val cat = sampleCatalog()
        val def = cat.defaultChoice()
        assertEquals("fair", def.skinColorId)
        assertEquals("spiky", def.hairStyleId)
        assertEquals("raven", def.hairColorId)
        assertEquals("traveler", def.shirtStyleId)
        assertEquals("crimson", def.shirtColorId)
        assertEquals("trousers", def.pantsStyleId)
        assertEquals("charcoal", def.pantsColorId)

        val norm = cat.normalize(CharacterAppearanceChoice(skinColorId = "unknown", hairStyleId = "long", hairColorId = ""))
        assertEquals("fair", norm.skinColorId)
        assertEquals("long", norm.hairStyleId)
        assertEquals("raven", norm.hairColorId)
    }

    @Test
    fun `resolveBaseLayers and choiceFromLayers round-trip cleanly`() {
        val cat = sampleCatalog()
        val picked = CharacterAppearanceChoice(
            skinColorId = "umber",
            hairStyleId = "long",
            hairColorId = "blonde",
            shirtStyleId = "coat",
            shirtColorId = "navy",
            pantsStyleId = "skirt",
            pantsColorId = "leather",
            eyeColorId = "emerald"
        )
        val layers = cat.resolveBaseLayers(picked)
        assertEquals(5, layers.size)
        assertEquals(70, layers.first { it.slot == PaperdollSlot.BODY }.spriteId)
        assertEquals("#6e442c", layers.first { it.slot == PaperdollSlot.BODY }.tintHex)
        assertEquals(35, layers.first { it.slot == PaperdollSlot.EYES }.spriteId)
        assertEquals("#2fa866", layers.first { it.slot == PaperdollSlot.EYES }.tintHex)
        assertEquals(42, layers.first { it.slot == PaperdollSlot.HAIR }.spriteId)
        assertEquals("#e8c468", layers.first { it.slot == PaperdollSlot.HAIR }.tintHex)
        assertEquals(52, layers.first { it.slot == PaperdollSlot.TORSO }.spriteId)
        assertEquals("#3a5a96", layers.first { it.slot == PaperdollSlot.TORSO }.tintHex)
        assertEquals(62, layers.first { it.slot == PaperdollSlot.LEGS }.spriteId)
        assertEquals("#7c5436", layers.first { it.slot == PaperdollSlot.LEGS }.tintHex)

        assertEquals(picked, cat.choiceFromLayers(layers))
    }

    @Test
    fun `equipped torso armor overrides base shirt while keeping body hair and base pants`() {
        val cat = sampleCatalog()
        val base = cat.resolveBaseLayers(cat.defaultChoice())
        val armorItem = ItemDefinition(
            id = 110,
            name = "Iron Cuirass",
            type = ItemType.ARMOR,
            equipSlot = EquipmentSlot.ARMOR.id,
            paperdollSpriteId = 11
        )
        val loadout = EquipmentLoadout(equipped = mapOf(EquipmentSlot.ARMOR to ItemStack(itemId = 110)))
        val resolved = PaperdollComposer.resolveCharacterLayers(
            baseLayers = base,
            equipment = loadout,
            itemCatalog = mapOf(110 to armorItem),
            direction = Direction.DOWN
        )
        assertTrue(resolved.any { it.slot == PaperdollSlot.BODY && it.spriteId == 70 })
        assertTrue(resolved.any { it.slot == PaperdollSlot.HAIR && it.spriteId == 40 })
        assertTrue(resolved.any { it.slot == PaperdollSlot.LEGS && it.spriteId == 60 })
        assertEquals(listOf(11), resolved.filter { it.slot == PaperdollSlot.TORSO }.map { it.spriteId })
    }
}
