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
        definition.ui?.let { validateUiProfile(it, definition.hud) { pointer, message -> error(pointer, message) } }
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
            if (c.pvpDamagePercent !in 1..1_000) error("/combat/pvpDamagePercent", "must be 1 to 1000 (got ${c.pvpDamagePercent})")
            if (c.partyXpBonusPercent !in 0..1_000) error("/combat/partyXpBonusPercent", "must be 0 to 1000 (got ${c.partyXpBonusPercent})")
            if (c.npcs.pathfindMaxNodes !in 16..4096) error("/combat/npcs/pathfindMaxNodes", "must be 16 to 4096 (got ${c.npcs.pathfindMaxNodes})")
            if (c.npcs.pathfindRepathTicks !in 1..100) error("/combat/npcs/pathfindRepathTicks", "must be 1 to 100 (got ${c.npcs.pathfindRepathTicks})")
        }
        definition.exploration?.let { e ->
            if (e.visionRadiusTiles !in ExplorationDefinition.MIN_VISION_RADIUS..ExplorationDefinition.MAX_VISION_RADIUS) {
                error("/exploration/visionRadiusTiles", "must be ${ExplorationDefinition.MIN_VISION_RADIUS} to ${ExplorationDefinition.MAX_VISION_RADIUS} (got ${e.visionRadiusTiles})")
            }
        }
        definition.turns?.let { t ->
            if (t.turnDurationTicks !in 10..72_000) {
                error("/turns/turnDurationTicks", "must be 10 to 72000 (got ${t.turnDurationTicks})")
            }
            if (t.phases.isEmpty() || t.phases.size > 16) {
                error("/turns/phases", "must contain 1 to 16 phase names (got ${t.phases.size})")
            } else if (t.phases.any { it.isBlank() || it.length > 32 } || t.phases.toSet().size != t.phases.size) {
                error("/turns/phases", "phase names must be unique non-blank strings up to 32 characters")
            }
        }
        definition.swarm?.let { s ->
            if (s.maxEntitiesPerMap !in 1..4096) {
                error("/swarm/maxEntitiesPerMap", "must be 1 to 4096 (got ${s.maxEntitiesPerMap})")
            }
            if (s.contactDamageCooldownTicks !in 1..200) {
                error("/swarm/contactDamageCooldownTicks", "must be 1 to 200 (got ${s.contactDamageCooldownTicks})")
            }
            if (!s.separationRadiusTiles.isFinite() || s.separationRadiusTiles !in 0.1f..4.0f) {
                error("/swarm/separationRadiusTiles", "must be 0.1 to 4.0 (got ${s.separationRadiusTiles})")
            }
            if (!s.defaultSpeedTilesPerSec.isFinite() || s.defaultSpeedTilesPerSec !in 0.1f..30.0f) {
                error("/swarm/defaultSpeedTilesPerSec", "must be 0.1 to 30.0 (got ${s.defaultSpeedTilesPerSec})")
            }
        }
        definition.simulation?.let { s ->
            if (s.tickRateHz !in SimulationDefinition.VALID_TICK_RATES) {
                error(
                    "/simulation/tickRateHz",
                    "must be one of ${SimulationDefinition.VALID_TICK_RATES.sorted().joinToString()} (got ${s.tickRateHz})"
                )
            }
        }
        definition.physics?.let { p ->
            fun floatRange(field: String, v: Float, min: Float, max: Float) {
                if (!v.isFinite() || v !in min..max) error("/physics/$field", "must be $min to $max (got $v)")
            }
            floatRange("gravityPxPerSec2", p.gravityPxPerSec2, 100f, 4000f)
            floatRange("maxFallSpeedPxPerSec", p.maxFallSpeedPxPerSec, 60f, 2400f)
            floatRange("jumpVelocityPxPerSec", p.jumpVelocityPxPerSec, 60f, 2400f)
            floatRange("maxRunSpeedPxPerSec", p.maxRunSpeedPxPerSec, 32f, 1600f)
            floatRange("groundAccelPxPerSec2", p.groundAccelPxPerSec2, 100f, 8000f)
            floatRange("airAccelPxPerSec2", p.airAccelPxPerSec2, 50f, 8000f)
            floatRange("groundFrictionPxPerSec2", p.groundFrictionPxPerSec2, 100f, 8000f)
            floatRange("ladderSpeedPxPerSec", p.ladderSpeedPxPerSec, 32f, 800f)
            if (p.coyoteTicks !in 0..30) error("/physics/coyoteTicks", "must be 0 to 30 (got ${p.coyoteTicks})")
            if (p.jumpBufferTicks !in 0..30) error("/physics/jumpBufferTicks", "must be 0 to 30 (got ${p.jumpBufferTicks})")
            if (p.maxAirJumps !in 0..5) error("/physics/maxAirJumps", "must be 0 to 5 (got ${p.maxAirJumps})")
            if (p.bouncePercent !in 0..100) error("/physics/bouncePercent", "must be 0 to 100 (got ${p.bouncePercent})")
        }
        definition.lighting?.let { l ->
            if (!l.shadowSoftness.isFinite() || l.shadowSoftness !in 0f..1f) {
                error("/lighting/shadowSoftness", "must be 0.0 to 1.0 (got ${l.shadowSoftness})")
            }
            if (!l.bloomIntensity.isFinite() || l.bloomIntensity !in 0f..1f) {
                error("/lighting/bloomIntensity", "must be 0.0 to 1.0 (got ${l.bloomIntensity})")
            }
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
    internal fun checkId(pointer: String, id: String, definition: GameDefinition, error: (String, String) -> Unit, firstUse: Boolean) {
        if (!GameDefinition.ID_PATTERN.matches(id)) {
            error(pointer, "'$id' must be lowercase letters, digits and '_' and start with a letter")
            return
        }
        if (id in GameDefinition.RESERVED_NAMES) error(pointer, "'$id' is a reserved name")
        val owners = definition.attributes.count { it.id == id } + definition.vitals.count { it.id == id }
        if (owners > 1 && firstUse) error(pointer, "'$id' is used more than once (attribute and vital ids share one namespace)")
        if (owners > 1 && !firstUse) error(pointer, "'$id' is a duplicate")
    }

    internal fun checkText(pointer: String, text: String, max: Int, error: (String, String) -> Unit) {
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
        formula("/combat/damageTaken", c.damageTaken, defender + mapOf("damage" to itemValue, "armor" to itemValue), error)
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

    internal val GAME_ID = Regex("[a-z][a-z0-9_-]*")
}
