package com.morgana.domain.game

import com.morgana.domain.onboarding.OnboardingConfig
import com.morgana.domain.onboarding.OnboardingDefaults
import com.morgana.domain.onboarding.TipDefinition
import com.morgana.domain.onboarding.TipTrigger
import com.morgana.domain.item.AffixStat
import com.morgana.domain.item.EquipmentSlot
import com.morgana.domain.item.Inventory
import com.morgana.domain.item.LootRules
import com.morgana.domain.script.ScriptCapability


internal fun GameDefinitionValidator.checkFarming(definition: GameDefinition, error: (String, String) -> Unit) {
    val f = definition.farming ?: return
    val soil = definition.worldObjects?.kind(f.soilKind)
    if (soil == null) error("/farming/soilKind", "'${f.soilKind}' is not one of worldObjects.kinds")
    else {
        if (soil.blocksMovement) error("/farming/soilKind", "'${f.soilKind}' blocks movement; soil must be walked over")
        if (soil.widthTiles != 1 || soil.heightTiles != 1) error("/farming/soilKind", "'${f.soilKind}' must be 1x1 tiles for farming")
    }
    if (definition.territory?.claimKind(f.soilKind) != null) error("/farming/soilKind", "'${f.soilKind}' is a claim kind")
    for ((field, ids) in listOf("tillToolItemIds" to f.tillToolItemIds, "waterToolItemIds" to f.waterToolItemIds)) {
        if (ids.size > FarmingDefinition.MAX_TOOL_ITEMS || ids.any { it <= 0 }) error("/farming/$field", "at most ${FarmingDefinition.MAX_TOOL_ITEMS} item ids of 1 or more")
    }
    if (f.tillableMapIds.any { it <= 0 }) error("/farming/tillableMapIds", "map ids are 1 or more")
    if (f.tillableTileTags.size > FarmingDefinition.MAX_TAGS || f.tillableTileTags.any { !com.morgana.domain.map.TilesetDefinition.NAME_PATTERN.matches(it) }) {
        error("/farming/tillableTileTags", "at most ${FarmingDefinition.MAX_TAGS} tags of lower-case letters, digits or _")
    }
    if (f.greenhouseMapIds.any { it <= 0 }) error("/farming/greenhouseMapIds", "map ids are 1 or more")
    if (f.greenhouseTileTags.size > FarmingDefinition.MAX_TAGS || f.greenhouseTileTags.any { !com.morgana.domain.map.TilesetDefinition.NAME_PATTERN.matches(it) }) {
        error("/farming/greenhouseTileTags", "at most ${FarmingDefinition.MAX_TAGS} tags of lower-case letters, digits or _")
    }
    if (f.rainWaterCheckIntervalTicks < 1) error("/farming/rainWaterCheckIntervalTicks", "must be 1 or more")
    if (f.wateringCanCapacity !in 0..FarmingDefinition.MAX_CAN_CAPACITY) error("/farming/wateringCanCapacity", "must be 0 to ${FarmingDefinition.MAX_CAN_CAPACITY}")
    if (f.waterRefillTileTags.size > FarmingDefinition.MAX_TAGS || f.waterRefillTileTags.any { !com.morgana.domain.map.TilesetDefinition.NAME_PATTERN.matches(it) }) {
        error("/farming/waterRefillTileTags", "at most ${FarmingDefinition.MAX_TAGS} tags of lower-case letters, digits or _")
    }
    if (f.fertilizers.size > FarmingDefinition.MAX_FERTILIZERS) error("/farming/fertilizers", "at most ${FarmingDefinition.MAX_FERTILIZERS} fertilizers")
    f.fertilizers.forEachIndexed { i, fert ->
        val at = "/farming/fertilizers/$i"
        if (!CropDefinition.ID_PATTERN.matches(fert.id)) error("$at/id", "must be 1 to 32 characters: lower-case letters, digits or _")
        if (f.fertilizers.indexOfFirst { it.id == fert.id } != i) error("$at/id", "fertilizer id '${fert.id}' is used twice")
        if (fert.itemId <= 0) error("$at/itemId", "must be an item id of 1 or more")
        if (fert.speedBonusPercent !in 0..300) error("$at/speedBonusPercent", "must be 0 to 300")
        if (fert.qualityBonusPercent !in 0..100) error("$at/qualityBonusPercent", "must be 0 to 100")
        if (fert.yieldBonus !in 0..10) error("$at/yieldBonus", "must be 0 to 10")
    }
    if (f.wateredForTicks !in 0..FarmingDefinition.MAX_TICKS) error("/farming/wateredForTicks", "must be 0 to ${FarmingDefinition.MAX_TICKS} (got ${f.wateredForTicks})")
    if (f.lifeskillId.isNotBlank() && !CropDefinition.ID_PATTERN.matches(f.lifeskillId)) {
        error("/farming/lifeskillId", "must be 1 to 32 characters: lower-case letters, digits or _")
    }
    if (f.crops.size > FarmingDefinition.MAX_CROPS) error("/farming/crops", "has ${f.crops.size} crops; the limit is ${FarmingDefinition.MAX_CROPS}")
    val seasonNames = definition.clock?.seasons?.toSet()
    f.crops.forEachIndexed { i, c ->
        val at = "/farming/crops/$i"
        if (!CropDefinition.ID_PATTERN.matches(c.id)) error("$at/id", "must be 1 to 32 characters: lower-case letters, digits or _")
        if (f.crops.indexOfFirst { it.id == c.id } != i) error("$at/id", "crop id '${c.id}' is used twice")
        if (c.name.length > 40) error("$at/name", "must be at most 40 characters")
        if (c.seedItemId <= 0) error("$at/seedItemId", "must be an item id of 1 or more")
        else if (f.crops.indexOfFirst { it.seedItemId == c.seedItemId } != i) error("$at/seedItemId", "item ${c.seedItemId} already plants another crop")
        if (c.produceItemId <= 0) error("$at/produceItemId", "must be an item id of 1 or more")
        if (c.silverProduceItemId < 0) error("$at/silverProduceItemId", "must be 0 or more")
        if (c.goldProduceItemId < 0) error("$at/goldProduceItemId", "must be 0 or more")
        if (c.silverChancePercent !in 0..100) error("$at/silverChancePercent", "must be 0 to 100")
        if (c.goldChancePercent !in 0..100) error("$at/goldChancePercent", "must be 0 to 100")
        if (c.minYield !in 0..FarmingDefinition.MAX_YIELD || c.maxYield !in c.minYield..FarmingDefinition.MAX_YIELD) {
            error("$at/minYield", "0 <= minYield <= maxYield <= ${FarmingDefinition.MAX_YIELD} must hold")
        }
        if (c.stages.size !in 2..FarmingDefinition.MAX_STAGES) error("$at/stages", "must list 2 to ${FarmingDefinition.MAX_STAGES} stages; the last is ripe")
        c.stages.forEachIndexed { j, st ->
            val last = j == c.stages.size - 1
            if (!last && st.durationTicks !in 1..FarmingDefinition.MAX_TICKS) error("$at/stages/$j/durationTicks", "must be 1 to ${FarmingDefinition.MAX_TICKS} (got ${st.durationTicks})")
            if (st.name.length > 40) error("$at/stages/$j/name", "must be at most 40 characters")
            if (st.tilesetId < 0 || st.tileX < 0 || st.tileY < 0) error("$at/stages/$j", "tilesetId, tileX and tileY are 0 or more")
        }
        if (c.seasons.isNotEmpty()) {
            if (seasonNames == null) error("$at/seasons", "needs a clock in game.json to have seasons")
            else c.seasons.filter { it !in seasonNames }.forEach { error("$at/seasons", "'$it' is not one of clock.seasons") }
        }
        if (c.waterGrowthPercent !in 1..FarmingDefinition.MAX_WATER_PERCENT) error("$at/waterGrowthPercent", "must be 1 to ${FarmingDefinition.MAX_WATER_PERCENT} (got ${c.waterGrowthPercent})")
        if (c.witherAfterTicks !in 0..FarmingDefinition.MAX_TICKS) error("$at/witherAfterTicks", "must be 0 to ${FarmingDefinition.MAX_TICKS} (got ${c.witherAfterTicks})")
        if (c.regrowToStage < -1 || c.regrowToStage >= c.stages.size - 1) error("$at/regrowToStage", "must be -1 (no regrowth) or a stage before the ripe one")
        if (c.xpReward < 0) error("$at/xpReward", "must be 0 or more")
        c.witheredSprite?.let { if (it.tilesetId < 0 || it.tileX < 0 || it.tileY < 0) error("$at/witheredSprite", "tilesetId, tileX and tileY are 0 or more") }
    }
}

internal fun GameDefinitionValidator.checkHousing(definition: GameDefinition, error: (String, String) -> Unit) {
    val h = definition.housing ?: return
    if (h.tiers.size > HousingDefinition.MAX_TIERS) {
        error("/housing/tiers", "has ${h.tiers.size} tiers; the limit is ${HousingDefinition.MAX_TIERS}")
    }
    val seenTiers = HashSet<Int>()
    h.tiers.forEachIndexed { i, t ->
        val at = "/housing/tiers/$i"
        if (t.tier < 1) error("$at/tier", "must be 1 or more (got ${t.tier})")
        if (!seenTiers.add(t.tier)) error("$at/tier", "tier ${t.tier} is declared twice")
        if (t.name.isBlank() || t.name.length > 40) error("$at/name", "must be 1 to 40 characters")
        if (t.templateMapId <= 0) error("$at/templateMapId", "must be a map id of 1 or more")
        if (t.entryX < 0 || t.entryY < 0) error("$at/entryX", "entry coordinates must be 0 or more")
        if (t.maxObjects !in 0..HousingDefinition.MAX_OBJECTS) {
            error("$at/maxObjects", "must be 0 to ${HousingDefinition.MAX_OBJECTS} (got ${t.maxObjects})")
        }
    }
    val wo = definition.worldObjects
    h.furnitureKinds.forEachIndexed { i, kindId ->
        if (wo?.kind(kindId) == null) {
            error("/housing/furnitureKinds/$i", "'$kindId' is not one of worldObjects.kinds")
        }
    }
}

internal fun GameDefinitionValidator.checkWorldObjects(definition: GameDefinition, error: (String, String) -> Unit) {
    val w = definition.worldObjects ?: return
    if (w.maxPerMap !in 1..WorldObjectsDefinition.MAX_PER_MAP) error("/worldObjects/maxPerMap", "must be 1 to ${WorldObjectsDefinition.MAX_PER_MAP} (got ${w.maxPerMap})")
    if (w.kinds.size > WorldObjectsDefinition.MAX_KINDS) error("/worldObjects/kinds", "has ${w.kinds.size} kinds; the limit is ${WorldObjectsDefinition.MAX_KINDS}")
    if (w.siegeWeaponTypes.size > 16 || w.siegeWeaponTypes.any { it.isBlank() || it.length > 32 }) error("/worldObjects/siegeWeaponTypes", "at most 16 weapon types of 1 to 32 characters")
    w.kinds.forEachIndexed { i, k ->
        val at = "/worldObjects/kinds/$i"
        if (!WorldObjectKind.ID_PATTERN.matches(k.id)) error("$at/id", "must be 1 to 32 characters: lower-case letters, digits or _")
        if (w.kinds.indexOfFirst { it.id == k.id } != i) error("$at/id", "kind id '${k.id}' is used twice")
        if (k.name.length > 40) error("$at/name", "must be at most 40 characters")
        if (k.maxHp !in 1..WorldObjectKind.MAX_HP) error("$at/maxHp", "must be 1 to ${WorldObjectKind.MAX_HP} (got ${k.maxHp})")
        for ((field, value) in listOf("weaponDamagePercent" to k.weaponDamagePercent, "siegeDamagePercent" to k.siegeDamagePercent)) {
            if (value !in 1..WorldObjectKind.MAX_DAMAGE_PERCENT) error("$at/$field", "must be 1 to ${WorldObjectKind.MAX_DAMAGE_PERCENT} (got $value)")
        }
        if (k.tags.size > 16 || k.tags.any { it.isBlank() || it.length > 24 }) error("$at/tags", "at most 16 tags of 1 to 24 characters")
        if (k.looks.size > WorldObjectKind.MAX_LOOKS) error("$at/looks", "has ${k.looks.size} looks; the limit is ${WorldObjectKind.MAX_LOOKS}")
        k.looks.forEachIndexed { j, look ->
            val lookAt = "$at/looks/$j"
            if (!WorldObjectKind.ID_PATTERN.matches(look.id)) error("$lookAt/id", "must be 1 to 32 characters: lower-case letters, digits or _")
            if (k.looks.indexOfFirst { it.id == look.id } != j) error("$lookAt/id", "look id '${look.id}' is used twice in kind '${k.id}'")
            if (look.spriteTilesetId < 0 || look.spriteTileX < 0 || look.spriteTileY < 0) error(lookAt, "the tileset and tile must be 0 or more")
        }
        if (k.widthTiles !in 1..WorldObjectKind.MAX_FOOTPRINT_TILES) error("$at/widthTiles", "must be 1 to ${WorldObjectKind.MAX_FOOTPRINT_TILES} (got ${k.widthTiles})")
        if (k.heightTiles !in 1..WorldObjectKind.MAX_FOOTPRINT_TILES) error("$at/heightTiles", "must be 1 to ${WorldObjectKind.MAX_FOOTPRINT_TILES} (got ${k.heightTiles})")
        if (k.tickIntervalTicks !in 0..WorldObjectKind.MAX_TICK_INTERVAL) error("$at/tickIntervalTicks", "must be 0 to ${WorldObjectKind.MAX_TICK_INTERVAL} (got ${k.tickIntervalTicks})")
        k.behavior?.let { b ->
            val ba = "$at/behavior"
            if (b.kind !in WorldObjectBehaviorKind.ALL) error("$ba/kind", "'${b.kind}' must be one of ${WorldObjectBehaviorKind.ALL.sorted().joinToString()}")
            if (b.rangeTiles !in 1..32) error("$ba/rangeTiles", "must be 1 to 32 (got ${b.rangeTiles})")
            if (b.damage !in 1..100_000) error("$ba/damage", "must be 1 to 100000 (got ${b.damage})")
            if (b.amount !in -100_000..100_000) error("$ba/amount", "must be -100000 to 100000 (got ${b.amount})")
            if (b.target !in WorldObjectBehaviorTarget.ALL) error("$ba/target", "'${b.target}' must be one of ${WorldObjectBehaviorTarget.ALL.sorted().joinToString()}")
            if (b.animationId < 0) error("$ba/animationId", "must be 0 or more")
            if (b.outputKey.isBlank() || b.outputKey.length > 32) error("$ba/outputKey", "must be 1 to 32 characters")
            if (b.outputAmount !in 1..100_000) error("$ba/outputAmount", "must be 1 to 100000 (got ${b.outputAmount})")
            if (b.outputCap !in 1..1_000_000) error("$ba/outputCap", "must be 1 to 1000000 (got ${b.outputCap})")
        }
    }
}

internal fun GameDefinitionValidator.checkClassPassives(definition: GameDefinition, error: (String, String) -> Unit) {
    val vitalIds = definition.vitals.map { it.id }.toSet()
    for ((classId, p) in definition.classPassives) {
        val at = "/classPassives/$classId"
        if (classId <= 0) error(at, "class ids are 1 or more")
        fun percent(field: String, value: Int) {
            if (value !in ClassPassive.MIN_PERCENT..ClassPassive.MAX_PERCENT) error("$at/$field", "must be ${ClassPassive.MIN_PERCENT} to ${ClassPassive.MAX_PERCENT} (got $value)")
        }
        percent("damagePercent", p.damagePercent)
        percent("armorPercent", p.armorPercent)
        percent("healingPercent", p.healingPercent)
        percent("moveSpeedPercent", p.moveSpeedPercent)
        for ((vital, value) in p.vitalMaxPercent) {
            if (vital !in vitalIds) error("$at/vitalMaxPercent/$vital", "is not a vital of this game")
            percent("vitalMaxPercent/$vital", value)
        }
    }
}

internal fun GameDefinitionValidator.checkTuning(definition: GameDefinition, error: (String, String) -> Unit) {
    val t = definition.tuning ?: return
    fun range(field: String, value: Int, min: Int, max: Int) {
        if (value !in min..max) error("/tuning/$field", "must be $min to $max (got $value)")
    }
    range("harvestCooldownTicks", t.harvestCooldownTicks, 0, GameplayTuning.MAX_HARVEST_COOLDOWN_TICKS)
    range("shopRangeTiles", t.shopRangeTiles, 1, GameplayTuning.MAX_RANGE_TILES)
    range("pickupRangeTiles", t.pickupRangeTiles, 1, GameplayTuning.MAX_RANGE_TILES)
    range("unarmedDamage", t.unarmedDamage, 0, GameplayTuning.MAX_DAMAGE)
    range("plusWeaponDamage", t.plusWeaponDamage, 0, GameplayTuning.MAX_DAMAGE)
    range("plusArmorDefense", t.plusArmorDefense, 0, GameplayTuning.MAX_DAMAGE)
    range("plusRingHp", t.plusRingHp, 0, GameplayTuning.MAX_DAMAGE)
    range("plusPercentPerLevel", t.plusPercentPerLevel, 0, GameplayTuning.MAX_PLUS_PERCENT)
    range("plusMinPerLevel", t.plusMinPerLevel, 0, GameplayTuning.MAX_PLUS_PERCENT)
    range("gatherSweetSpotTicks", t.gatherSweetSpotTicks, 0, GameplayTuning.MAX_GATHER_SWEET_SPOT_TICKS)
    range("gatherSweetSpotPowerBonus", t.gatherSweetSpotPowerBonus, 0, GameplayTuning.MAX_GATHER_SWEET_SPOT_POWER_BONUS)
    range("gatherSweetSpotXpPercent", t.gatherSweetSpotXpPercent, 100, GameplayTuning.MAX_GATHER_SWEET_SPOT_XP_PERCENT)
    range("maxGuildMembers", t.maxGuildMembers, 1, GameplayTuning.MAX_GUILD_MEMBERS)
    range("maxPartySize", t.maxPartySize, 0, GameplayTuning.MAX_PARTY_SIZE)
    range("actionTargetRadiusPixels", t.actionTargetRadiusPixels, 0, GameplayTuning.MAX_TARGET_RADIUS_PIXELS)
    range("actionComboGraceTicks", t.actionComboGraceTicks, 0, GameplayTuning.MAX_ACTION_COMBO_GRACE_TICKS)
    range("maxFriends", t.maxFriends, 1, GameplayTuning.MAX_FRIENDS_LIMIT)
    range("maxIgnored", t.maxIgnored, 1, GameplayTuning.MAX_IGNORED_LIMIT)
    range("maxMailboxSize", t.maxMailboxSize, 1, GameplayTuning.MAX_MAILBOX_SIZE_LIMIT)
}

internal fun GameDefinitionValidator.checkSchedules(definition: GameDefinition, error: (String, String) -> Unit) {
    val schedules = definition.schedules
    if (schedules.size > ScheduleDefinition.MAX_SCHEDULES) error("/schedules", "has ${schedules.size} schedules; the limit is ${ScheduleDefinition.MAX_SCHEDULES}")
    schedules.forEachIndexed { i, def ->
        if (schedules.indexOfFirst { it.id == def.id } != i) error("/schedules/$i/id", "schedule id '${def.id}' is used twice")
        for ((field, message) in ScheduleRules.structureProblems(def)) error("/schedules/$i/$field", message)
    }
}

internal fun GameDefinitionValidator.checkWeather(definition: GameDefinition, error: (String, String) -> Unit) {
    val weather = definition.weather ?: return
    if (weather.zones.size > WeatherDefinition.MAX_ZONES) error("/weather/zones", "has ${weather.zones.size} zones; the limit is ${WeatherDefinition.MAX_ZONES}")
    weather.zones.forEachIndexed { i, z ->
        val at = "/weather/zones/$i"
        if (z.id < 0) error("$at/id", "must be 0 or more")
        if (weather.zones.indexOfFirst { it.id == z.id } != i) error("$at/id", "zone id ${z.id} is used twice")
        if (z.name.isBlank() || z.name.length > 40) error("$at/name", "must be 1 to 40 characters")
        if (z.periodTicks !in WeatherZone.MIN_PERIOD_TICKS..WeatherZone.MAX_PERIOD_TICKS) {
            error("$at/periodTicks", "must be between ${WeatherZone.MIN_PERIOD_TICKS} and ${WeatherZone.MAX_PERIOD_TICKS}")
        }
        if (z.states.isEmpty() || z.states.size > WeatherZone.MAX_STATES) error("$at/states", "must list 1 to ${WeatherZone.MAX_STATES} weather states")
        z.states.forEachIndexed { j, s ->
            if (s.weight !in 1..WeatherZone.MAX_WEIGHT) error("$at/states/$j/weight", "must be between 1 and ${WeatherZone.MAX_WEIGHT}")
            if (s.intensity !in 0f..1f) error("$at/states/$j/intensity", "must be between 0 and 1")
        }
    }
}

internal fun GameDefinitionValidator.checkOnboarding(definition: GameDefinition, error: (String, String) -> Unit) {
    val config = definition.onboarding ?: return
    if (config.tips.size > OnboardingConfig.MAX_TIPS) error("/onboarding/tips", "has ${config.tips.size} tips; the limit is ${OnboardingConfig.MAX_TIPS}")
    val builtIn = OnboardingDefaults.tips(definition).map { it.id }.toSet()
    val seen = HashSet<String>()
    config.tips.forEachIndexed { i, tip ->
        val at = "/onboarding/tips/$i"
        if (!TipDefinition.ID_PATTERN.matches(tip.id)) error("$at/id", "must be 1 to 40 letters, digits or underscores")
        else if (!seen.add(tip.id)) error("$at/id", "'${tip.id}' is used twice")
        if (tip.title.length > TipDefinition.MAX_TITLE) error("$at/title", "must be at most ${TipDefinition.MAX_TITLE} characters")
        if (tip.text.length > TipDefinition.MAX_TEXT) error("$at/text", "must be at most ${TipDefinition.MAX_TEXT} characters")
        // Blank text removes a built-in tip; for anything else it would be a tip that says nothing.
        if (tip.text.isBlank() && tip.id !in builtIn) error("$at/text", "is blank; blank text only removes a built-in tip, and '${tip.id}' is not one")
        if (tip.trigger == TipTrigger.LEVEL && tip.level !in 1..100000) error("$at/level", "a LEVEL tip needs a level of 1 or more")
    }
}

/** Every name in `hud` must resolve, so a typo is reported when the game loads and not as a silent blank on screen. */
internal fun GameDefinitionValidator.checkHud(definition: GameDefinition, error: (String, String) -> Unit) {
    val hud = definition.hud ?: return
    hud.hide.forEach { name ->
        if (name !in HudBuiltin.NAMES) error("/hud/hide", "unknown HUD piece '$name'; valid: ${HudBuiltin.NAMES.joinToString()}")
    }
    fun oneOf(pointer: String, value: String, allowed: List<String>) {
        if (value !in allowed) error(pointer, "'$value' must be one of ${allowed.joinToString()}")
    }
    fun size(pointer: String, value: Int, range: IntRange) {
        if (value !in range) error(pointer, "must be ${range.first} to ${range.last} (got $value)")
    }
    fun color(pointer: String, value: String) {
        if (value.isNotEmpty() && !GameDefinition.COLOR_PATTERN.matches(value)) error(pointer, "must look like #rrggbb")
    }
    fun source(pointer: String, value: String, required: Boolean = false) {
        if (value.isEmpty() && !required) return
        val parsed = HudSource.parse(value)
        when {
            parsed == null -> error(pointer, "'$value' is not a data source; use ${HudSource.PLAIN.joinToString()} or ${HudSource.NAMED.joinToString { "$it:<name>" }}")
            parsed.kind == "vital" && definition.vitals.none { it.id == parsed.name } -> error(pointer, "no vital '${parsed.name}'")
            parsed.kind == "attribute" && definition.attributes.none { it.id == parsed.name } -> error(pointer, "no attribute '${parsed.name}'")
            parsed.kind == "clock" && definition.clock == null -> error(pointer, "'$value' needs a clock section in game.json")
        }
    }
    fun condition(pointer: String, value: String) {
        if (value.isEmpty()) return
        val parsed = HudCondition.parse(value)
        if (parsed == null) {
            error(pointer, "'$value' is not a condition; use a source (such as var:ready) or a source compared with a number (such as var:link>=100, with ${HudCondition.OPERATORS.joinToString(" ")})")
            return
        }
        val name = if (parsed.source.name.isEmpty()) parsed.source.kind else "${parsed.source.kind}:${parsed.source.name}"
        source(pointer, name)
    }
    fun ids(list: String, values: List<String>) {
        values.forEachIndexed { i, id ->
            if (!GameDefinition.ID_PATTERN.matches(id)) error("/hud/$list/$i/id", "'$id' must be lowercase letters, digits and '_' and start with a letter")
            if (values.indexOf(id) != i) error("/hud/$list/$i/id", "'$id' is used twice")
        }
    }
    ids("panels", hud.panels.map { it.id })
    ids("readouts", hud.readouts.map { it.id })
    ids("buttons", hud.buttons.map { it.id })
    val panelIds = hud.panels.map { it.id }.toSet()

    hud.panels.forEachIndexed { i, p ->
        val at = "/hud/panels/$i"
        oneOf("$at/anchor", p.anchor, HudAnchor.ALL)
        oneOf("$at/direction", p.direction, HudFlow.ALL)
        oneOf("$at/showOn", p.showOn, HudPlatform.NAMES)
        size("$at/x", p.x, -4000..4000)
        size("$at/y", p.y, -4000..4000)
        size("$at/wrap", p.wrap, 0..1000)
        size("$at/spacing", p.spacing, 0..100)
    }
    hud.readouts.forEachIndexed { i, r ->
        val at = "/hud/readouts/$i"
        if (r.panel !in panelIds) error("$at/panel", "no panel '${r.panel}'")
        source("$at/source", r.source, required = true)
        source("$at/maxSource", r.maxSource)
        condition("$at/showWhen", r.showWhen)
        oneOf("$at/style", r.style, HudStyleName.ALL)
        val ownMax = r.source.startsWith("vital:") || r.source == "xp"
        if (r.style != HudStyleName.TEXT && !ownMax && r.max == null && r.maxSource.isEmpty()) {
            error("$at/max", "a ${r.style} of '${r.source}' needs 'max' or 'maxSource'")
        }
        r.max?.let { size("$at/max", it, 1..1_000_000_000) }
        if (r.label.length > 60) error("$at/label", "must be at most 60 characters")
        color("$at/color", r.color)
        size("$at/width", r.width, 8..2000)
        size("$at/height", r.height, 4..400)
        if (r.valueNames.isNotEmpty() && r.style != HudStyleName.TEXT) error("$at/valueNames", "only a text readout can show words for its value")
        if (r.valueNames.size > 50) error("$at/valueNames", "must have at most 50 entries")
        r.valueNames.forEachIndexed { n, name -> if (name.length > 40) error("$at/valueNames/$n", "must be at most 40 characters") }
    }
    val keys = HashSet<String>()
    hud.buttons.forEachIndexed { i, b ->
        val at = "/hud/buttons/$i"
        if (b.panel !in panelIds) error("$at/panel", "no panel '${b.panel}'")
        if (HudAction.parse(b.action) == null) {
            error("$at/action", "'${b.action}' is not an action; use command:/..., do:${HudAction.DO.joinToString("|")}, open:${HudAction.OPEN.joinToString("|")}, spell:<id>, item:<id>, hotbar:1-10 or input:${HudAction.INPUTS.joinToString("|")}")
        }
        if (b.key.isNotEmpty()) {
            val key = HudKeys.canonical(b.key)
            if (key == null) error("$at/key", "'${b.key}' is not a usable key (F1 and Esc belong to the engine)")
            else if (!keys.add(key)) error("$at/key", "'$key' is already used by another button")
        }
        if (b.label.length > 40) error("$at/label", "must be at most 40 characters")
        if (b.icon < 0) error("$at/icon", "must be 0 or an item icon id")
        source("$at/badge", b.badge)
        condition("$at/showWhen", b.showWhen)
        condition("$at/enableWhen", b.enableWhen)
        oneOf("$at/shape", b.shape, HudButtonShape.ALL)
        color("$at/color", b.color)
        size("$at/width", b.width, 24..2000)
        size("$at/height", b.height, 24..400)
    }
    // Hiding a way into the Menu must not leave a player unable to reach Settings and Log out.
    if (HudBuiltin.MENU_PIECES.any { hud.hides(it) }) {
        val everywhere = hud.panels.filter { it.showOn == HudPlatform.ALL }.map { it.id }.toSet()
        if (hud.buttons.none { it.action == "open:menu" && it.panel in everywhere && it.showWhen.isEmpty() && it.enableWhen.isEmpty() }) {
            error("/hud/hide", "hiding ${HudBuiltin.MENU_PIECES.joinToString(" or ")} needs a button with action 'open:menu' on a panel shown on all platforms, with no showWhen or enableWhen")
        }
    }
}

internal fun GameDefinitionValidator.checkSprites(definition: GameDefinition, error: (String, String) -> Unit) {
    val sprites = definition.sprites ?: return
    if (sprites.cellWidth !in SpriteProfile.MIN_CELL..SpriteProfile.MAX_CELL) {
        error("/sprites/cellWidth", "must be between ${SpriteProfile.MIN_CELL} and ${SpriteProfile.MAX_CELL}")
    }
    if (sprites.cellHeight !in SpriteProfile.MIN_CELL..SpriteProfile.MAX_CELL) {
        error("/sprites/cellHeight", "must be between ${SpriteProfile.MIN_CELL} and ${SpriteProfile.MAX_CELL}")
    }
    val walkFrames = sprites.stateFrames[SpriteState.WALK] ?: 0
    if (walkFrames < 1) {
        error("/sprites/stateFrames/walk", "walk state must declare at least 1 frame")
    }
    for ((state, frames) in sprites.stateFrames) {
        if (frames < 0 || frames > SpriteProfile.MAX_FRAMES_PER_STATE) {
            error(
                "/sprites/stateFrames/${state.name.lowercase()}",
                "must be between 0 and ${SpriteProfile.MAX_FRAMES_PER_STATE}"
            )
        }
    }
    if (sprites.cellWidth.toLong() * sprites.totalFrames > SpriteProfile.MAX_SHEET_EDGE) {
        error(
            "/sprites/stateFrames",
            "total sheet width (${sprites.sheetWidth}px) exceeds ${SpriteProfile.MAX_SHEET_EDGE}px limit"
        )
    }
    for ((id, scale) in sprites.scales) {
        if (id <= 0) error("/sprites/scales/$id", "sprite ids start at 1")
        if (scale.isNaN() || scale < SpriteProfile.MIN_SCALE || scale > SpriteProfile.MAX_SCALE) {
            error("/sprites/scales/$id", "must be between ${SpriteProfile.MIN_SCALE} and ${SpriteProfile.MAX_SCALE}")
        }
    }
    for ((id, height) in sprites.uiHeights) {
        if (id <= 0) error("/sprites/uiHeights/$id", "sprite ids start at 1")
        if (height < 1 || height > sprites.cellHeight) error("/sprites/uiHeights/$id", "must be between 1 and the cell height (${sprites.cellHeight})")
    }
    for (id in sprites.bakedGear) {
        if (id <= 0) error("/sprites/bakedGear", "sprite ids start at 1 (found $id)")
    }
    if (sprites.directions !in SpriteProfile.VALID_DIRECTIONS) {
        error("/sprites/directions", "directions must be 4 or 8 (got ${sprites.directions})")
    }
    if (sprites.cellHeight.toLong() * sprites.directions > SpriteProfile.MAX_SHEET_EDGE) {
        error(
            "/sprites/cellHeight",
            "total sheet height (${sprites.sheetHeight}px) exceeds ${SpriteProfile.MAX_SHEET_EDGE}px limit"
        )
    }
}
