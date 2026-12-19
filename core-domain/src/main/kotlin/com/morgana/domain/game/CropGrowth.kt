package com.morgana.domain.game

/**
 * How a crop grows, as pure functions of the tick (ADR 0019). Nothing is ticked: what a crop is doing is kept in its soil's
 * world-object data at the last change (planting, watering, harvesting a regrowing crop) and everything later is derived.
 *
 * Growth is counted in points: 100 a tick unwatered (0 if the crop [CropDefinition.needsWater]) and
 * [CropDefinition.waterGrowthPercent] a tick while watered. A change *banks* the points earned so far, then works out, once, the
 * tick each stage begins ([KEY_STAGES]) and the tick the crop withers ([KEY_WITHER_AT]). Both are absolute ticks of the world
 * (`effectiveWorldTick`), so the server, a replay and the client read the current stage with a lookup and agree.
 *
 * The data keys are part of the wire format: clients read [KEY_CROP], [KEY_STAGES], [KEY_WITHER_AT] and [KEY_WATERED_UNTIL].
 */
object CropGrowth {
    /** The crop id; absent on empty soil. */
    const val KEY_CROP = "crop"

    /** The tick it was planted. */
    const val KEY_PLANTED = "planted"

    /** Growth points earned up to [KEY_BANKED_AT]. */
    const val KEY_BANKED = "banked"
    const val KEY_BANKED_AT = "bankedAt"

    /** The tick the current watering runs out (also kept on empty soil, so a seed sown in watered soil starts watered). */
    const val KEY_WATERED_UNTIL = "wateredUntil"

    /** The tick of planting or the last watering; [CropDefinition.witherAfterTicks] counts from it or from the end of that watering, whichever is later. */
    const val KEY_LAST_CARE = "lastCare"

    /** Comma-separated ticks on which each stage begins, one per stage; a stage it will never reach is left off the end. */
    const val KEY_STAGES = "stages"

    /** The tick it withers; absent when it never will. */
    const val KEY_WITHER_AT = "witherAt"

    /** Optional active fertilizer id applied to this soil tile. */
    const val KEY_FERTILIZER = "fertilizer"

    /** What a crop's soil holds right now. */
    data class State(val stage: Int, val ripe: Boolean, val withered: Boolean, val wateredNow: Boolean, val nextStageTick: Long?)

    /** The soil data for [crop] planted at [now] in soil that held [soil] (its watering and fertilizer are kept). */
    fun plant(
        crop: CropDefinition,
        soil: Map<String, String>,
        now: Long,
        clock: WorldClock?,
        ignoreSeasons: Boolean = false,
        speedBonusPercent: Int = 0
    ): Map<String, String> {
        val base = soil - CROP_KEYS
        return schedule(
            crop,
            base + mapOf(KEY_CROP to crop.id, KEY_PLANTED to now.toString(), KEY_LAST_CARE to now.toString()),
            0L,
            now,
            clock,
            ignoreSeasons,
            speedBonusPercent
        )
    }

    /** The data after watering at [now] for [ticks]. Works on empty soil too. */
    fun water(
        crop: CropDefinition?,
        data: Map<String, String>,
        now: Long,
        ticks: Long,
        clock: WorldClock?,
        ignoreSeasons: Boolean = false,
        speedBonusPercent: Int = 0
    ): Map<String, String> {
        val watered = data + (KEY_WATERED_UNTIL to (now + ticks).toString())
        if (crop == null) return watered
        val earned = pointsAt(crop, data, now, speedBonusPercent)
        return schedule(crop, watered + (KEY_LAST_CARE to now.toString()), earned, now, clock, ignoreSeasons, speedBonusPercent)
    }

    /** Applies [fertilizerId] to empty or planted soil and reschedules growth with [newSpeedBonusPercent]. */
    fun fertilize(
        crop: CropDefinition?,
        data: Map<String, String>,
        fertilizerId: String,
        newSpeedBonusPercent: Int,
        now: Long,
        clock: WorldClock?,
        ignoreSeasons: Boolean = false,
        oldSpeedBonusPercent: Int = 0
    ): Map<String, String> {
        val next = data + (KEY_FERTILIZER to fertilizerId)
        if (crop == null) return next
        val earned = pointsAt(crop, data, now, oldSpeedBonusPercent)
        return schedule(crop, next, earned, now, clock, ignoreSeasons, newSpeedBonusPercent)
    }

    /** The data after a harvest at [now]: back to [CropDefinition.regrowToStage], or empty soil (watering kept, fertilizer cleared). */
    fun harvested(
        crop: CropDefinition,
        data: Map<String, String>,
        now: Long,
        clock: WorldClock?,
        ignoreSeasons: Boolean = false,
        speedBonusPercent: Int = 0
    ): Map<String, String> {
        if (crop.regrowToStage < 0) return data - CROP_KEYS - KEY_FERTILIZER
        return schedule(
            crop,
            data + (KEY_LAST_CARE to now.toString()),
            crop.pointsToReach(crop.regrowToStage),
            now,
            clock,
            ignoreSeasons,
            speedBonusPercent
        )
    }

    /** Empty soil, keeping its watering. */
    fun cleared(data: Map<String, String>): Map<String, String> = data - CROP_KEYS - KEY_FERTILIZER

    /** The crop's state at [now], from its data alone. */
    fun state(crop: CropDefinition, data: Map<String, String>, now: Long): State {
        val starts = stageStarts(data)
        val stage = (starts.indexOfLast { it <= now }).coerceAtLeast(0)
        val witherAt = data[KEY_WITHER_AT]?.toLongOrNull()
        return State(
            stage = stage,
            ripe = stage >= crop.ripeStage,
            withered = witherAt != null && now >= witherAt,
            wateredNow = (data[KEY_WATERED_UNTIL]?.toLongOrNull() ?: Long.MIN_VALUE) > now,
            nextStageTick = starts.getOrNull(stage + 1)
        )
    }

    fun stageStarts(data: Map<String, String>): List<Long> =
        data[KEY_STAGES]?.split(',')?.mapNotNull { it.trim().toLongOrNull() }.orEmpty()

    /** Growth points earned by [now], from the last bank, capped at ripe. */
    fun pointsAt(crop: CropDefinition, data: Map<String, String>, now: Long, speedBonusPercent: Int = 0): Long {
        val banked = data[KEY_BANKED]?.toLongOrNull() ?: 0L
        val from = data[KEY_BANKED_AT]?.toLongOrNull() ?: now
        val span = (now - from).coerceAtLeast(0L)
        val wateredSpan = ((data[KEY_WATERED_UNTIL]?.toLongOrNull() ?: from) - from).coerceIn(0L, span)
        val earned = banked + wateredSpan * wateredRate(crop, speedBonusPercent) + (span - wateredSpan) * dryRate(crop, speedBonusPercent)
        return earned.coerceAtMost(crop.pointsToReach(crop.ripeStage))
    }

    /** Banks [points] at [now] and writes when each stage begins and when the crop withers. */
    private fun schedule(
        crop: CropDefinition,
        data: Map<String, String>,
        points: Long,
        now: Long,
        clock: WorldClock?,
        ignoreSeasons: Boolean = false,
        speedBonusPercent: Int = 0
    ): Map<String, String> {
        val wateredUntil = data[KEY_WATERED_UNTIL]?.toLongOrNull() ?: now
        val starts = mutableListOf<Long>()
        for (stage in crop.stages.indices) {
            val tick = tickReaching(crop, crop.pointsToReach(stage), points, now, wateredUntil, speedBonusPercent) ?: break
            starts += tick
        }
        val ripeAt = starts.getOrNull(crop.ripeStage)
        // The neglect clock starts when the last watering runs out (or at planting, if it was never watered).
        val lastCare = maxOf(data[KEY_LAST_CARE]?.toLongOrNull() ?: now, wateredUntil)
        val careWither = if (crop.witherAfterTicks > 0) (lastCare + crop.witherAfterTicks).takeIf { ripeAt == null || it < ripeAt } else null
        val witherAt = listOfNotNull(careWither, if (ignoreSeasons) null else seasonWither(crop, now, clock)).minOrNull()
        val out = data + mapOf(KEY_BANKED to points.toString(), KEY_BANKED_AT to now.toString(), KEY_STAGES to starts.joinToString(","))
        return if (witherAt == null) out - KEY_WITHER_AT else out + (KEY_WITHER_AT to witherAt.toString())
    }

    /** The first tick on which the points reach [target], or null if they never will (a dry crop that needs water). */
    private fun tickReaching(crop: CropDefinition, target: Long, points: Long, now: Long, wateredUntil: Long, speedBonusPercent: Int = 0): Long? {
        if (points >= target) return now
        val wetTicks = (wateredUntil - now).coerceAtLeast(0L)
        val wet = wateredRate(crop, speedBonusPercent)
        val wetGain = wetTicks * wet
        if (points + wetGain >= target) return now + ceilDiv(target - points, wet)
        val dry = dryRate(crop, speedBonusPercent)
        if (dry == 0L) return null
        return now + wetTicks + ceilDiv(target - points - wetGain, dry)
    }

    /** The start of the first season after [now] (or [now] itself) that the crop does not grow in, when seasons wither it. */
    fun seasonWither(crop: CropDefinition, now: Long, clock: WorldClock?): Long? {
        if (clock == null || crop.seasons.isEmpty() || crop.outOfSeason != OutOfSeason.WITHER) return null
        val seasons = clock.definition.seasons
        if (seasons.none { it !in crop.seasons }) return null
        if (clock.at(now).seasonName !in crop.seasons) return now
        var start = clock.seasonStartTick(now)
        repeat(seasons.size) {
            start += clock.seasonLengthTicks
            if (clock.at(start).seasonName !in crop.seasons) return start
        }
        return null
    }

    /** Whether [crop] may be planted at [now]. */
    fun inSeason(crop: CropDefinition, now: Long, clock: WorldClock?): Boolean =
        clock == null || crop.seasons.isEmpty() || clock.at(now).seasonName in crop.seasons

    private fun scaleRate(base: Long, speedBonusPercent: Int): Long =
        if (base <= 0L) 0L else ((base * (100L + speedBonusPercent.coerceAtLeast(0).toLong())) / 100L).coerceAtLeast(1L)

    private fun wateredRate(crop: CropDefinition, speedBonusPercent: Int = 0): Long =
        scaleRate(crop.waterGrowthPercent.toLong(), speedBonusPercent)

    private fun dryRate(crop: CropDefinition, speedBonusPercent: Int = 0): Long =
        scaleRate(if (crop.needsWater) 0L else 100L, speedBonusPercent)
    private fun ceilDiv(a: Long, b: Long): Long = (a + b - 1) / b

    private val CROP_KEYS = setOf(KEY_CROP, KEY_PLANTED, KEY_BANKED, KEY_BANKED_AT, KEY_LAST_CARE, KEY_STAGES, KEY_WITHER_AT)
}
