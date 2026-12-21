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


internal fun GameDefinitionValidator.checkNobilityAndBattlePower(definition: GameDefinition, error: (String, String) -> Unit) {
    definition.nobility?.let { n ->
        if (!GameDefinition.ID_PATTERN.matches(n.donationVariable)) {
            error("/nobility/donationVariable", "must be lowercase letters, digits or '_' and start with a letter")
        }
        if (n.ranks.size > 64) error("/nobility/ranks", "has ${n.ranks.size} ranks; the limit is 64")
        n.ranks.forEachIndexed { i, r ->
            val at = "/nobility/ranks/$i"
            if (!GameDefinition.ID_PATTERN.matches(r.id)) error("$at/id", "must be lowercase letters, digits or '_' and start with a letter")
            if (n.ranks.indexOfFirst { it.id == r.id } != i) error("$at/id", "rank '${r.id}' is defined twice")
            if (r.name.isBlank() || r.name.length > 32) error("$at/name", "must be 1 to 32 characters")
            if (r.minDonation < 1) error("$at/minDonation", "must be at least 1 (got ${r.minDonation})")
            if (n.ranks.indexOfFirst { it.minDonation == r.minDonation } != i) {
                error("$at/minDonation", "two ranks need ${r.minDonation} donated")
            }
            if (r.battlePower !in 0..1_000_000) error("$at/battlePower", "must be 0 to 1000000 (got ${r.battlePower})")
        }
    }
    definition.battlePower?.let { bp ->
        for ((name, v) in listOf("perLevel" to bp.perLevel, "perItemLevel" to bp.perItemLevel, "perPlus" to bp.perPlus, "perGem" to bp.perGem)) {
            if (v !in 0..100_000) error("/battlePower/$name", "must be 0 to 100000 (got $v)")
        }
        for ((id, v) in bp.rarityPoints) {
            if (v !in 0..100_000) error("/battlePower/rarityPoints/$id", "must be 0 to 100000 (got $v)")
            val loot = definition.loot
            if (loot != null && loot.rarity(id) == null) error("/battlePower/rarityPoints/$id", "no rarity '$id' in /loot/rarities")
        }
    }
}

internal fun GameDefinitionValidator.checkWeaponProficiency(definition: GameDefinition, error: (String, String) -> Unit) {
    val wp = definition.weaponProficiency ?: return
    if (wp.maxLevel !in 1..100) error("/weaponProficiency/maxLevel", "must be 1 to 100 (got ${wp.maxLevel})")
    if (wp.hitsPerLevel !in 1..100_000) error("/weaponProficiency/hitsPerLevel", "must be 1 to 100000 (got ${wp.hitsPerLevel})")
    if (wp.damageBonusPercentPerLevel !in 0..100) {
        error("/weaponProficiency/damageBonusPercentPerLevel", "must be 0 to 100 (got ${wp.damageBonusPercentPerLevel})")
    }
    checkMasteryCurve("/weaponProficiency", wp.levelCurveExponent, wp.softCapLevel, wp.maxLevel, wp.tailDamagePermillePerLevel, error)
    if (wp.weaponTypes.size > 32) error("/weaponProficiency/weaponTypes", "has ${wp.weaponTypes.size} types; the limit is 32")
    wp.weaponTypes.forEachIndexed { i, wt ->
        val at = "/weaponProficiency/weaponTypes/$i"
        if (!GameDefinition.ID_PATTERN.matches(wt.id)) {
            error("$at/id", "must be lowercase letters, digits or '_' and start with a letter")
        }
        if (wp.weaponTypes.indexOfFirst { it.id == wt.id } != i) {
            error("$at/id", "weapon type '${wt.id}' is defined twice")
        }
        if (wt.name.isBlank() || wt.name.length > 32) {
            error("$at/name", "must be 1 to 32 characters")
        }
    }
}

internal fun GameDefinitionValidator.checkMasteryCurve(at: String, exponent: Double, softCapLevel: Int, maxLevel: Int, tailPermille: Int, error: (String, String) -> Unit) {
    if (exponent.isNaN() || exponent < 0.5 || exponent > 3.0) error("$at/levelCurveExponent", "must be 0.5 to 3.0 (got $exponent)")
    if (softCapLevel < 0 || softCapLevel > maxLevel) error("$at/softCapLevel", "must be 0 (none) to maxLevel $maxLevel (got $softCapLevel)")
    if (tailPermille !in 0..1000) error("$at/tailDamagePermillePerLevel", "must be 0 to 1000 (got $tailPermille)")
}

internal fun GameDefinitionValidator.checkGuildDonations(definition: GameDefinition, error: (String, String) -> Unit) {
    val gd = definition.guildDonations ?: return
    if (gd.materialPricePercent !in 0..10_000) error("/guildDonations/materialPricePercent", "must be 0 to 10000 (got ${gd.materialPricePercent})")
    gd.itemPoints.forEach { (id, pts) -> if (pts !in 0..1_000_000) error("/guildDonations/itemPoints/$id", "must be 0 to 1000000 (got $pts)") }
    if (gd.pointsPerReward < 0) error("/guildDonations/pointsPerReward", "must be 0 or more")
    if (gd.rewardItemId > 0 && gd.pointsPerReward <= 0) error("/guildDonations/pointsPerReward", "must be above 0 when rewardItemId is set")
    if (gd.leaderboardSize !in 1..50) error("/guildDonations/leaderboardSize", "must be 1 to 50")
    if (gd.levels.size > 100) error("/guildDonations/levels", "has ${gd.levels.size} levels; the limit is 100")
    gd.levels.forEachIndexed { i, lv ->
        val at = "/guildDonations/levels/$i"
        if (lv.points < 0) error("$at/points", "must be 0 or more")
        if (i > 0 && lv.points <= gd.levels[i - 1].points) error("$at/points", "must be above the previous level's points")
        if (lv.xpPercent !in 0..500) error("$at/xpPercent", "must be 0 to 500")
        if (lv.masteryPercent !in 0..100) error("$at/masteryPercent", "must be 0 to 100")
        if (lv.name.length > 32) error("$at/name", "must be at most 32 characters")
    }
}

internal fun GameDefinitionValidator.checkSkillMastery(definition: GameDefinition, error: (String, String) -> Unit) {
    val sm = definition.skillMastery ?: return
    if (sm.maxLevel !in 1..100) error("/skillMastery/maxLevel", "must be 1 to 100 (got ${sm.maxLevel})")
    if (sm.usesPerLevel !in 1..1_000_000) error("/skillMastery/usesPerLevel", "must be 1 to 1000000 (got ${sm.usesPerLevel})")
    if (sm.damagePercentPerLevel !in 0..100) error("/skillMastery/damagePercentPerLevel", "must be 0 to 100 (got ${sm.damagePercentPerLevel})")
    checkMasteryCurve("/skillMastery", sm.levelCurveExponent, sm.softCapLevel, sm.maxLevel, sm.tailDamagePermillePerLevel, error)
    if (sm.progressMode != SkillMasteryProgressMode.USES && sm.progressMode != SkillMasteryProgressMode.DAMAGE) {
        error("/skillMastery/progressMode", "must be USES or DAMAGE (got '${sm.progressMode}')")
    }
    if (sm.progressPerTargetLife !in 1..1_000_000) error("/skillMastery/progressPerTargetLife", "must be 1 to 1000000 (got ${sm.progressPerTargetLife})")
    if (sm.levelGapBonusPercentPerLevel !in 0..100) error("/skillMastery/levelGapBonusPercentPerLevel", "must be 0 to 100")
    if (sm.maxLevelGapBonusPercent !in 0..1000) error("/skillMastery/maxLevelGapBonusPercent", "must be 0 to 1000")
    if (sm.levelGapPenaltyPercentPerLevel !in 0..100) error("/skillMastery/levelGapPenaltyPercentPerLevel", "must be 0 to 100")
    if (sm.trivialLevelGap !in 0..100) error("/skillMastery/trivialLevelGap", "must be 0 (never trivial) to 100")
    if (sm.trainingProgressPerHit !in 1..1_000_000) error("/skillMastery/trainingProgressPerHit", "must be 1 to 1000000")
}

internal fun GameDefinitionValidator.checkLoot(definition: GameDefinition, error: (String, String) -> Unit) {
    val loot = definition.loot ?: return
    val maxLevel = LootRules.MAX_ITEM_LEVEL
    if (loot.rarities.size > LootRules.MAX_RARITIES) error("/loot/rarities", "has ${loot.rarities.size} rarities; the limit is ${LootRules.MAX_RARITIES}")
    if (loot.affixes.size > LootRules.MAX_AFFIXES) error("/loot/affixes", "has ${loot.affixes.size} affixes; the limit is ${LootRules.MAX_AFFIXES}")
    loot.rarities.forEachIndexed { i, r ->
        val at = "/loot/rarities/$i"
        if (!GameDefinition.ID_PATTERN.matches(r.id)) error("$at/id", "must be lowercase letters, digits or '_' and start with a letter")
        if (loot.rarities.indexOfFirst { it.id == r.id } != i) error("$at/id", "rarity '${r.id}' is defined twice")
        if (r.name.isBlank() || r.name.length > 24) error("$at/name", "must be 1 to 24 characters")
        if (!GameDefinition.COLOR_PATTERN.matches(r.color)) error("$at/color", "must be a #rrggbb colour")
        if (r.weight !in 0..LootRules.MAX_WEIGHT) error("$at/weight", "must be 0 to ${LootRules.MAX_WEIGHT} (0 never drops)")
        if (r.minItemLevel !in 1..maxLevel) error("$at/minItemLevel", "must be 1 to $maxLevel")
        if (r.affixesMin !in 0..LootRules.MAX_AFFIXES_PER_ITEM) error("$at/affixesMin", "must be 0 to ${LootRules.MAX_AFFIXES_PER_ITEM}")
        if (r.affixesMax !in 0..LootRules.MAX_AFFIXES_PER_ITEM) error("$at/affixesMax", "must be 0 to ${LootRules.MAX_AFFIXES_PER_ITEM}")
        if (r.affixesMin > r.affixesMax) error("$at/affixesMin", "must not be more than affixesMax")
        if (r.priceMultiplierPercent !in 0..LootRules.MAX_PRICE_MULTIPLIER_PERCENT) {
            error("$at/priceMultiplierPercent", "must be 0 to ${LootRules.MAX_PRICE_MULTIPLIER_PERCENT}")
        }
        if (r.socketChanceBasisPoints !in 0..10_000) error("$at/socketChanceBasisPoints", "must be 0 to 10000")
        if (r.affixesMax > 0 && loot.affixes.isEmpty()) error("$at/affixesMax", "rolls affixes, but the game defines none in /loot/affixes")
    }
    if (loot.rarities.isNotEmpty() && loot.rarities.none { it.minItemLevel <= 1 }) {
        error("/loot/rarities", "no rarity can roll at item level 1; give one of them minItemLevel 1")
    }
    val attributeIds = definition.attributes.map { it.id }.toSet()
    val vitalIds = definition.vitals.map { it.id }.toSet()
    loot.affixes.forEachIndexed { i, a ->
        val at = "/loot/affixes/$i"
        if (!GameDefinition.ID_PATTERN.matches(a.id)) error("$at/id", "must be lowercase letters, digits or '_' and start with a letter")
        if (loot.affixes.indexOfFirst { it.id == a.id } != i) error("$at/id", "affix '${a.id}' is defined twice")
        if (a.name.isBlank() || a.name.length > 32) error("$at/name", "must be 1 to 32 characters")
        when (a.stat) {
            AffixStat.ATTRIBUTE -> if (a.statId !in attributeIds) error("$at/statId", "must name an attribute (one of ${attributeIds.sorted().joinToString()})")
            AffixStat.VITAL_MAX -> if (a.statId !in vitalIds) error("$at/statId", "must name a vital (one of ${vitalIds.sorted().joinToString()})")
            AffixStat.ATTACK_DAMAGE,
            AffixStat.ARMOR_DEFENSE,
            AffixStat.CRIT_CHANCE_BP,
            AffixStat.DODGE_CHANCE_BP,
            AffixStat.LIFE_LEECH_PERCENT,
            AffixStat.MAGIC_FIND_PERCENT -> if (a.statId.isNotEmpty()) error("$at/statId", "must be empty for ${a.stat}")
        }
        val range = -LootRules.MAX_AFFIX_VALUE..LootRules.MAX_AFFIX_VALUE
        if (a.min !in range || a.max !in range) error("$at/min", "min and max must be within ±${LootRules.MAX_AFFIX_VALUE}")
        if (a.min > a.max) error("$at/min", "must not be more than max")
        if (a.weight !in 1..LootRules.MAX_WEIGHT) error("$at/weight", "must be 1 to ${LootRules.MAX_WEIGHT}")
        if (a.minItemLevel !in 1..maxLevel || a.maxItemLevel !in 1..maxLevel) error("$at/minItemLevel", "item levels must be 1 to $maxLevel")
        if (a.minItemLevel > a.maxItemLevel) error("$at/minItemLevel", "must not be more than maxItemLevel")
        if (EquipmentSlot.AMMO in a.slots) error("$at/slots", "ammunition never rolls affixes")
    }
}

internal fun GameDefinitionValidator.checkBoonsAndSkillTree(definition: GameDefinition, error: (String, String) -> Unit) {
    val attrIds = definition.attributes.map { it.id }.toSet()
    definition.boons.forEachIndexed { i, b ->
        val at = "/boons/$i"
        if (!GameDefinition.ID_PATTERN.matches(b.id)) error("$at/id", "must be lowercase letters, digits or '_' and start with a letter")
        if (definition.boons.indexOfFirst { it.id == b.id } != i) error("$at/id", "boon '${b.id}' is defined twice")
        if (b.name.isBlank() || b.name.length > 40) error("$at/name", "must be 1 to 40 characters")
        if (b.maxStacks !in 1..20) error("$at/maxStacks", "must be 1 to 20 (got ${b.maxStacks})")
        if (b.weight !in 1..LootRules.MAX_WEIGHT) error("$at/weight", "must be 1 to ${LootRules.MAX_WEIGHT}")
        b.attributeBonuses.keys.forEach { k -> if (k !in attrIds) error("$at/attributeBonuses/$k", "unknown attribute '$k'") }
    }
    definition.skillTree?.let { tree ->
        if (tree.pointsPerLevel !in 0..20) error("/skillTree/pointsPerLevel", "must be 0 to 20 (got ${tree.pointsPerLevel})")
        val nodeIds = tree.nodes.map { it.id }.toSet()
        tree.nodes.forEachIndexed { i, n ->
            val at = "/skillTree/nodes/$i"
            if (!GameDefinition.ID_PATTERN.matches(n.id)) error("$at/id", "must be lowercase letters, digits or '_' and start with a letter")
            if (tree.nodes.indexOfFirst { it.id == n.id } != i) error("$at/id", "skill node '${n.id}' is defined twice")
            if (n.name.isBlank() || n.name.length > 40) error("$at/name", "must be 1 to 40 characters")
            if (n.maxRank !in 1..20) error("$at/maxRank", "must be 1 to 20 (got ${n.maxRank})")
            if (n.minLevel < 1) error("$at/minLevel", "must be >= 1")
            n.requires.forEach { req ->
                if (req == n.id) error("$at/requires", "node '${n.id}' cannot require itself")
                else if (req !in nodeIds) error("$at/requires", "unknown prerequisite node '$req'")
            }
            n.attributeBonuses.keys.forEach { k -> if (k !in attrIds) error("$at/attributeBonuses/$k", "unknown attribute '$k'") }
        }
    }
}

// ---- structure ---------------------------------------------------------------------------------------------

internal fun GameDefinitionValidator.checkClock(definition: GameDefinition, error: (String, String) -> Unit) {
    val clock = definition.clock ?: return
    if (clock.dayLengthTicks !in ClockDefinition.MIN_DAY_LENGTH_TICKS..ClockDefinition.MAX_DAY_LENGTH_TICKS) {
        error("/clock/dayLengthTicks", "must be between ${ClockDefinition.MIN_DAY_LENGTH_TICKS} and ${ClockDefinition.MAX_DAY_LENGTH_TICKS}")
    }
    if (clock.daysPerSeason !in 1..ClockDefinition.MAX_DAYS_PER_SEASON) {
        error("/clock/daysPerSeason", "must be between 1 and ${ClockDefinition.MAX_DAYS_PER_SEASON}")
    }
    if (clock.seasons.isEmpty() || clock.seasons.size > ClockDefinition.MAX_SEASONS) {
        error("/clock/seasons", "must list 1 to ${ClockDefinition.MAX_SEASONS} season names")
    }
    clock.seasons.forEachIndexed { i, name ->
        if (name.isBlank() || name.length > 24) error("/clock/seasons/$i", "must be 1 to 24 characters")
    }
    if (clock.seasons.toSet().size != clock.seasons.size) error("/clock/seasons", "season names must be unique")
    if (clock.startTimePermille !in 0..999) error("/clock/startTimePermille", "must be between 0 and 999")
    val bounds = listOf(
        "dawnStartPermille" to clock.dawnStartPermille, "dayStartPermille" to clock.dayStartPermille,
        "duskStartPermille" to clock.duskStartPermille, "nightStartPermille" to clock.nightStartPermille
    )
    bounds.forEach { (name, value) -> if (value !in 0..1000) error("/clock/$name", "must be between 0 and 1000") }
    if (bounds.zipWithNext().any { (a, b) -> a.second > b.second }) {
        error("/clock", "dawnStartPermille <= dayStartPermille <= duskStartPermille <= nightStartPermille must hold (the day runs midnight, dawn, day, dusk, night)")
    }
    if (clock.nightLight !in 0..1000) error("/clock/nightLight", "must be between 0 and 1000")
}

internal fun GameDefinitionValidator.checkTerritory(definition: GameDefinition, error: (String, String) -> Unit) {
    val t = definition.territory ?: return
    if (t.noBuildRadiusTiles !in 0..TerritoryDefinition.MAX_NO_BUILD_RADIUS) error("/territory/noBuildRadiusTiles", "must be 0 to ${TerritoryDefinition.MAX_NO_BUILD_RADIUS} (got ${t.noBuildRadiusTiles})")
    if (t.minClaimSpacingTiles !in 0..TerritoryDefinition.MAX_SPACING) error("/territory/minClaimSpacingTiles", "must be 0 to ${TerritoryDefinition.MAX_SPACING} (got ${t.minClaimSpacingTiles})")
    val kinds = definition.worldObjects?.kinds?.map { it.id }?.toSet().orEmpty()
    t.claimKinds.forEachIndexed { i, c ->
        val at = "/territory/claimKinds/$i"
        if (c.kind !in kinds) error("$at/kind", "'${c.kind}' is not one of worldObjects.kinds")
        if (t.claimKinds.indexOfFirst { it.kind == c.kind } != i) error("$at/kind", "'${c.kind}' is listed twice")
        if (c.levels.isEmpty() || c.levels.size > TerritoryDefinition.MAX_LEVELS) error("$at/levels", "must list 1 to ${TerritoryDefinition.MAX_LEVELS} levels")
        c.levels.forEachIndexed { j, l ->
            if (l.radiusTiles !in 1..TerritoryDefinition.MAX_RADIUS) error("$at/levels/$j/radiusTiles", "must be 1 to ${TerritoryDefinition.MAX_RADIUS} (got ${l.radiusTiles})")
            if (l.maxPieces !in 1..TerritoryDefinition.MAX_PIECES) error("$at/levels/$j/maxPieces", "must be 1 to ${TerritoryDefinition.MAX_PIECES} (got ${l.maxPieces})")
        }
        if (c.maxPerOwner !in 1..TerritoryDefinition.MAX_PER_OWNER) error("$at/maxPerOwner", "must be 1 to ${TerritoryDefinition.MAX_PER_OWNER} (got ${c.maxPerOwner})")
    }
}

internal fun GameDefinitionValidator.checkPopulationScaling(definition: GameDefinition, error: (String, String) -> Unit) {
    val p = definition.populationScaling ?: return
    if (p.playersForFull !in 1..PopulationScalingDefinition.MAX_PLAYERS_FOR_FULL) error("/populationScaling/playersForFull", "must be 1 to ${PopulationScalingDefinition.MAX_PLAYERS_FOR_FULL} (got ${p.playersForFull})")
    if (p.floorPercent !in 1..100) error("/populationScaling/floorPercent", "must be 1 to 100 (got ${p.floorPercent})")
    if (p.exemptMapIds.any { it <= 0 }) error("/populationScaling/exemptMapIds", "map ids are 1 or more")
    if (p.exemptNpcIds.any { it <= 0 }) error("/populationScaling/exemptNpcIds", "npc ids are 1 or more")
}

internal fun GameDefinitionValidator.checkCombatStance(definition: GameDefinition, error: (String, String) -> Unit) {
    val c = definition.combatStance ?: return
    for ((field, value) in listOf("armTicks" to c.armTicks, "disarmTicks" to c.disarmTicks, "switchTicks" to c.switchTicks)) {
        if (value !in 0..CombatStanceDefinition.MAX_TICKS) error("/combatStance/$field", "must be 0 to ${CombatStanceDefinition.MAX_TICKS} (got $value)")
    }
    if (c.defaultStance == Stance.PVP) error("/combatStance/defaultStance", "cannot be PVP: a character arms it by choice")
    val seen = mutableSetOf<Int>()
    c.maps.forEachIndexed { i, rule ->
        if (rule.mapIds.isEmpty()) error("/combatStance/maps/$i/mapIds", "list at least one map id")
        for (id in rule.mapIds) if (!seen.add(id)) error("/combatStance/maps/$i/mapIds", "map $id is in more than one rule")
    }
}

internal fun GameDefinitionValidator.checkWorldFlags(definition: GameDefinition, error: (String, String) -> Unit) {
    val wf = definition.worldFlags ?: return
    if (wf.flags.size > WorldFlagsDefinition.MAX_FLAGS) error("/worldFlags/flags", "at most ${WorldFlagsDefinition.MAX_FLAGS} flags")
    if (wf.areas.size > WorldFlagsDefinition.MAX_AREAS) error("/worldFlags/areas", "at most ${WorldFlagsDefinition.MAX_AREAS} areas")
    val seen = HashSet<String>()
    wf.flags.forEachIndexed { i, f ->
        if (!WorldFlagsDefinition.ID_PATTERN.matches(f.id)) error("/worldFlags/flags/$i/id", "use 1 to 64 of a-z, 0-9, _ . : - (got '${f.id}')")
        if (!seen.add(f.id)) error("/worldFlags/flags/$i/id", "flag '${f.id}' is declared twice")
    }
    wf.areas.forEachIndexed { i, a ->
        val at = "/worldFlags/areas/$i"
        if (a.flag !in seen) error("$at/flag", "flag '${a.flag}' is not declared in worldFlags.flags")
        if (a.width < 1 || a.height < 1) error(at, "width and height must be at least 1")
        else if (a.width.toLong() * a.height > WorldFlagsDefinition.MAX_AREA_TILES) error(at, "at most ${WorldFlagsDefinition.MAX_AREA_TILES} tiles")
        if (a.x < 0 || a.y < 0) error(at, "x and y must be 0 or more")
        if (!a.blocked && a.cover == null && a.hideLayers.isEmpty() && a.hideTilesets.isEmpty()) error(at, "the area changes nothing while locked: set blocked, cover, hideLayers or hideTilesets")
    }
}

internal fun GameDefinitionValidator.checkVillagers(definition: GameDefinition, error: (String, String) -> Unit) {
    definition.npcSchedules?.let { s ->
        if (definition.clock == null && s.routines.isNotEmpty()) error("/npcSchedules", "needs a clock: routines follow the time of day")
        if (s.routines.size > NpcSchedulesDefinition.MAX_ROUTINES) error("/npcSchedules/routines", "at most ${NpcSchedulesDefinition.MAX_ROUTINES} routines")
        if (s.stuckTicks !in 0..NpcSchedulesDefinition.MAX_STUCK_TICKS) error("/npcSchedules/stuckTicks", "must be 0 to ${NpcSchedulesDefinition.MAX_STUCK_TICKS} (got ${s.stuckTicks})")
        if (s.maxPathNodes !in 1..NpcSchedulesDefinition.MAX_PATH_NODES) error("/npcSchedules/maxPathNodes", "must be 1 to ${NpcSchedulesDefinition.MAX_PATH_NODES} (got ${s.maxPathNodes})")
        val seasons = definition.clock?.seasons?.toSet()
        s.routines.forEachIndexed { i, r ->
            val at = "/npcSchedules/routines/$i"
            if (r.npcId <= 0) error("$at/npcId", "NPC ids are 1 or more")
            if (r.stops.isEmpty() || r.stops.size > NpcSchedulesDefinition.MAX_STOPS) error("$at/stops", "needs 1 to ${NpcSchedulesDefinition.MAX_STOPS} stops")
            r.stops.forEachIndexed { j, stop ->
                if (stop.minuteOfDay < 0) error("$at/stops/$j/at", "'${stop.at}' is not a 24-hour time such as 07:30")
                if (stop.mapId <= 0) error("$at/stops/$j/mapId", "map ids are 1 or more")
                if (stop.x < 0 || stop.y < 0) error("$at/stops/$j", "tile coordinates are 0 or more")
            }
            if (r.stops.map { it.minuteOfDay }.toSet().size != r.stops.size) error("$at/stops", "two stops start at the same time")
            if (seasons != null) r.seasons.filter { it !in seasons }.forEach { error("$at/seasons", "'$it' is not one of clock.seasons") }
            if (r.weekdays.any { it !in 1..7 }) error("$at/weekdays", "weekdays are 1 to 7")
            if (r.requiresFlag.isNotBlank() && definition.worldFlags?.flag(r.requiresFlag) == null) {
                error("$at/requiresFlag", "flag '${r.requiresFlag}' is not declared in worldFlags.flags")
            }
        }
    }
    definition.relationships?.let { r ->
        val at = "/relationships"
        if (r.pointsPerHeart !in 1..RelationshipsDefinition.MAX_POINTS_PER_HEART) error("$at/pointsPerHeart", "must be 1 to ${RelationshipsDefinition.MAX_POINTS_PER_HEART}")
        if (r.maxHearts !in 1..RelationshipsDefinition.MAX_HEARTS) error("$at/maxHearts", "must be 1 to ${RelationshipsDefinition.MAX_HEARTS}")
        if (r.talkPoints !in 0..RelationshipsDefinition.MAX_TASTE_POINTS) error("$at/talkPoints", "must be 0 to ${RelationshipsDefinition.MAX_TASTE_POINTS}")
        if (r.giftsPerDay !in 0..RelationshipsDefinition.MAX_GIFTS) error("$at/giftsPerDay", "must be 0 to ${RelationshipsDefinition.MAX_GIFTS}")
        if (r.giftsPerWeek !in 0..RelationshipsDefinition.MAX_GIFTS) error("$at/giftsPerWeek", "must be 0 to ${RelationshipsDefinition.MAX_GIFTS}")
        if (r.birthdayPercent !in 0..RelationshipsDefinition.MAX_BIRTHDAY_PERCENT) error("$at/birthdayPercent", "must be 0 to ${RelationshipsDefinition.MAX_BIRTHDAY_PERCENT}")
        val tp = r.tastePoints
        listOf("loved" to tp.loved, "liked" to tp.liked, "neutral" to tp.neutral, "disliked" to tp.disliked, "hated" to tp.hated).forEach { (name, v) ->
            if (v !in -RelationshipsDefinition.MAX_TASTE_POINTS..RelationshipsDefinition.MAX_TASTE_POINTS) error("$at/tastePoints/$name", "must be within +/-${RelationshipsDefinition.MAX_TASTE_POINTS}")
        }
        if (r.villagers.size > RelationshipsDefinition.MAX_VILLAGERS) error("$at/villagers", "at most ${RelationshipsDefinition.MAX_VILLAGERS} villagers")
        if (r.villagers.map { it.npcId }.toSet().size != r.villagers.size) error("$at/villagers", "an NPC is listed twice")
        val seasons = definition.clock?.seasons?.toSet()
        r.villagers.forEachIndexed { i, v ->
            val vat = "$at/villagers/$i"
            if (v.npcId <= 0) error("$vat/npcId", "NPC ids are 1 or more")
            val lists = listOf(v.loved, v.liked, v.disliked, v.hated)
            if (lists.sumOf { it.size } > RelationshipsDefinition.MAX_TASTE_ITEMS) error(vat, "at most ${RelationshipsDefinition.MAX_TASTE_ITEMS} items across its tastes")
            val all = lists.flatten()
            if (all.toSet().size != all.size) error(vat, "an item appears in more than one taste (or twice)")
            if (v.birthdayDay != 0 || v.birthdaySeason.isNotEmpty()) {
                if (seasons == null) error("$vat/birthdaySeason", "a birthday needs a clock")
                else if (v.birthdaySeason !in seasons) error("$vat/birthdaySeason", "'${v.birthdaySeason}' is not one of clock.seasons")
                val days = definition.clock?.daysPerSeason ?: 0
                if (v.birthdayDay !in 1..days.coerceAtLeast(1)) error("$vat/birthdayDay", "must be a day of the season, 1 to $days")
            }
        }
    }
}
