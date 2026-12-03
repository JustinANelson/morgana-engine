package com.morgana.domain.item

/**
 * The game's rules for how worn gear counts, in one value so the stat totals of [EquipmentLoadout] take a single parameter. Built
 * from the game's `durability` and `tuning` sections by `GameDefinition.gearRules`; the defaults are the engine's long-standing
 * values, so a game that sets nothing is unchanged.
 */
data class GearRules(
    /** The percent of its bonuses a broken piece still gives (0 to 100). 0 means a broken piece adds nothing. */
    val brokenPercent: Int = 0,
    /** Damage of a bare-handed swing, when no weapon is worn. */
    val unarmedDamage: Int = DEFAULT_UNARMED_DAMAGE,
    /** Weapon damage one `+` level adds, flat. */
    val plusWeaponDamage: Int = DEFAULT_PLUS_WEAPON_DAMAGE,
    /** Armour defence one `+` level adds to armour, shields, helmets and boots, flat. */
    val plusArmorDefense: Int = DEFAULT_PLUS_ARMOR_DEFENSE,
    /** Maximum health one `+` level adds to rings and amulets. */
    val plusRingHp: Int = DEFAULT_PLUS_RING_HP,
    /** Percent of a weapon's own damage, or armour's own defence, one `+` level adds on top of the flat amount (3 = +3% per level). */
    val plusPercentPerLevel: Int = 0,
    /** Percent of its own stats each rarity adds, by rarity id ([RarityDefinition.statPercent]). */
    val rarityStatPercent: Map<String, Int> = emptyMap(),
    /** The least each `+` level adds to a stat the piece has, however the percent rounds (0 = no floor). */
    val plusMinPerLevel: Int = 0,
    /** When true, `+` levels also raise a piece's own attribute and vital bonuses, not only its damage and armour. */
    val plusAllStats: Boolean = false
) {
    /** What `+` levels add to an attribute or vital bonus [base] the piece has; 0 unless [plusAllStats]. */
    fun plusStat(base: Int, plus: Int): Int = if (plusAllStats) scaledPlus(base, plus) else 0

    private fun scaledPlus(base: Int, plus: Int): Int =
        maxOf(percentOf(base, plus), if (base > 0) plus * plusMinPerLevel else 0)

    /** What the quality of [stack] adds to a piece's own stat [base]. */
    fun qualityBonus(base: Int, stack: ItemStack): Int = qualityBonus(base, stack.rolls)

    fun qualityBonus(base: Int, rolls: ItemRolls?): Int = base * (rolls?.let { rarityStatPercent[it.rarity] } ?: 0) / 100

    /** Damage the `+` levels of a weapon with [baseDamage] add. */
    fun plusDamage(baseDamage: Int, plus: Int): Int = plus * plusWeaponDamage + scaledPlus(baseDamage, plus)

    /** Defence the `+` levels of armour with [baseDefense] add. */
    fun plusDefense(baseDefense: Int, plus: Int): Int = plus * plusArmorDefense + scaledPlus(baseDefense, plus)

    /** Maximum health the `+` levels of a ring or amulet add. */
    fun plusHp(plus: Int): Long = plus.toLong() * plusRingHp

    private fun percentOf(base: Int, plus: Int): Int = if (plusPercentPerLevel == 0) 0 else base * plus * plusPercentPerLevel / 100

    companion object {
        const val DEFAULT_UNARMED_DAMAGE = 2
        const val DEFAULT_PLUS_WEAPON_DAMAGE = 3
        const val DEFAULT_PLUS_ARMOR_DEFENSE = 2
        const val DEFAULT_PLUS_RING_HP = 15

        /** A game with no gear settings. */
        val DEFAULT = GearRules()
    }
}
