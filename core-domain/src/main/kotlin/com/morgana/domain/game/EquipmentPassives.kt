package com.morgana.domain.game

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.item.EquipmentSlot
import com.morgana.domain.item.ItemDefinition
import kotlinx.serialization.Serializable

/**
 * Equipment-category proficiency & passive unlock configuration (`equipmentPassives` in `game.json`).
 */
@Serializable
data class EquipmentPassivesConfig(
    val enabled: Boolean = true,
    val maxLevel: Int = 99,
    val progressPerLevel: Int = 250,
    val levelCurveExponent: Double = 1.6,
    val categories: List<EquipmentPassiveCategory> = emptyList()
) {
    fun toNext(level: Int): Int = MasteryCurve.toNext(progressPerLevel, levelCurveExponent, level)
}

/**
 * One equipment category (e.g. Helm, Chest Armor, Boots) that levels proficiency in combat and unlocks a passive.
 */
@Serializable
data class EquipmentPassiveCategory(
    val id: String,
    val name: String,
    val itemTypes: List<String> = emptyList(),
    val unlockProficiencyLevel: Int = 3,
    val passiveName: String,
    val passiveDescription: String = "",
    val maxHpPercent: Int = 0,
    val maxMpPercent: Int = 0,
    val armorDefenseBonus: Int = 0,
    val moveSpeedPercent: Int = 0,
    val critChanceBpBonus: Int = 0,
    val attackDamagePercent: Int = 0
)

/**
 * Summed active passive bonuses from all equipped & unlocked [EquipmentPassiveCategory] entries.
 */
data class EquipmentPassiveBonuses(
    val maxHpPercent: Int = 0,
    val maxMpPercent: Int = 0,
    val armorDefenseBonus: Int = 0,
    val moveSpeedPercent: Int = 0,
    val critChanceBpBonus: Int = 0,
    val attackDamagePercent: Int = 0
) {
    fun vitalMaxPercent(vitalId: String): Int = when (vitalId) {
        "hp" -> maxHpPercent
        "mp" -> maxMpPercent
        else -> 0
    }

    companion object {
        val NONE = EquipmentPassiveBonuses()
        private val ARMOR_SLOTS = listOf(EquipmentSlot.HELMET, EquipmentSlot.ARMOR, EquipmentSlot.BOOTS)

        /**
         * Returns the categories currently active on [player]: matching an equipped item in HELM/ARMOR/BOOTS
         * whose proficiency level meets [EquipmentPassiveCategory.unlockProficiencyLevel].
         */
        fun activeCategories(
            player: CharacterState,
            definition: GameDefinition,
            items: Map<Int, ItemDefinition>
        ): List<EquipmentPassiveCategory> {
            val cfg = definition.equipmentPassives ?: return emptyList()
            if (!cfg.enabled || cfg.categories.isEmpty()) return emptyList()
            val equippedTypeNames = ARMOR_SLOTS.mapNotNull { slot ->
                player.equipment.getActive(slot, definition.gearRules)?.itemId?.let { items[it]?.type?.name }
            }.toSet()
            if (equippedTypeNames.isEmpty()) return emptyList()
            return cfg.categories.filter { cat ->
                cat.itemTypes.any { t -> equippedTypeNames.any { eq -> eq.equals(t, ignoreCase = true) } } &&
                    player.equipmentProficiencyLevel(cat.id) >= cat.unlockProficiencyLevel
            }
        }

        fun resolve(
            player: CharacterState,
            definition: GameDefinition,
            items: Map<Int, ItemDefinition>
        ): EquipmentPassiveBonuses {
            val active = activeCategories(player, definition, items)
            if (active.isEmpty()) return NONE
            var hpPct = 0
            var mpPct = 0
            var armorBonus = 0
            var movePct = 0
            var critBp = 0
            var dmgPct = 0
            for (cat in active) {
                hpPct += cat.maxHpPercent
                mpPct += cat.maxMpPercent
                armorBonus += cat.armorDefenseBonus
                movePct += cat.moveSpeedPercent
                critBp += cat.critChanceBpBonus
                dmgPct += cat.attackDamagePercent
            }
            return EquipmentPassiveBonuses(
                maxHpPercent = hpPct,
                maxMpPercent = mpPct,
                armorDefenseBonus = armorBonus,
                moveSpeedPercent = movePct,
                critChanceBpBonus = critBp,
                attackDamagePercent = dmgPct
            )
        }
    }
}
