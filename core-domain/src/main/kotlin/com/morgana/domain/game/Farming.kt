package com.morgana.domain.game

import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable

/**
 * The `farming` section of `game.json` (ADR 0019): where the ground can be tilled, which items till and water it, and the crops
 * that grow there. Tilling places a world object of [soilKind] (a non-blocking kind of `worldObjects`); a crop lives in that
 * object's data, so it is saved, replayed and claimed like any other world object. Every number here is the game's to choose.
 */
@Serializable
data class FarmingDefinition(
    /** The `worldObjects` kind a hoe places. It must exist and must not block movement. */
    val soilKind: String,
    /** Items that till the ground when carried or equipped (a hoe). Empty means nothing can till. */
    val tillToolItemIds: List<Int> = emptyList(),
    /** Items that water soil when carried or equipped (a watering can). Empty means crops are never watered. */
    val waterToolItemIds: List<Int> = emptyList(),
    /** Maps on which the ground may be tilled; empty means every map. */
    val tillableMapIds: List<Int> = emptyList(),
    /**
     * Tileset tags (`data/tilesets`) the ground tile must carry to be tilled (`soil`, `grass`). Empty means any ground tile with
     * no attribute on it, which suits a game whose tillable maps are farmland throughout.
     */
    val tillableTileTags: List<String> = emptyList(),
    /** Maps where crops ignore seasonal planting and withering rules (e.g. a greenhouse interior). */
    val greenhouseMapIds: List<Int> = emptyList(),
    /** Tileset tags on the `GROUND` layer that act as a greenhouse, letting crops grow year-round on that tile. */
    val greenhouseTileTags: List<String> = emptyList(),
    /** How long one watering lasts, in ticks; 0 means one day of the game's `clock` (or [DEFAULT_WATERED_TICKS] without one). */
    val wateredForTicks: Long = 0L,
    /** Whether a character who may not work a tile (someone else's claim) may still water it: neighbours helping out. */
    val anyoneMayWater: Boolean = true,
    /** Optional base lifeskill id (from `lifeskillMastery.lifeskills`) advanced on each crop harvest. */
    val lifeskillId: String = "",
    val crops: List<CropDefinition> = emptyList()
) {
    fun crop(id: String): CropDefinition? = crops.firstOrNull { it.id == id }

    fun cropForSeed(itemId: Int): CropDefinition? = crops.firstOrNull { it.seedItemId == itemId }

    /** The length of one watering for a game whose clock is [clock]. */
    fun wateredTicks(clock: ClockDefinition?): Long = when {
        wateredForTicks > 0 -> wateredForTicks
        clock != null -> clock.dayLengthTicks.toLong()
        else -> DEFAULT_WATERED_TICKS
    }

    companion object {
        /** One watering without a clock: 20 minutes at 20 ticks a second. */
        const val DEFAULT_WATERED_TICKS = 24_000L
        const val MAX_CROPS = 256
        const val MAX_STAGES = 16
        const val MAX_TICKS = 100_000_000L
        const val MAX_YIELD = 999
        const val MAX_WATER_PERCENT = 1000
        const val MAX_TOOL_ITEMS = 32
        const val MAX_TAGS = 16
    }
}

/** One crop: the seed that plants it, how it grows, and what it gives. */
@Serializable
data class CropDefinition(
    /** Lower-case letters, digits and `_`, 1 to 32 characters. Unique. Kept in the soil's data while the crop grows. */
    val id: String,
    /** The name shown to players; [id] when blank. */
    val name: String = "",
    /** The item that plants it. One seed plants one tile. */
    val seedItemId: Int,
    /** The item a harvest gives. */
    val produceItemId: Int,
    val minYield: Int = 1,
    val maxYield: Int = 1,
    /**
     * The stages in order. Each lasts [CropStage.durationTicks] of growth before the next; the **last stage is ripe** and its
     * duration is not used. At least two stages.
     */
    val stages: List<CropStage>,
    /** Season names (from `clock.seasons`) it may be planted and grow in; empty means all year. */
    val seasons: List<String> = emptyList(),
    /** What a season outside [seasons] does to it. */
    val outOfSeason: OutOfSeason = OutOfSeason.WITHER,
    /** Growth while watered, as a percentage of unwatered growth: 100 means watering changes nothing, 150 grows half again as fast. */
    val waterGrowthPercent: Int = 100,
    /** When true it grows only while watered. */
    val needsWater: Boolean = false,
    /** It withers if this many ticks pass after planting, or after its last watering runs out, before it is ripe; 0 means never. */
    val witherAfterTicks: Long = 0L,
    /** The stage a harvest sets it back to (it keeps producing, like a bush); -1 means a harvest clears the soil. */
    val regrowToStage: Int = -1,
    /** Experience a harvest gives. */
    val xpReward: Long = 0L,
    /** How a withered crop looks; null draws its current stage. */
    val witheredSprite: TileSprite? = null
) {
    val displayName: String get() = name.ifBlank { id }

    /** Growth points (ticks x 100) needed to reach stage [index]. */
    fun pointsToReach(index: Int): Long = stages.take(index.coerceIn(0, stages.size)).sumOf { it.durationTicks } * 100L

    val ripeStage: Int get() = stages.size - 1

    companion object {
        val ID_PATTERN = Regex("[a-z0-9_]{1,32}")
    }
}

/** One stage of a crop and how it looks. */
@Serializable
data class CropStage(
    val name: String = "",
    /** Ticks of (unwatered) growth this stage lasts. Ignored for the last, ripe stage. */
    val durationTicks: Long = 0L,
    val tilesetId: Int = 0,
    val tileX: Int = 0,
    val tileY: Int = 0
)

/** A tile of a tileset sheet. */
@Serializable
data class TileSprite(val tilesetId: Int = 0, val tileX: Int = 0, val tileY: Int = 0)

@Serializable
enum class OutOfSeason {
    /** The crop withers when a season it does not grow in begins. */
    @SerialName("wither") WITHER,

    /** Seasons do not affect it once it is planted. */
    @SerialName("ignore") IGNORE
}
