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

/** One problem in a game definition: [pointer] is a JSON pointer into `game.json` (for example `/vitals/0/max`). */
data class GameIssue(val pointer: String, val message: String) {
    override fun toString(): String = "$pointer: $message"
}

/**
 * Checks a [GameDefinition] the way `ContentValidator` checks content: pure, deterministic, and reporting every problem it can find
 * rather than stopping at the first. Rules are listed in `docs/GAME_DEFINITION.md`.
 *
 * Besides structure and names, every formula is parsed, checked against the variables its slot provides, and **trial-evaluated across
 * the extremes of its inputs**, so an overflow or a division by zero is found when the game loads, not in the middle of a fight.
 */
object GameDefinitionValidator {
    const val MAX_ATTRIBUTES = 32
    const val MAX_VITALS = 8
    const val MAX_LEVEL_LIMIT = 1000

    /** Ranges used when trial-evaluating formulas (inclusive). Attributes use their own floor and cap, `level` uses 1..maxLevel. */
    private const val MAX_ITEM_VALUE = 100_000L
    private const val MAX_BONUS = 1_000_000L

    /** Beyond this many input combinations a formula is sampled at the extremes only. */
    private const val MAX_COMBINATIONS = 20_000

    fun validate(definition: GameDefinition): List<GameIssue> {
        val issues = mutableListOf<GameIssue>()
        fun error(pointer: String, message: String) { issues += GameIssue(pointer, message) }

        if (definition.schemaVersion != GameDefinition.SCHEMA_VERSION) {
            error("/schemaVersion", "is ${definition.schemaVersion}; this build reads ${GameDefinition.SCHEMA_VERSION}")
        }
        if (!EngineApiVersion.isCompatible(definition.engineApi)) {
            error("/engineApi", "requires engine API '${definition.engineApi}', but this engine supports API 1..${EngineApiVersion.CURRENT}")
        }
        if (!GAME_ID.matches(definition.id)) error("/id", "must be lowercase letters, digits, '_' or '-' and start with a letter")
        if (definition.name.isBlank() || definition.name.length > 60) error("/name", "must be 1 to 60 characters")
        if (definition.description.length > 400) error("/description", "must be at most 400 characters")
        if (definition.tags.size > 16) error("/tags", "must list at most 16 tags")
        definition.ui?.let { ui ->
            if (ui.layout !in UiLayout.ALL) error("/ui/layout", "'${ui.layout}' must be one of ${UiLayout.ALL.joinToString()}")
            if (ui.camera !in UiCamera.ALL) error("/ui/camera", "'${ui.camera}' must be one of ${UiCamera.ALL.joinToString()}")
            if (!ui.cameraYawDeg.isFinite() || ui.cameraYawDeg < -180.0 || ui.cameraYawDeg > 180.0) {
                error("/ui/cameraYawDeg", "must be between -180 and 180 degrees (got ${ui.cameraYawDeg})")
            }
            if (ui.mapTransition !in UiMapTransition.ALL) error("/ui/mapTransition", "'${ui.mapTransition}' must be one of ${UiMapTransition.ALL.joinToString()}")
            if (ui.nameRangeTiles !in 0..64) error("/ui/nameRangeTiles", "must be 0 (every name) to 64 (got ${ui.nameRangeTiles})")
            if (ui.skin !in UiSkinStyle.ALL) error("/ui/skin", "'${ui.skin}' must be one of ${UiSkinStyle.ALL.joinToString()}")
        }
        if (definition.inventorySlots !in 8..Inventory.MAX_SLOTS_LIMIT) error("/inventorySlots", "must be 8 to ${Inventory.MAX_SLOTS_LIMIT} (got ${definition.inventorySlots})")
        definition.tags.forEachIndexed { i, tag ->
            if (tag.isBlank() || tag.length > 24) error("/tags/$i", "must be 1 to 24 characters")
        }
        if (definition.combat.module.lowercase() !in com.morgana.domain.combat.CombatModule.VALID_IDS) {
            error("/combat/module", "unknown combat module '${definition.combat.module}'; valid: ${com.morgana.domain.combat.CombatModule.VALID_IDS.sorted().joinToString()}")
        }
        definition.combat.let { c ->
            if (c.defaultAttackSpeedTicks !in 1..1_200) error("/combat/defaultAttackSpeedTicks", "must be 1 to 1200 (got ${c.defaultAttackSpeedTicks})")
            if (c.defaultNpcRespawnTicks !in 0..1_000_000) error("/combat/defaultNpcRespawnTicks", "must be 0 to 1000000 (got ${c.defaultNpcRespawnTicks})")
            if (c.lootOwnerProtectionTicks !in 0..1_000_000) error("/combat/lootOwnerProtectionTicks", "must be 0 to 1000000 (got ${c.lootOwnerProtectionTicks})")
            if (c.groundItemDespawnTicks !in 1..1_000_000) error("/combat/groundItemDespawnTicks", "must be 1 to 1000000 (got ${c.groundItemDespawnTicks})")
            if (c.partyXpBonusPercent !in 0..1_000) error("/combat/partyXpBonusPercent", "must be 0 to 1000 (got ${c.partyXpBonusPercent})")
        }
        definition.capabilities?.let { caps ->
            caps.forEach { cap ->
                if (cap !in ScriptCapability.ALL) {
                    error("/capabilities", "unknown script capability '$cap'; valid capabilities are: ${ScriptCapability.ALL.sorted().joinToString()}")
                }
            }
        }

        checkClock(definition, ::error)
        checkSchedules(definition, ::error)
        checkTuning(definition, ::error)
        checkClassPassives(definition, ::error)
        checkWorldObjects(definition, ::error)
        checkTerritory(definition, ::error)
        checkFarming(definition, ::error)
        checkHousing(definition, ::error)
        checkVillagers(definition, ::error)
        checkWorldFlags(definition, ::error)
        checkCombatStance(definition, ::error)
        checkPopulationScaling(definition, ::error)
        checkWeather(definition, ::error)
        checkSprites(definition, ::error)
        if (definition.tileArtSize !in TILE_ART_MIN..TILE_ART_MAX) {
            error("/tileArtSize", "must be between $TILE_ART_MIN and $TILE_ART_MAX pixels (got ${definition.tileArtSize})")
        }
        checkHud(definition, ::error)
        checkOnboarding(definition, ::error)
        checkAttributes(definition, ::error)
        checkVitals(definition, ::error)
        val maxLevel = checkProgression(definition, ::error)
        checkFormulas(definition, maxLevel, ::error)
        checkLoot(definition, ::error)
        definition.loot?.rarities.orEmpty().forEachIndexed { i, r ->
            if (r.statPercent !in 0..1_000) error("/loot/rarities/$i/statPercent", "must be 0 to 1000 (got ${r.statPercent})")
        }
        checkWeaponProficiency(definition, ::error)
        checkSkillMastery(definition, ::error)
        checkGuildDonations(definition, ::error)
        checkNobilityAndBattlePower(definition, ::error)
        definition.gearUpgrade?.let { g ->
            if (g.maxSockets !in 1..6) error("/gearUpgrade/maxSockets", "must be 1 to 6 (got ${g.maxSockets})")
            g.socketCosts.forEachIndexed { i, c ->
                if (c.materials.isEmpty() || c.materials.any { (id, n) -> id < 1 || n !in 1..9_999 }) {
                    error("/gearUpgrade/socketCosts/$i/materials", "must name items with amounts of 1 to 9999")
                }
            }
            g.quality?.let { q ->
                val rarityIds = definition.loot?.rarities.orEmpty().map { it.id }.toSet()
                if (q.steps.isEmpty()) error("/gearUpgrade/quality/steps", "needs at least one step")
                q.steps.forEachIndexed { i, st ->
                    if (st.rarityId !in rarityIds) error("/gearUpgrade/quality/steps/$i/rarityId", "must be a rarity of loot.rarities (got \"${st.rarityId}\")")
                    if (st.chanceBasisPoints !in 1..10_000) error("/gearUpgrade/quality/steps/$i/chanceBasisPoints", "must be 1 to 10000 (got ${st.chanceBasisPoints})")
                    if (st.materialItemId < 0) error("/gearUpgrade/quality/steps/$i/materialItemId", "must be 0 (the event's material) or an item id")
                    if (st.materialAmount !in 1..9_999) error("/gearUpgrade/quality/steps/$i/materialAmount", "must be 1 to 9999 (got ${st.materialAmount})")
                }
                if (q.steps.map { it.rarityId }.toSet().size != q.steps.size) error("/gearUpgrade/quality/steps", "each rarity may appear once")
                if (q.pityBonusBasisPointsPerStack !in 0..10_000) error("/gearUpgrade/quality/pityBonusBasisPointsPerStack", "must be 0 to 10000")
                if (q.maxPityStacks !in 0..1_000) error("/gearUpgrade/quality/maxPityStacks", "must be 0 to 1000")
                if (q.pityGainPerFailure !in 0..100) error("/gearUpgrade/quality/pityGainPerFailure", "must be 0 to 100")
                if (q.socketChanceBasisPoints !in 0..10_000) error("/gearUpgrade/quality/socketChanceBasisPoints", "must be 0 to 10000")
            }
            g.enhancement?.let { e ->
                val maxPlus = com.morgana.domain.item.ItemStack.MAX_PLUS
                if (e.tiers.isEmpty() || e.tiers.size > maxPlus) error("/gearUpgrade/enhancement/tiers", "must hold 1 to $maxPlus tiers (got ${e.tiers.size})")
                e.tiers.forEachIndexed { i, t ->
                    if (t.plus != i + 1) error("/gearUpgrade/enhancement/tiers/$i/plus", "must be ${i + 1}: tiers run +1, +2, +3 with no gaps (got ${t.plus})")
                    if (t.chanceBasisPoints !in 1..10_000) error("/gearUpgrade/enhancement/tiers/$i/chanceBasisPoints", "must be 1 to 10000 (got ${t.chanceBasisPoints})")
                    if (t.materialItemId < 1) error("/gearUpgrade/enhancement/tiers/$i/materialItemId", "must name an item")
                    if (t.materialAmount !in 1..9_999) error("/gearUpgrade/enhancement/tiers/$i/materialAmount", "must be 1 to 9999 (got ${t.materialAmount})")
                }
                if (e.pityBonusBasisPointsPerStack !in 0..10_000) error("/gearUpgrade/enhancement/pityBonusBasisPointsPerStack", "must be 0 to 10000")
                if (e.maxPityStacks !in 0..1_000) error("/gearUpgrade/enhancement/maxPityStacks", "must be 0 to 1000")
                if (e.pityGainPerFailure !in 0..100) error("/gearUpgrade/enhancement/pityGainPerFailure", "must be 0 to 100")
                if (e.failDurabilityLoss !in 0..100) error("/gearUpgrade/enhancement/failDurabilityLoss", "must be 0 to 100")
                if (e.dropPlusOnFailFrom !in 0..maxPlus) error("/gearUpgrade/enhancement/dropPlusOnFailFrom", "must be 0 (never) or a + level up to $maxPlus")
            }
        }
        definition.runs?.let { runs ->
            if (runs.timeLimitTicks !in 0..1_000_000) error("/runs/timeLimitTicks", "must be 0 to 1000000 (got ${runs.timeLimitTicks})")
            if (runs.disconnectGraceTicks !in 0..72_000) error("/runs/disconnectGraceTicks", "must be 0 to 72000 (got ${runs.disconnectGraceTicks})")
            runs.metaCurrencyItemIds.forEach { itemId ->
                if (itemId < 1) error("/runs/metaCurrencyItemIds", "item ids must be >= 1 (got $itemId)")
            }
        }
        checkBoonsAndSkillTree(definition, ::error)
        definition.rebirth?.let { r ->
            if (!GameDefinition.ID_PATTERN.matches(r.countVariable)) error("/rebirth/countVariable", "must be lowercase letters, digits or '_' and start with a letter")
            val maxLevel = definition.progression.maxLevel
            if (r.minLevel !in 2..maxLevel) error("/rebirth/minLevel", "must be 2 to the maximum level $maxLevel (got ${r.minLevel})")
            if (r.resetLevel !in 1 until r.minLevel.coerceAtLeast(2)) error("/rebirth/resetLevel", "must be 1 to below minLevel (got ${r.resetLevel})")
            if (r.maxRebirths !in 1..20) error("/rebirth/maxRebirths", "must be 1 to 20 (got ${r.maxRebirths})")
            if (r.bonusStatPointsPerRebirth !in 0..10_000) error("/rebirth/bonusStatPointsPerRebirth", "must be 0 to 10000 (got ${r.bonusStatPointsPerRebirth})")
            r.grantSpellIds.keys.filter { it !in 1..r.maxRebirths }.forEach { error("/rebirth/grantSpellIds/$it", "rebirth number must be 1 to ${r.maxRebirths}") }
        }
        definition.townGate?.let { t ->
            if (t.towns.isEmpty()) error("/townGate/towns", "list at least one town")
            t.towns.forEachIndexed { i, town ->
                if (town.name.isBlank()) error("/townGate/towns/$i/name", "must not be blank")
                if (town.mapId < 1) error("/townGate/towns/$i/mapId", "must be a map id of 1 or more (got ${town.mapId})")
                if (town.x < 0 || town.y < 0) error("/townGate/towns/$i/x", "coordinates must be 0 or more")
            }
            if (t.towns.map { it.mapId }.distinct().size != t.towns.size) error("/townGate/towns", "two towns share a map")
        }
        definition.sprint?.let { sp ->
            if (sp.speedPercent !in 100..200) error("/sprint/speedPercent", "must be 100 to 200 (got ${sp.speedPercent})")
            if (sp.stepsPerStamina !in 1..100) error("/sprint/stepsPerStamina", "must be 1 to 100 (got ${sp.stepsPerStamina})")
            if (definition.vitals.none { it.id == sp.staminaVitalId }) error("/sprint/staminaVitalId", "no vital named '${sp.staminaVitalId}'")
        }
        definition.paragon?.let { g ->
            if (!GameDefinition.ID_PATTERN.matches(g.variable)) error("/paragon/variable", "must be lowercase letters, digits or '_' and start with a letter")
            if (g.xpBase !in 1L..1_000_000_000L) error("/paragon/xpBase", "must be 1 to 1000000000 (got ${g.xpBase})")
            if (g.xpStep !in 0L..1_000_000_000L) error("/paragon/xpStep", "must be 0 to 1000000000 (got ${g.xpStep})")
            if (g.statPointsPerLevel !in 0..1_000) error("/paragon/statPointsPerLevel", "must be 0 to 1000 (got ${g.statPointsPerLevel})")
            if (g.maxLevels !in 1..10_000) error("/paragon/maxLevels", "must be 1 to 10000 (got ${g.maxLevels})")
        }
        definition.durability?.let { d ->
            if (d.weaponWearChancePercent !in 0..100) error("/durability/weaponWearChancePercent", "must be 0 to 100 (got ${d.weaponWearChancePercent})")
            if (d.armorWearChancePercent !in 0..100) error("/durability/armorWearChancePercent", "must be 0 to 100 (got ${d.armorWearChancePercent})")
            if (d.wearPerHit !in 1..100) error("/durability/wearPerHit", "must be 1 to 100 (got ${d.wearPerHit})")
            if (d.repairPricePercent !in 0..10_000) error("/durability/repairPricePercent", "must be 0 to 10000 (got ${d.repairPricePercent})")
            if (d.brokenStatPercent !in 0..100) error("/durability/brokenStatPercent", "must be 0 to 100 (got ${d.brokenStatPercent})")
        }
        definition.xpGauge?.let { g ->
            if (definition.vitals.none { it.id == g.vitalId }) error("/xpGauge/vitalId", "no vital with id \"${g.vitalId}\"")
            if (g.gainPerKill !in 0..10_000) error("/xpGauge/gainPerKill", "must be 0 to 10000 (got ${g.gainPerKill})")
        }
        definition.equipmentSlots?.let { slots ->
            if (slots.isEmpty() || slots.size > 32) error("/equipmentSlots", "needs 1 to 32 slots (got ${slots.size})")
            val seen = mutableSetOf<String>()
            slots.forEachIndexed { i, sl ->
                if (!EquipmentSlot.ID_PATTERN.matches(sl.id)) error("/equipmentSlots/$i/id", "must be upper-case letters, digits and underscores, starting with a letter (got \"${sl.id}\")")
                if (!seen.add(sl.id)) error("/equipmentSlots/$i/id", "duplicate slot id \"${sl.id}\"")
                if (sl.name.isBlank()) error("/equipmentSlots/$i/name", "must not be blank")
            }
            if (EquipmentSlot.WEAPON.id !in seen) error("/equipmentSlots", "must include the WEAPON slot (combat reads it)")
        }
        definition.stall?.let { s ->
            if (s.maxListings !in 1..100) error("/stall/maxListings", "must be 1 to 100 (got ${s.maxListings})")
            if (s.rangeTiles !in 1..50) error("/stall/rangeTiles", "must be 1 to 50 (got ${s.rangeTiles})")
            if (s.currencyItemId < 1) error("/stall/currencyItemId", "must be an item id (got ${s.currencyItemId})")
        }
        definition.arena?.let { a ->
            if (a.teamSizes.isEmpty() || a.teamSizes.any { it !in 1..10 }) error("/arena/teamSizes", "needs at least one size, each 1 to 10 (got ${a.teamSizes})")
            val biggest = a.teamSizes.maxOrNull() ?: 1
            if (a.teamASpawns.size < biggest) error("/arena/teamASpawns", "needs a spot for each member of the biggest team ($biggest), has ${a.teamASpawns.size}")
            if (a.teamBSpawns.size < biggest) error("/arena/teamBSpawns", "needs a spot for each member of the biggest team ($biggest), has ${a.teamBSpawns.size}")
            if (a.countdownTicks !in 0..6000) error("/arena/countdownTicks", "must be 0 to 6000 (got ${a.countdownTicks})")
            if (a.matchTicks !in 100..100_000) error("/arena/matchTicks", "must be 100 to 100000 (got ${a.matchTicks})")
            if (a.ratingK !in 1..200) error("/arena/ratingK", "must be 1 to 200 (got ${a.ratingK})")
            if (a.maxRatingGap < 0 || a.gapGrowth < 0 || a.gapGrowthTicks < 1) error("/arena/maxRatingGap", "the rating gap settings must not be negative, and gapGrowthTicks must be at least 1")
            if ((a.winnerRewards + a.loserRewards).any { it.value < 1 }) error("/arena/winnerRewards", "every reward amount must be at least 1")
        }
        definition.combat.npcs.let { n ->
            if (n.threatSwitchPercent != 0 && n.threatSwitchPercent !in 100..1000) error("/combat/npcs/threatSwitchPercent", "must be 0 (off) or 100 to 1000 (got ${n.threatSwitchPercent})")
            if (n.tauntThreatPercent !in 100..1000) error("/combat/npcs/tauntThreatPercent", "must be 100 to 1000 (got ${n.tauntThreatPercent})")
            if (n.healThreatPercent !in 0..1000) error("/combat/npcs/healThreatPercent", "must be 0 to 1000 (got ${n.healThreatPercent})")
        }
        definition.bestiary?.let { b ->
            if (b.statsAfterKills !in 1..10_000) error("/bestiary/statsAfterKills", "must be 1 to 10000 (got ${b.statsAfterKills})")
            if (b.dropsAfterKills !in 1..10_000) error("/bestiary/dropsAfterKills", "must be 1 to 10000 (got ${b.dropsAfterKills})")
        }
        definition.exploration?.let { e ->
            e.revealAreas.forEachIndexed { i, a ->
                if (a.name.isBlank()) error("/exploration/revealAreas/$i/name", "must not be blank")
                if (a.mapId < 1) error("/exploration/revealAreas/$i/mapId", "must be a map id of 1 or more (got ${a.mapId})")
                if (a.x < 0 || a.y < 0) error("/exploration/revealAreas/$i/x", "the top left corner must be 0 or more (got ${a.x}, ${a.y})")
                if (a.width < 1 || a.height < 1) error("/exploration/revealAreas/$i/width", "must cover at least one tile (got ${a.width} x ${a.height})")
            }
            if (e.revealAreas.map { it.name }.distinct().size != e.revealAreas.size) error("/exploration/revealAreas", "two areas share a name")
        }
        definition.guildWar?.let { w ->
            if (w.durationTicks !in 1..10_000_000) error("/guildWar/durationTicks", "must be 1 to 10000000 (got ${w.durationTicks})")
            if (w.intervalTicks != 0 && w.intervalTicks <= w.durationTicks) error("/guildWar/intervalTicks", "must be 0 (staff start only) or longer than durationTicks (got ${w.intervalTicks})")
            if (w.minDamage < 1) error("/guildWar/minDamage", "must be at least 1 (got ${w.minDamage})")
            if (w.rewardItems.any { it.value < 1 }) error("/guildWar/rewardItems", "every amount must be at least 1")
        }
        definition.guildBank?.let { b ->
            if (b.defaultWithdrawRank !in listOf("Founder", "Officer", "Member")) error("/guildBank/defaultWithdrawRank", "must be Founder, Officer or Member (got ${b.defaultWithdrawRank})")
            if (b.logEntries !in 1..500) error("/guildBank/logEntries", "must be 1 to 500 (got ${b.logEntries})")
            if (b.tabSlots !in 1..200) error("/guildBank/tabSlots", "must be 1 to 200 (got ${b.tabSlots})")
            if (b.limitDayTicks !in 1..100_000_000L) error("/guildBank/limitDayTicks", "must be 1 to 100000000 (got ${b.limitDayTicks})")
            for ((rank, limit) in b.withdrawLimits) {
                if (rank !in listOf("Officer", "Member")) error("/guildBank/withdrawLimits", "rank must be Officer or Member (got $rank); the founder has no limit")
                if (limit < 1) error("/guildBank/withdrawLimits/$rank", "must be at least 1 (got $limit)")
            }
            if (b.upgrades.any { it.cost < 0 || it.extraSlots < 1 }) error("/guildBank/upgrades", "every upgrade needs a cost of 0 or more and at least 1 extra slot")
            if (com.morgana.domain.item.Inventory.DEFAULT_BANK_SLOTS + b.upgrades.sumOf { it.extraSlots } > com.morgana.domain.item.Inventory.MAX_SLOTS_LIMIT) {
                error("/guildBank/upgrades", "the vault cannot grow past ${com.morgana.domain.item.Inventory.MAX_SLOTS_LIMIT} slots")
            }
            if (b.reachTiles !in 1..20) error("/guildBank/reachTiles", "must be 1 to 20 (got ${b.reachTiles})")
        }
        definition.ghost?.let { g ->
            if (g.autoReleaseTicks !in 0..1_000_000) error("/ghost/autoReleaseTicks", "must be 0 to 1000000 (got ${g.autoReleaseTicks})")
        }
        definition.ghost?.let { g ->
            if (g.deathWearPoints !in 0..100) error("/ghost/deathWearPoints", "must be 0 to 100 (got ${g.deathWearPoints})")
            if (g.selfReviveAfterTicks !in 0..1_000_000) error("/ghost/selfReviveAfterTicks", "must be 0 to 1000000 (got ${g.selfReviveAfterTicks})")
            if (g.selfRevivePercent !in 1..100) error("/ghost/selfRevivePercent", "must be 1 to 100 (got ${g.selfRevivePercent})")
        }
        definition.rested?.let { r ->
            if (r.poolPercentPerOfflineHour !in 0..1_000) error("/rested/poolPercentPerOfflineHour", "must be 0 to 1000 (got ${r.poolPercentPerOfflineHour})")
            if (r.poolCapPercent !in 0..10_000) error("/rested/poolCapPercent", "must be 0 to 10000 (got ${r.poolCapPercent})")
            if (r.bonusPercent !in 0..1_000) error("/rested/bonusPercent", "must be 0 to 1000 (got ${r.bonusPercent})")
            if (r.catchUpPercent !in 0..1_000) error("/rested/catchUpPercent", "must be 0 to 1000 (got ${r.catchUpPercent})")
            if (r.catchUpBelowLevel !in 0..definition.progression.maxLevel) error("/rested/catchUpBelowLevel", "must be 0 to the level cap (got ${r.catchUpBelowLevel})")
        }
        definition.dualWield?.let { d ->
            if (d.strikeChancePercent !in 0..100) error("/dualWield/strikeChancePercent", "must be 0 to 100 (got ${d.strikeChancePercent})")
            if (d.damagePercent !in 1..300) error("/dualWield/damagePercent", "must be 1 to 300 (got ${d.damagePercent})")
            if (d.enabled && definition.slots.none { it.id == EquipmentSlot.SHIELD.id }) error("/dualWield", "needs the SHIELD (off-hand) equipment slot")
        }
        definition.promotion?.let { p ->
            if (p.variable.isBlank()) error("/promotion/variable", "must not be blank")
            if (p.startName.isBlank()) error("/promotion/startName", "must not be blank")
            if (p.tiers.isEmpty() || p.tiers.size > 10) error("/promotion/tiers", "needs 1 to 10 tiers (got ${p.tiers.size})")
            var previous = 1
            p.tiers.forEachIndexed { i, t ->
                if (t.name.isBlank()) error("/promotion/tiers/$i/name", "must not be blank")
                if (t.minLevel !in 2..definition.progression.maxLevel) error("/promotion/tiers/$i/minLevel", "must be 2 to the maximum level ${definition.progression.maxLevel} (got ${t.minLevel})")
                if (t.minLevel < previous) error("/promotion/tiers/$i/minLevel", "must not be lower than the tier before it ($previous)")
                if (t.bonusStatPoints !in 0..10_000) error("/promotion/tiers/$i/bonusStatPoints", "must be 0 to 10000 (got ${t.bonusStatPoints})")
                previous = t.minLevel
            }
        }
        return issues
    }

    private fun checkNobilityAndBattlePower(definition: GameDefinition, error: (String, String) -> Unit) {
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

    private fun checkWeaponProficiency(definition: GameDefinition, error: (String, String) -> Unit) {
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

    private fun checkMasteryCurve(at: String, exponent: Double, softCapLevel: Int, maxLevel: Int, tailPermille: Int, error: (String, String) -> Unit) {
        if (exponent.isNaN() || exponent < 0.5 || exponent > 3.0) error("$at/levelCurveExponent", "must be 0.5 to 3.0 (got $exponent)")
        if (softCapLevel < 0 || softCapLevel > maxLevel) error("$at/softCapLevel", "must be 0 (none) to maxLevel $maxLevel (got $softCapLevel)")
        if (tailPermille !in 0..1000) error("$at/tailDamagePermillePerLevel", "must be 0 to 1000 (got $tailPermille)")
    }

    private fun checkGuildDonations(definition: GameDefinition, error: (String, String) -> Unit) {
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

    private fun checkSkillMastery(definition: GameDefinition, error: (String, String) -> Unit) {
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

    private fun checkLoot(definition: GameDefinition, error: (String, String) -> Unit) {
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

    private fun checkBoonsAndSkillTree(definition: GameDefinition, error: (String, String) -> Unit) {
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

    private fun checkClock(definition: GameDefinition, error: (String, String) -> Unit) {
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

    private fun checkTerritory(definition: GameDefinition, error: (String, String) -> Unit) {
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

    private fun checkPopulationScaling(definition: GameDefinition, error: (String, String) -> Unit) {
        val p = definition.populationScaling ?: return
        if (p.playersForFull !in 1..PopulationScalingDefinition.MAX_PLAYERS_FOR_FULL) error("/populationScaling/playersForFull", "must be 1 to ${PopulationScalingDefinition.MAX_PLAYERS_FOR_FULL} (got ${p.playersForFull})")
        if (p.floorPercent !in 1..100) error("/populationScaling/floorPercent", "must be 1 to 100 (got ${p.floorPercent})")
        if (p.exemptMapIds.any { it <= 0 }) error("/populationScaling/exemptMapIds", "map ids are 1 or more")
        if (p.exemptNpcIds.any { it <= 0 }) error("/populationScaling/exemptNpcIds", "npc ids are 1 or more")
    }

    private fun checkCombatStance(definition: GameDefinition, error: (String, String) -> Unit) {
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

    private fun checkWorldFlags(definition: GameDefinition, error: (String, String) -> Unit) {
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

    private fun checkVillagers(definition: GameDefinition, error: (String, String) -> Unit) {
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

    private fun checkFarming(definition: GameDefinition, error: (String, String) -> Unit) {
        val f = definition.farming ?: return
        val soil = definition.worldObjects?.kind(f.soilKind)
        if (soil == null) error("/farming/soilKind", "'${f.soilKind}' is not one of worldObjects.kinds")
        else if (soil.blocksMovement) error("/farming/soilKind", "'${f.soilKind}' blocks movement; soil must be walked over")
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

    private fun checkHousing(definition: GameDefinition, error: (String, String) -> Unit) {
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

    private fun checkWorldObjects(definition: GameDefinition, error: (String, String) -> Unit) {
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
        }
    }

    private fun checkClassPassives(definition: GameDefinition, error: (String, String) -> Unit) {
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

    private fun checkTuning(definition: GameDefinition, error: (String, String) -> Unit) {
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
    }

    private fun checkSchedules(definition: GameDefinition, error: (String, String) -> Unit) {
        val schedules = definition.schedules
        if (schedules.size > ScheduleDefinition.MAX_SCHEDULES) error("/schedules", "has ${schedules.size} schedules; the limit is ${ScheduleDefinition.MAX_SCHEDULES}")
        schedules.forEachIndexed { i, def ->
            if (schedules.indexOfFirst { it.id == def.id } != i) error("/schedules/$i/id", "schedule id '${def.id}' is used twice")
            for ((field, message) in ScheduleRules.structureProblems(def)) error("/schedules/$i/$field", message)
        }
    }

    private fun checkWeather(definition: GameDefinition, error: (String, String) -> Unit) {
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

    private fun checkOnboarding(definition: GameDefinition, error: (String, String) -> Unit) {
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
    private fun checkHud(definition: GameDefinition, error: (String, String) -> Unit) {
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

    private fun checkSprites(definition: GameDefinition, error: (String, String) -> Unit) {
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
        if (sprites.cellHeight.toLong() * SpriteProfile.DIRECTIONS > SpriteProfile.MAX_SHEET_EDGE) {
            error(
                "/sprites/cellHeight",
                "total sheet height (${sprites.sheetHeight}px) exceeds ${SpriteProfile.MAX_SHEET_EDGE}px limit"
            )
        }
    }

    private fun checkAttributes(definition: GameDefinition, error: (String, String) -> Unit) {
        if (definition.attributes.size > MAX_ATTRIBUTES) error("/attributes", "has ${definition.attributes.size} entries; the limit is $MAX_ATTRIBUTES")
        definition.attributes.forEachIndexed { i, a ->
            val at = "/attributes/$i"
            checkId("$at/id", a.id, definition, error, firstUse = definition.attributes.indexOfFirst { it.id == a.id } == i)
            checkText("$at/name", a.name, 40, error)
            if (a.short.length > 8) error("$at/short", "must be at most 8 characters")
            if (a.floor < 0) error("$at/floor", "must be 0 or more")
            val cap = a.effectiveCap
            if (cap > GameDefinition.ATTRIBUTE_HARD_CAP) error("$at/cap", "must be at most ${GameDefinition.ATTRIBUTE_HARD_CAP}")
            if (cap < a.floor) error("$at/cap", "must not be below the floor (${a.floor})")
            if (a.base < 0 || a.base > cap) error("$at/base", "must be between 0 and the cap ($cap)")
        }
    }

    private fun checkVitals(definition: GameDefinition, error: (String, String) -> Unit) {
        if (definition.vitals.isEmpty()) error("/vitals", "must declare at least one vital (one of them is the life vital)")
        if (definition.vitals.size > MAX_VITALS) error("/vitals", "has ${definition.vitals.size} entries; the limit is $MAX_VITALS")
        definition.vitals.forEachIndexed { i, v ->
            val at = "/vitals/$i"
            checkId("$at/id", v.id, definition, error, firstUse = definition.vitals.indexOfFirst { it.id == v.id } == i)
            checkText("$at/name", v.name, 40, error)
            if (v.short.length > 8) error("$at/short", "must be at most 8 characters")
            if (!GameDefinition.COLOR_PATTERN.matches(v.color)) error("$at/color", "must look like #rrggbb")
            v.regen?.let { r ->
                if (r.everyTicks !in 1..100_000) error("$at/regen/everyTicks", "must be between 1 and 100000")
            }
        }
        val lifeCount = definition.vitals.count { it.role == VitalRole.LIFE }
        if (lifeCount != 1) error("/vitals", "exactly one vital must have role \"life\" (found $lifeCount)")
    }

    /** Ids share one namespace because formulas use them as variable names. */
    private fun checkId(pointer: String, id: String, definition: GameDefinition, error: (String, String) -> Unit, firstUse: Boolean) {
        if (!GameDefinition.ID_PATTERN.matches(id)) {
            error(pointer, "'$id' must be lowercase letters, digits and '_' and start with a letter")
            return
        }
        if (id in GameDefinition.RESERVED_NAMES) error(pointer, "'$id' is a reserved name")
        val owners = definition.attributes.count { it.id == id } + definition.vitals.count { it.id == id }
        if (owners > 1 && firstUse) error(pointer, "'$id' is used more than once (attribute and vital ids share one namespace)")
        if (owners > 1 && !firstUse) error(pointer, "'$id' is a duplicate")
    }

    private fun checkText(pointer: String, text: String, max: Int, error: (String, String) -> Unit) {
        if (text.isBlank() || text.length > max) error(pointer, "must be 1 to $max characters")
    }

    /** Returns the max level to use for the trial evaluations (1 when it is invalid, so later checks still run). */
    private fun checkProgression(definition: GameDefinition, error: (String, String) -> Unit): Int {
        val p = definition.progression
        if (p.maxLevel !in 1..MAX_LEVEL_LIMIT) {
            error("/progression/maxLevel", "must be between 1 and $MAX_LEVEL_LIMIT")
            return 1
        }
        val table = p.xpTable
        when {
            table != null && p.xpExpr != null -> error("/progression", "give either xpTable or xpExpr, not both")
            table == null && p.xpExpr == null -> error("/progression", "give either xpTable or xpExpr")
            table != null -> {
                if (table.size != p.maxLevel - 1) error("/progression/xpTable", "needs maxLevel - 1 = ${p.maxLevel - 1} entries, found ${table.size}")
                table.forEachIndexed { i, xp ->
                    if (xp < 1) error("/progression/xpTable/$i", "must be at least 1")
                    if (i > 0 && xp < table[i - 1]) error("/progression/xpTable/$i", "must not be lower than the previous entry")
                }
            }
        }
        return p.maxLevel
    }

    // ---- formulas ----------------------------------------------------------------------------------------------

    private fun checkFormulas(definition: GameDefinition, maxLevel: Int, error: (String, String) -> Unit) {
        val attributes = definition.attributes.filter { GameDefinition.ID_PATTERN.matches(it.id) }
        // An attribute with a nonsensical floor or cap is reported on its own; here it just needs a usable, non-empty range.
        fun rangeOf(a: AttributeDefinition): LongRange {
            val low = a.floor.coerceIn(0, GameDefinition.ATTRIBUTE_HARD_CAP)
            val high = a.effectiveCap.coerceIn(low, GameDefinition.ATTRIBUTE_HARD_CAP)
            return low.toLong()..high.toLong()
        }
        fun attributeRanges(prefix: String): Map<String, LongRange> = attributes.associate { prefix + it.id to rangeOf(it) }

        val self = attributeRanges("") + mapOf("level" to 1L..maxLevel.toLong())
        val attacker = attributeRanges("a.")
        val defender = attributeRanges("d.")
        val boolean = 0L..1L
        val itemValue = 0L..MAX_ITEM_VALUE

        definition.vitals.forEachIndexed { i, v ->
            val at = "/vitals/$i"
            formula("$at/max", v.max, self + ("bonus" to 0L..MAX_BONUS), error)
            v.regen?.let { formula("$at/regen/amount", it.amount, self, error) }
        }
        definition.progression.xpExpr?.let { source ->
            val parsed = formula("/progression/xpExpr", source, mapOf("level" to 1L..maxLevel.toLong()), error)
            if (parsed != null) {
                for (level in 1 until maxLevel) {
                    val xp = try { parsed.evaluate { name -> if (name == "level") level.toLong() else null } } catch (e: FormulaEvaluationException) { break }
                    if (xp < 1) { error("/progression/xpExpr", "gives $xp at level $level; it must be at least 1"); break }
                }
            }
        }

        val c = definition.combat
        val melee = attacker + defender + mapOf("weapon" to itemValue, "armor" to itemValue, "crit" to boolean)
        formula("/combat/melee", c.melee, melee, error)
        formula("/combat/ranged", c.ranged, melee + ("ammo" to itemValue), error)
        formula("/combat/spell", c.spell, attacker + defender + mapOf("basePower" to itemValue, "scales" to boolean, "heals" to boolean), error)
        formula("/combat/critChanceBp", c.critChanceBp, attacker, error)
        formula("/combat/dodgeChanceBp", c.dodgeChanceBp, attacker + defender, error)
    }

    /**
     * Parses [source], checks every name it reads against [ranges], and trial-evaluates it. Returns the formula when it parsed (even if
     * the trial found problems), or null when it did not parse.
     */
    private fun formula(
        pointer: String,
        source: String,
        ranges: Map<String, LongRange>,
        error: (String, String) -> Unit
    ): Formula? {
        val parsed = try {
            Formula.parse(source)
        } catch (e: FormulaException) {
            error(pointer, if (e.position >= 0) "${e.message} (at character ${e.position})" else e.message.orEmpty())
            return null
        }
        var usable = true
        for (name in parsed.variables) {
            if (name !in ranges) {
                error(pointer, "uses '$name', which is not available here (available: ${ranges.keys.sorted().joinToString()})")
                usable = false
            }
        }
        for (step in parsed.stepNames) {
            if (step in ranges || step in GameDefinition.RESERVED_NAMES) {
                error(pointer, "the step name '$step' is already a variable or a reserved name")
                usable = false
            }
        }
        if (usable) trialEvaluate(pointer, parsed, ranges, error)
        return parsed
    }

    private fun trialEvaluate(pointer: String, formula: Formula, ranges: Map<String, LongRange>, error: (String, String) -> Unit) {
        val names = formula.variables
        if (names.isEmpty()) {
            try { formula.evaluate { null } } catch (e: FormulaEvaluationException) { error(pointer, "fails: ${e.message}") }
            return
        }
        for (combination in combinations(names.map { ranges.getValue(it) })) {
            val values = HashMap<String, Long>()
            names.forEachIndexed { i, name -> values[name] = combination[i] }
            try {
                formula.evaluate { values[it] }
            } catch (e: FormulaEvaluationException) {
                error(pointer, "fails when ${values.entries.sortedBy { it.key }.joinToString { "${it.key}=${it.value}" }}: ${e.message}")
                return
            }
        }
    }

    /** Sample points per input (extremes plus a few inside), falling back to extremes only when there would be too many combinations. */
    private fun combinations(ranges: List<LongRange>): Sequence<LongArray> {
        fun samples(r: LongRange, detailed: Boolean): List<Long> =
            if (r.first == r.last) listOf(r.first)
            else if (detailed) listOf(r.first, r.first + 1, (r.first + r.last) / 2, r.last - 1, r.last).distinct().filter { it in r }
            else listOf(r.first, r.last)

        val detailed = ranges.map { samples(it, true) }
        if (detailed.fold(1L) { acc, s -> acc * s.size } <= MAX_COMBINATIONS) return product(detailed)
        val extremes = ranges.map { samples(it, false) }
        if (extremes.fold(1L) { acc, s -> acc * s.size } <= MAX_COMBINATIONS) return product(extremes)
        // Too many inputs for a full grid: all lowest, all highest, and each input alone at the opposite extreme.
        val lows = LongArray(ranges.size) { ranges[it].first }
        val highs = LongArray(ranges.size) { ranges[it].last }
        val list = mutableListOf(lows, highs)
        for (i in ranges.indices) {
            list += lows.copyOf().also { it[i] = highs[i] }
            list += highs.copyOf().also { it[i] = lows[i] }
        }
        return list.asSequence()
    }

    /** Every combination of one value from each list, as an odometer (first list varies slowest). */
    private fun product(lists: List<List<Long>>): Sequence<LongArray> = sequence {
        val position = IntArray(lists.size)
        while (true) {
            yield(LongArray(lists.size) { lists[it][position[it]] })
            var i = lists.size - 1
            while (i >= 0 && ++position[i] == lists[i].size) { position[i] = 0; i-- }
            if (i < 0) break
        }
    }

    private val GAME_ID = Regex("[a-z][a-z0-9_-]*")
}
