package com.morgana.domain.game

import com.morgana.domain.item.GearRules
import kotlinx.serialization.Serializable

/**
 * Gameplay numbers a game may want to differ, declared in `game.json` under `tuning` so no engine code is needed to change them
 * (engine mandate 12). Every field is optional and its default is the value the engine always used, so a game without a `tuning`
 * section, or leaving a field out, plays exactly as before. Changing a field changes the rule in the simulation and on the client.
 */
@Serializable
data class GameplayTuning(
    /** Ticks between resource-node harvest swings (20 ticks is one second). A survival game wants this small, with generous repetition. */
    val harvestCooldownTicks: Int = DEFAULT_HARVEST_COOLDOWN_TICKS,
    /** How far, in tiles, a player may walk from where they opened a shop and still use it. */
    val shopRangeTiles: Int = DEFAULT_SHOP_RANGE_TILES,
    /** How near, in tiles, a player must be to pick up a ground item. */
    val pickupRangeTiles: Int = DEFAULT_PICKUP_RANGE_TILES,
    /** Damage of a bare-handed swing. */
    val unarmedDamage: Int = GearRules.DEFAULT_UNARMED_DAMAGE,
    /** Weapon damage each `+` level adds, flat. */
    val plusWeaponDamage: Int = GearRules.DEFAULT_PLUS_WEAPON_DAMAGE,
    /** Defence each `+` level adds to armour, shields, helmets and boots, flat. */
    val plusArmorDefense: Int = GearRules.DEFAULT_PLUS_ARMOR_DEFENSE,
    /** Maximum health each `+` level adds to rings and amulets. */
    val plusRingHp: Int = GearRules.DEFAULT_PLUS_RING_HP,
    /** Percent of a weapon's own damage or armour's own defence each `+` level adds, on top of the flat amounts (3 means +3% per level). 0 is off. */
    val plusPercentPerLevel: Int = 0,
    /** The least each `+` level adds to a stat the piece has, when the percent would round to less. 0 is off. */
    val plusMinPerLevel: Int = 0,
    /** When true, `+` levels also raise attribute and vital bonuses (by [plusPercentPerLevel] and [plusMinPerLevel]). */
    val plusAllStats: Boolean = false,
    /**
     * When true, a `SHIELD` status effect takes its magnitude in percent (at most 90) off every enemy hit while it lasts; the
     * strongest one counts. False leaves the effect without a rule of its own, as before this setting.
     */
    val shieldStatusBlocksPercent: Boolean = false,
    /** Most members a guild may have. */
    val maxGuildMembers: Int = DEFAULT_MAX_GUILD_MEMBERS,
    /** Most members a party may have; 0 means no limit. */
    val maxPartySize: Int = 0,
    /** How close, in pixels, a body must be to an action-combat hitbox to be struck (a body is a disc this wide). */
    val actionTargetRadiusPixels: Int = DEFAULT_ACTION_TARGET_RADIUS_PIXELS,
    /**
     * Health orbs: a slain monster drops one with this chance in percent (rare and special variants always drop three); walking near one
     * while hurt heals [healthOrbHealPercent] of life, and an orb fades after [healthOrbLifeTicks]. 0 chance turns orbs off.
     */
    val healthOrbChancePercent: Int = 0,
    val healthOrbHealPercent: Int = 12,
    val healthOrbLifeTicks: Int = 600,
    /** Gathering sweet-spot timing window after cooldown (0 disables sweet-spot). */
    val gatherSweetSpotTicks: Int = DEFAULT_GATHER_SWEET_SPOT_TICKS,
    /** Extra harvest power applied on a sweet-spot swing. */
    val gatherSweetSpotPowerBonus: Int = DEFAULT_GATHER_SWEET_SPOT_POWER_BONUS,
    /** XP percentage awarded when a resource node is felled on a sweet-spot swing (150 = 1.5x). */
    val gatherSweetSpotXpPercent: Int = DEFAULT_GATHER_SWEET_SPOT_XP_PERCENT,
    /** Ticks after an action-combat skill ends that its combo chain stays alive (0..60). */
    val actionComboGraceTicks: Int = DEFAULT_ACTION_COMBO_GRACE_TICKS,
    /** Most friends a character's friends list may hold (1..1000). */
    val maxFriends: Int = DEFAULT_MAX_FRIENDS,
    /** Most names a character's ignore list may hold (1..1000). */
    val maxIgnored: Int = DEFAULT_MAX_IGNORED,
    /** Most letters a character's mailbox may hold (1..500). */
    val maxMailboxSize: Int = DEFAULT_MAX_MAILBOX_SIZE
) {
    companion object {
        const val DEFAULT_HARVEST_COOLDOWN_TICKS = 10
        const val DEFAULT_SHOP_RANGE_TILES = 6
        const val DEFAULT_PICKUP_RANGE_TILES = 2
        const val DEFAULT_MAX_GUILD_MEMBERS = 50
        const val DEFAULT_ACTION_TARGET_RADIUS_PIXELS = 12
        const val DEFAULT_GATHER_SWEET_SPOT_TICKS = 6
        const val DEFAULT_GATHER_SWEET_SPOT_POWER_BONUS = 1
        const val DEFAULT_GATHER_SWEET_SPOT_XP_PERCENT = 150
        const val DEFAULT_ACTION_COMBO_GRACE_TICKS = 20
        const val DEFAULT_MAX_FRIENDS = 100
        const val DEFAULT_MAX_IGNORED = 100
        const val DEFAULT_MAX_MAILBOX_SIZE = 50

        const val MAX_HARVEST_COOLDOWN_TICKS = 1_200
        const val MAX_RANGE_TILES = 50
        const val MAX_DAMAGE = 100_000
        const val MAX_PLUS_PERCENT = 100
        const val MAX_GUILD_MEMBERS = 1_000
        const val MAX_PARTY_SIZE = 1_000
        const val MAX_TARGET_RADIUS_PIXELS = 200
        const val MAX_GATHER_SWEET_SPOT_TICKS = 120
        const val MAX_GATHER_SWEET_SPOT_POWER_BONUS = 100
        const val MAX_GATHER_SWEET_SPOT_XP_PERCENT = 500
        const val MAX_ACTION_COMBO_GRACE_TICKS = 60
        const val MAX_FRIENDS_LIMIT = 1_000
        const val MAX_IGNORED_LIMIT = 1_000
        const val MAX_MAILBOX_SIZE_LIMIT = 500
    }
}
