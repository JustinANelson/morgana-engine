package com.morgana.domain.game

import kotlinx.serialization.Serializable
import kotlin.math.pow
import kotlin.math.roundToLong

/**
 * Shared level curve and damage-bonus math for weapon proficiency and skill mastery, used by the simulation and by
 * the client's mastery windows so both always agree.
 */
object MasteryCurve {
    /**
     * Progress needed to go from [level] to `level + 1`: `perLevel * level ^ exponent`, rounded, at least 1.
     * An exponent of `1.0` is the classic linear `perLevel * level`.
     */
    fun toNext(perLevel: Int, exponent: Double, level: Int): Int {
        val lv = level.coerceAtLeast(1)
        val raw = if (exponent == 1.0) perLevel.toLong() * lv
        else (perLevel.toDouble() * lv.toDouble().pow(exponent)).roundToLong()
        return raw.coerceIn(1L, Int.MAX_VALUE.toLong()).toInt()
    }

    /**
     * Damage bonus in permille (`10` = +1%) at [level]: [percentPerLevel] for each level from 2 up to [softCapLevel],
     * then [tailPermillePerLevel] for each level above it. A [softCapLevel] of `0` means no soft cap.
     */
    fun bonusPermille(level: Int, percentPerLevel: Int, softCapLevel: Int, tailPermillePerLevel: Int): Int {
        val above1 = (level - 1).coerceAtLeast(0)
        if (softCapLevel <= 1) return above1 * percentPerLevel * 10
        val head = minOf(above1, softCapLevel - 1)
        val tail = (above1 - head).coerceAtLeast(0)
        return head * percentPerLevel * 10 + tail * tailPermillePerLevel
    }
}

/** How [SkillMasteryConfig] measures progress. */
object SkillMasteryProgressMode {
    /** One point per landed hit (the classic mode). */
    const val USES = "USES"
    /** Points from the share of the target's life dealt, scaled by the level gap (see [SkillMasteryConfig]). */
    const val DAMAGE = "DAMAGE"
}

/**
 * Per-action-skill mastery progression (`skillMastery` in `game.json`).
 *
 * Landing hits with an action skill advances its mastery level and grants a damage multiplier
 * (`100 + bonus` percent, see [MasteryCurve.bonusPermille]).
 *
 * In [SkillMasteryProgressMode.DAMAGE] mode a hit earns `damageDealt * progressPerTargetLife / targetMaxLife` points
 * (so dealing a whole even-level monster's life earns [progressPerTargetLife]), multiplied by the level-gap percent:
 * - target above the player: `+levelGapBonusPercentPerLevel` per level, up to `+maxLevelGapBonusPercent`;
 * - target below the player: `-levelGapPenaltyPercentPerLevel` per level, and nothing at [trivialLevelGap] or more
 *   levels below.
 * Offline and AFK training grant [trainingProgressPerHit] points per training hit in this mode.
 */
@Serializable
data class SkillMasteryConfig(
    /** Easy kill-switch: set false in `game.json` to disable skill mastery tracking and bonuses. */
    val enabled: Boolean = true,
    /** Maximum mastery level per skill. */
    val maxLevel: Int = 20,
    /** Progress required to advance from level `L` to `L + 1` (`usesPerLevel * L ^ levelCurveExponent`). */
    val usesPerLevel: Int = 20,
    /** Exponent of the level curve; `1.0` keeps the classic linear `usesPerLevel * L`. */
    val levelCurveExponent: Double = 1.0,
    /** Flat bonus damage percent per mastery level above 1 (`level 1 = +0%`, `level 2 = +damagePercentPerLevel%`). */
    val damagePercentPerLevel: Int = 2,
    /** Last level that earns the full [damagePercentPerLevel]; `0` = no soft cap. */
    val softCapLevel: Int = 0,
    /** Bonus damage in permille (`5` = +0.5%) per level above [softCapLevel]. */
    val tailDamagePermillePerLevel: Int = 0,
    /** [SkillMasteryProgressMode.USES] or [SkillMasteryProgressMode.DAMAGE]. */
    val progressMode: String = SkillMasteryProgressMode.USES,
    /** DAMAGE mode: points for dealing a target's whole life at an even level. */
    val progressPerTargetLife: Int = 1000,
    /** DAMAGE mode: extra percent per level the target is above the player. */
    val levelGapBonusPercentPerLevel: Int = 10,
    /** DAMAGE mode: cap on the extra percent for higher-level targets. */
    val maxLevelGapBonusPercent: Int = 50,
    /** DAMAGE mode: percent lost per level the target is below the player. */
    val levelGapPenaltyPercentPerLevel: Int = 15,
    /** DAMAGE mode: targets this many levels (or more) below the player give no progress. */
    val trivialLevelGap: Int = 6,
    /** DAMAGE mode: points per offline/AFK training hit. */
    val trainingProgressPerHit: Int = 200
) {
    fun toNext(level: Int): Int = MasteryCurve.toNext(usesPerLevel, levelCurveExponent, level)
    fun bonusPermille(level: Int): Int = MasteryCurve.bonusPermille(level, damagePercentPerLevel, softCapLevel, tailDamagePermillePerLevel)
    val isDamageMode: Boolean get() = progressMode == SkillMasteryProgressMode.DAMAGE

    /** Level-gap multiplier percent for a hit on a [targetLevel] target by a [playerLevel] player (DAMAGE mode). */
    fun levelGapPercent(playerLevel: Int, targetLevel: Int): Int {
        val gap = targetLevel - playerLevel
        if (gap >= 0) return 100 + minOf(gap * levelGapBonusPercentPerLevel, maxLevelGapBonusPercent.coerceAtLeast(0))
        val below = -gap
        if (trivialLevelGap > 0 && below >= trivialLevelGap) return 0
        return (100 - below * levelGapPenaltyPercentPerLevel).coerceAtLeast(0)
    }

    /**
     * Mastery points for dealing [damageDealt] to a target with [targetMaxLife] life (DAMAGE mode). Any landed hit that
     * is not trivial earns at least 1 point, so chip damage on a large boss still counts.
     */
    fun damageProgress(damageDealt: Int, targetMaxLife: Int, playerLevel: Int, targetLevel: Int): Int {
        if (damageDealt <= 0 || targetMaxLife <= 0) return 0
        val gapPct = levelGapPercent(playerLevel, targetLevel)
        if (gapPct <= 0) return 0
        val pts = damageDealt.toLong() * progressPerTargetLife * gapPct / (targetMaxLife.toLong() * 100)
        return pts.coerceIn(1L, Int.MAX_VALUE.toLong()).toInt()
    }
}

/**
 * Food-fueled offline mastery training and daily-capped online AFK training (`training` in `game.json`).
 *
 * - **Offline training** consumes food rations ONLY while the character is logged out. A ration bar locks to
 *   a single food tier (`ItemDefinition.trainingTier`) at a time so lower-tier food cannot be mixed to reach
 *   a higher tier's cap.
 * - **Online AFK mode** grants full mastery progress while online up to [onlineAfkDailyLimitMinutes] per UTC day
 *   without consuming offline food rations.
 */
@Serializable
data class TrainingConfig(
    /** Easy kill-switch: set false in `game.json` to disable offline & online AFK training. */
    val enabled: Boolean = true,
    /** Mastery hits/uses awarded per fueled offline minute. */
    val offlineHitsPerMinute: Int = 6,
    /** Daily budget (minutes per UTC day) for online AFK training without consuming food. */
    val onlineAfkDailyLimitMinutes: Int = 30,
    /** Mastery hits/uses awarded per minute while online AFK mode is active. */
    val onlineAfkHitsPerMinute: Int = 12,
    /** Simulation ticks between online AFK progress grants (default 100 ticks = 5 seconds at 20 TPS). */
    val onlineAfkIntervalTicks: Int = 100
)

/** Focus kind constants for [CharacterTrainingState.focusKind]. */
object TrainingFocusKind {
    const val WEAPON = "WEAPON"
    const val SKILL = "SKILL"
}

/**
 * Persisted offline & online AFK training state stored on each [com.morgana.domain.entity.CharacterState].
 */
@Serializable
data class CharacterTrainingState(
    /** [TrainingFocusKind.WEAPON], [TrainingFocusKind.SKILL], or empty when unset. */
    val focusKind: String = "",
    /** Weapon type id (e.g. `"sword"`) when [focusKind] is `WEAPON`, or action skill id string when `SKILL`. */
    val focusId: String = "",
    /** Locked food tier currently loaded in the offline ration bar (`0` = empty / unlocked). */
    val foodTier: Int = 0,
    /** Remaining offline training fuel in seconds (consumed ONLY while offline). */
    val fueledSeconds: Int = 0,
    /** Maximum fuel capacity in seconds for the currently locked [foodTier]. */
    val capSeconds: Int = 0,
    /** UTC epoch milliseconds when the character was last online. */
    val lastOnlineEpochMs: Long = 0L,
    /** Whether online AFK training mode is currently active. */
    val afkActive: Boolean = false,
    /** UTC day index (`epochMs / 86_400_000L`) for [afkUsedSecondsToday]. */
    val afkDayIndex: Long = 0L,
    /** Seconds of online AFK training consumed on [afkDayIndex]. */
    val afkUsedSecondsToday: Int = 0
) {
    fun remainingAfkSeconds(dailyLimitMinutes: Int, currentDayIndex: Long): Int {
        val cap = (dailyLimitMinutes.coerceAtLeast(0)) * 60
        val used = if (currentDayIndex > 0L && afkDayIndex == currentDayIndex) afkUsedSecondsToday else 0
        return (cap - used).coerceAtLeast(0)
    }
}
