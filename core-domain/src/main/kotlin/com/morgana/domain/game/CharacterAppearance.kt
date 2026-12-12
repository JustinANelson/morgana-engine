package com.morgana.domain.game

import com.morgana.domain.item.PaperdollLayer
import com.morgana.domain.item.PaperdollSlot
import kotlinx.serialization.Serializable

/** One named colour swatch for character creation and in-game styling. */
@Serializable
data class AppearanceColorOption(
    val id: String,
    val name: String,
    val hex: String
)

/** One named modular paperdoll sheet option (hair style, basic shirt, basic pants). */
@Serializable
data class AppearanceLayerOption(
    val id: String,
    val name: String,
    val spriteId: Int
)

/** Selected appearance option ids for a player character. */
@Serializable
data class CharacterAppearanceChoice(
    val skinColorId: String = "",
    val hairStyleId: String = "",
    val hairColorId: String = "",
    val shirtStyleId: String = "",
    val shirtColorId: String = "",
    val pantsStyleId: String = "",
    val pantsColorId: String = "",
    val eyeColorId: String = ""
)

/**
 * Data-driven character creation & in-game styling catalog configured in `game.json` (`appearance`).
 *
 * All layers use tintable neutral paperdoll sheets (`bodySpriteId`, `eyeSpriteId`, `hairStyles`, `shirtStyles`, `pantsStyles`)
 * combined with colour swatches (`skinTones`, `eyeColors`, `hairColors`, `shirtColors`, `pantsColors`).
 */
@Serializable
data class CharacterAppearanceCatalog(
    val bodySpriteId: Int = 0,
    val skinTones: List<AppearanceColorOption> = emptyList(),
    val eyeSpriteId: Int = 0,
    val eyeColors: List<AppearanceColorOption> = emptyList(),
    val hairStyles: List<AppearanceLayerOption> = emptyList(),
    val hairColors: List<AppearanceColorOption> = emptyList(),
    val shirtStyles: List<AppearanceLayerOption> = emptyList(),
    val shirtColors: List<AppearanceColorOption> = emptyList(),
    val pantsStyles: List<AppearanceLayerOption> = emptyList(),
    val pantsColors: List<AppearanceColorOption> = emptyList()
) {
    /** Returns the default first option of each configured category. */
    fun defaultChoice(): CharacterAppearanceChoice = CharacterAppearanceChoice(
        skinColorId = skinTones.firstOrNull()?.id.orEmpty(),
        hairStyleId = hairStyles.firstOrNull()?.id.orEmpty(),
        hairColorId = hairColors.firstOrNull()?.id.orEmpty(),
        shirtStyleId = shirtStyles.firstOrNull()?.id.orEmpty(),
        shirtColorId = shirtColors.firstOrNull()?.id.orEmpty(),
        pantsStyleId = pantsStyles.firstOrNull()?.id.orEmpty(),
        pantsColorId = pantsColors.firstOrNull()?.id.orEmpty(),
        eyeColorId = eyeColors.firstOrNull()?.id.orEmpty()
    )

    /** Normalizes [choice] so any blank or unknown id falls back to the first valid option. */
    fun normalize(choice: CharacterAppearanceChoice?): CharacterAppearanceChoice {
        if (choice == null) return defaultChoice()
        fun pickColor(list: List<AppearanceColorOption>, id: String): String =
            list.firstOrNull { it.id == id }?.id ?: list.firstOrNull()?.id.orEmpty()

        fun pickLayer(list: List<AppearanceLayerOption>, id: String): String =
            list.firstOrNull { it.id == id }?.id ?: list.firstOrNull()?.id.orEmpty()

        return CharacterAppearanceChoice(
            skinColorId = pickColor(skinTones, choice.skinColorId),
            hairStyleId = pickLayer(hairStyles, choice.hairStyleId),
            hairColorId = pickColor(hairColors, choice.hairColorId),
            shirtStyleId = pickLayer(shirtStyles, choice.shirtStyleId),
            shirtColorId = pickColor(shirtColors, choice.shirtColorId),
            pantsStyleId = pickLayer(pantsStyles, choice.pantsStyleId),
            pantsColorId = pickColor(pantsColors, choice.pantsColorId),
            eyeColorId = pickColor(eyeColors, choice.eyeColorId)
        )
    }

    /** Resolves [choice] into ordered [PaperdollLayer]s for `PlayerCharacter.paperdollBaseLayers`. */
    fun resolveBaseLayers(choice: CharacterAppearanceChoice?): List<PaperdollLayer> {
        val norm = normalize(choice)
        val out = mutableListOf<PaperdollLayer>()
        if (bodySpriteId > 0) {
            val skinHex = skinTones.firstOrNull { it.id == norm.skinColorId }?.hex
            out += PaperdollLayer(slot = PaperdollSlot.BODY, spriteId = bodySpriteId, tintHex = skinHex)
        }
        if (eyeSpriteId > 0) {
            val eyeHex = eyeColors.firstOrNull { it.id == norm.eyeColorId }?.hex
            out += PaperdollLayer(slot = PaperdollSlot.EYES, spriteId = eyeSpriteId, tintHex = eyeHex)
        }
        val pants = pantsStyles.firstOrNull { it.id == norm.pantsStyleId }
        if (pants != null && pants.spriteId > 0) {
            val pantsHex = pantsColors.firstOrNull { it.id == norm.pantsColorId }?.hex
            out += PaperdollLayer(slot = PaperdollSlot.LEGS, spriteId = pants.spriteId, tintHex = pantsHex)
        }
        val shirt = shirtStyles.firstOrNull { it.id == norm.shirtStyleId }
        if (shirt != null && shirt.spriteId > 0) {
            val shirtHex = shirtColors.firstOrNull { it.id == norm.shirtColorId }?.hex
            out += PaperdollLayer(slot = PaperdollSlot.TORSO, spriteId = shirt.spriteId, tintHex = shirtHex)
        }
        val hair = hairStyles.firstOrNull { it.id == norm.hairStyleId }
        if (hair != null && hair.spriteId > 0) {
            val hairHex = hairColors.firstOrNull { it.id == norm.hairColorId }?.hex
            out += PaperdollLayer(slot = PaperdollSlot.HAIR, spriteId = hair.spriteId, tintHex = hairHex)
        }
        return out
    }

    /** Reverse-maps a character's existing [layers] back to the closest matching [CharacterAppearanceChoice]. */
    fun choiceFromLayers(layers: List<PaperdollLayer>): CharacterAppearanceChoice {
        val def = defaultChoice()
        if (layers.isEmpty()) return def
        fun matchColor(list: List<AppearanceColorOption>, hex: String?, fallback: String): String {
            if (hex.isNullOrBlank()) return fallback
            return list.firstOrNull { it.hex.equals(hex, ignoreCase = true) }?.id ?: fallback
        }
        fun matchLayer(list: List<AppearanceLayerOption>, spriteId: Int?, fallback: String): String {
            if (spriteId == null || spriteId <= 0) return fallback
            return list.firstOrNull { it.spriteId == spriteId }?.id ?: fallback
        }
        val body = layers.firstOrNull { it.slot == PaperdollSlot.BODY }
        val eyes = layers.firstOrNull { it.slot == PaperdollSlot.EYES }
        val hair = layers.firstOrNull { it.slot == PaperdollSlot.HAIR }
        val shirt = layers.firstOrNull { it.slot == PaperdollSlot.TORSO }
        val pants = layers.firstOrNull { it.slot == PaperdollSlot.LEGS }
        return normalize(
            CharacterAppearanceChoice(
                skinColorId = matchColor(skinTones, body?.tintHex, def.skinColorId),
                hairStyleId = matchLayer(hairStyles, hair?.spriteId, def.hairStyleId),
                hairColorId = matchColor(hairColors, hair?.tintHex, def.hairColorId),
                shirtStyleId = matchLayer(shirtStyles, shirt?.spriteId, def.shirtStyleId),
                shirtColorId = matchColor(shirtColors, shirt?.tintHex, def.shirtColorId),
                pantsStyleId = matchLayer(pantsStyles, pants?.spriteId, def.pantsStyleId),
                pantsColorId = matchColor(pantsColors, pants?.tintHex, def.pantsColorId),
                eyeColorId = matchColor(eyeColors, eyes?.tintHex, def.eyeColorId)
            )
        )
    }
}
