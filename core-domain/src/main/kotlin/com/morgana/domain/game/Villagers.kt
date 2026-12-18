package com.morgana.domain.game

import com.morgana.domain.spatial.Direction
import kotlinx.serialization.Serializable

/**
 * The `npcSchedules` section of `game.json`: townsfolk who keep a daily routine on the game's `clock`. Each [NpcRoutine] lists the
 * places an NPC goes to and the time it sets off; the `npcSchedules` system keeps one copy of that NPC in the world and walks it
 * there, across maps through their warp tiles. Needs a `clock`.
 */
@Serializable
data class NpcSchedulesDefinition(
    val routines: List<NpcRoutine> = emptyList(),
    /** Ticks a walker waits behind someone standing in its way before it walks through them (0: it never does). */
    val stuckTicks: Int = 100,
    /** The most tiles one path search may look at. */
    val maxPathNodes: Int = 4_096
) {
    /** The NPC ids that keep a routine. */
    val npcIds: Set<Int> get() = routines.mapTo(LinkedHashSet()) { it.npcId }

    /** The routine [npcId] keeps on [time]: the first one listed for it whose seasons, weekdays and [requiresFlag] match, or null. */
    fun routineFor(npcId: Int, time: ClockTime, isFlagSet: (String) -> Boolean = { true }): NpcRoutine? =
        routines.firstOrNull {
            it.npcId == npcId && it.appliesOn(time) && (it.requiresFlag.isBlank() || isFlagSet(it.requiresFlag))
        }

    companion object {
        const val MAX_ROUTINES = 256
        const val MAX_STOPS = 32
        const val MAX_STUCK_TICKS = 72_000
        const val MAX_PATH_NODES = 65_536
    }
}

/**
 * One routine of an NPC. [seasons] (names from `clock.seasons`), [weekdays] (1 to 7, counted from the first day of each
 * season) and [requiresFlag] (optional declared world flag that must be set) limit when it applies; empty means every day.
 * An NPC with several routines keeps the first that applies.
 */
@Serializable
data class NpcRoutine(
    val npcId: Int,
    val stops: List<NpcStop>,
    val seasons: List<String> = emptyList(),
    val weekdays: List<Int> = emptyList(),
    val requiresFlag: String = ""
) {
    fun appliesOn(time: ClockTime): Boolean =
        (seasons.isEmpty() || time.seasonName in seasons) && (weekdays.isEmpty() || weekdayOf(time) in weekdays)

    /** The stop in force at minute [minuteOfDay] (0 to 1439): the last one that has started, or the day's last one before the first. */
    fun stopAt(minuteOfDay: Int): NpcStop? {
        if (stops.isEmpty()) return null
        val sorted = stops.sortedBy { it.minuteOfDay }
        return sorted.lastOrNull { it.minuteOfDay <= minuteOfDay } ?: sorted.last()
    }

    companion object {
        /** 1 to 7: the day of the week, counted from the first day of each season. */
        fun weekdayOf(time: ClockTime): Int = (time.dayOfSeason - 1) % 7 + 1
    }
}

/** Where an NPC goes at [at] (24-hour `HH:MM`): a tile of a map, and optionally which way to face once there. */
@Serializable
data class NpcStop(
    val at: String,
    val mapId: Int,
    val x: Int,
    val y: Int,
    val facing: Direction? = null
) {
    /** [at] in minutes since midnight, or -1 when it is not a valid `HH:MM`. */
    val minuteOfDay: Int
        get() {
            val m = TIME.matchEntire(at) ?: return -1
            val h = m.groupValues[1].toInt()
            val min = m.groupValues[2].toInt()
            return if (h in 0..23 && min in 0..59) h * 60 + min else -1
        }

    companion object {
        private val TIME = Regex("^(\\d{1,2}):(\\d{2})$")

        /** The minute of the day at [timeOfDayPermille] (0 at midnight, 500 at noon). */
        fun minuteAt(timeOfDayPermille: Int): Int = (timeOfDayPermille.coerceIn(0, 999) * 1440) / 1000
    }
}

/**
 * The `relationships` section of `game.json`: friendship between characters and the villagers listed in [villagers]. Talking once
 * a day and giving gifts earn points; every [pointsPerHeart] points is a heart, up to [maxHearts]. Nothing is lost by staying away.
 */
@Serializable
data class RelationshipsDefinition(
    val villagers: List<VillagerDefinition> = emptyList(),
    val pointsPerHeart: Int = 250,
    val maxHearts: Int = 10,
    /** Points for the first talk of each in-game day. */
    val talkPoints: Int = 20,
    /** Gifts a character may give one villager per in-game day (0: no gifts). */
    val giftsPerDay: Int = 1,
    /** Gifts a character may give one villager per week of seven in-game days (0: no weekly limit). */
    val giftsPerWeek: Int = 2,
    val tastePoints: GiftTastePoints = GiftTastePoints(),
    /** A gift on the villager's birthday counts this percentage of its points. */
    val birthdayPercent: Int = 800
) {
    fun villager(npcId: Int): VillagerDefinition? = villagers.firstOrNull { it.npcId == npcId }

    val maxPoints: Int get() = pointsPerHeart * maxHearts

    fun heartsFor(points: Int): Int = if (pointsPerHeart <= 0) 0 else (points / pointsPerHeart).coerceIn(0, maxHearts)

    companion object {
        const val MAX_VILLAGERS = 256
        const val MAX_POINTS_PER_HEART = 100_000
        const val MAX_HEARTS = 100
        const val MAX_GIFTS = 100
        const val MAX_TASTE_POINTS = 100_000
        const val MAX_BIRTHDAY_PERCENT = 10_000
        const val MAX_TASTE_ITEMS = 512
    }
}

/** Points a gift of each taste is worth (negative takes points away). */
@Serializable
data class GiftTastePoints(
    val loved: Int = 80,
    val liked: Int = 45,
    val neutral: Int = 20,
    val disliked: Int = -20,
    val hated: Int = -40
) {
    fun of(taste: GiftTaste): Int = when (taste) {
        GiftTaste.LOVED -> loved
        GiftTaste.LIKED -> liked
        GiftTaste.NEUTRAL -> neutral
        GiftTaste.DISLIKED -> disliked
        GiftTaste.HATED -> hated
    }
}

@Serializable
enum class GiftTaste { LOVED, LIKED, NEUTRAL, DISLIKED, HATED }

/**
 * One villager's tastes: item ids it loves, likes, dislikes and hates; any other item is [otherwise]. [birthdaySeason] (a name
 * from `clock.seasons`) and [birthdayDay] (day of that season) mark its birthday; leave them out for none.
 */
@Serializable
data class VillagerDefinition(
    val npcId: Int,
    val loved: List<Int> = emptyList(),
    val liked: List<Int> = emptyList(),
    val disliked: List<Int> = emptyList(),
    val hated: List<Int> = emptyList(),
    val otherwise: GiftTaste = GiftTaste.NEUTRAL,
    val birthdaySeason: String = "",
    val birthdayDay: Int = 0
) {
    fun tasteOf(itemId: Int): GiftTaste = when (itemId) {
        in loved -> GiftTaste.LOVED
        in liked -> GiftTaste.LIKED
        in hated -> GiftTaste.HATED
        in disliked -> GiftTaste.DISLIKED
        else -> otherwise
    }

    fun isBirthday(time: ClockTime?): Boolean =
        time != null && birthdayDay > 0 && birthdaySeason == time.seasonName && birthdayDay == time.dayOfSeason
}

/**
 * A character's friendship with one villager, kept on the character. Days are the clock's day numbers (`ClockTime.day`, or the
 * day of the world tick without a clock); the week is the day divided by seven.
 */
@Serializable
data class Friendship(
    val points: Int = 0,
    val talkedDay: Long = -1L,
    val giftDay: Long = -1L,
    val giftsToday: Int = 0,
    val giftWeek: Long = -1L,
    val giftsThisWeek: Int = 0
) {
    fun talkedOn(day: Long): Boolean = talkedDay == day
    fun giftsOn(day: Long): Int = if (giftDay == day) giftsToday else 0
    fun giftsInWeek(week: Long): Int = if (giftWeek == week) giftsThisWeek else 0
}
