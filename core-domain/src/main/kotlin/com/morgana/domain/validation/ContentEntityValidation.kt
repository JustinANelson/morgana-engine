package com.morgana.domain.validation

import com.morgana.domain.content.ActionSkillDefinition
import com.morgana.domain.content.AnimationDefinition
import com.morgana.domain.content.WeaponSetDefinition
import com.morgana.domain.content.ClassDefinition
import com.morgana.domain.content.ContentSchema
import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.content.RecipeDefinition
import com.morgana.domain.content.ResourceDefinition
import com.morgana.domain.content.ShopDefinition
import com.morgana.domain.content.SpellDefinition
import com.morgana.domain.content.SpellTargetType
import com.morgana.domain.event.CommonEventDefinition
import com.morgana.domain.event.CommonEventTrigger
import com.morgana.domain.event.EventCommand
import com.morgana.domain.event.GearUpgradeKind
import com.morgana.domain.event.EventCondition
import com.morgana.domain.event.EventConditionType
import com.morgana.domain.event.EventDefinition
import com.morgana.domain.event.QuestDefinition
import com.morgana.domain.event.QuestObjectiveType
import com.morgana.domain.game.GameDefinition
import com.morgana.domain.game.VitalRole
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemStack
import com.morgana.domain.map.TileAnimation
import com.morgana.domain.map.FloorGeneration
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.spatial.Direction
import kotlinx.serialization.Serializable


// ---- Classes -------------------------------------------------------------------------
internal fun ContentValidator.Collector.cls(c: ClassDefinition) {
    val col = ContentCollection.CLASSES
    common(col, c.id, c.name, c.schemaVersion)
    val start = cat.maps[c.startMapId]
    if (start == null) error(col, c.id, "/startMapId", "missing_reference", "Start map ${c.startMapId} does not exist")
    else if (!start.isInBounds(c.startX, c.startY)) error(col, c.id, "/startX", "out_of_bounds", "Start (${c.startX},${c.startY}) is outside map ${start.id}")
    if (c.spriteIds.isEmpty()) error(col, c.id, "/spriteIds", "empty_list", "A class needs at least one sprite id")
    c.startingItems.forEachIndexed { i, s -> itemRef(col, c.id, "/startingItems/$i/itemId", s.itemId, optional = false) }
    c.startingSpellIds.forEachIndexed { i, s ->
        ref(col, c.id, "/startingSpellIds/$i", ContentCollection.SPELLS, s, s in cat.spells, optional = false)
    }
    c.baseAttributes.keys.forEach { attrId ->
        if (game.attributes.none { it.id == attrId }) {
            error(col, c.id, "/baseAttributes/$attrId", "unknown_attribute", "Unknown attribute '$attrId'")
        }
    }
}

// ---- Items ---------------------------------------------------------------------------
internal fun ContentValidator.Collector.item(d: ItemDefinition) {
    val col = ContentCollection.ITEMS
    common(col, d.id, d.name, d.schemaVersion)
    if (d.maxStack < 1) error(col, d.id, "/maxStack", "out_of_range", "maxStack must be >= 1")
    if (d.stackable && d.maxStack < 2) warn(col, d.id, "/maxStack", "suspicious_stack", "stackable item has maxStack ${d.maxStack}")
    if (d.price < 0) error(col, d.id, "/price", "out_of_range", "price must be >= 0")
    if (d.mountSpeedPercent != 0 && d.mountSpeedPercent !in 101..200) error(col, d.id, "/mountSpeedPercent", "out_of_range", "mountSpeedPercent must be 0 (not a mount) or 101 to 200")
    if (d.levelReq < 1) error(col, d.id, "/levelReq", "out_of_range", "levelReq must be >= 1")
    d.equipmentSlotOrNull()?.let { slot ->
        if (d.equipSlot.isNotBlank() && !com.morgana.domain.item.EquipmentSlot.ID_PATTERN.matches(d.equipSlot)) {
            error(col, d.id, "/equipSlot", "invalid_slot", "equipSlot must be upper-case letters, digits and underscores (got \"${d.equipSlot}\")")
        } else if (!game.hasSlot(slot)) {
            error(col, d.id, "/equipSlot", "unknown_slot", "this game has no equipment slot \"${slot.id}\" (slots: ${game.slots.joinToString { it.id }})")
        }
    }
    ref(col, d.id, "/teachSpellId", ContentCollection.SPELLS, d.teachSpellId, d.teachSpellId in cat.spells)
    d.grantedActionSkillIds.forEachIndexed { i, sid ->
        ref(col, d.id, "/grantedActionSkillIds/$i", ContentCollection.ACTION_SKILLS, sid, sid in cat.actionSkills, optional = false)
    }
    if (d.grantedActionSkillIds.isNotEmpty() && d.equipmentSlotOrNull() == null) {
        error(col, d.id, "/grantedActionSkillIds", "not_gear", "only gear that can be worn may grant action skills")
    }
    if (d.skillLearnUses < 0 || d.skillLearnUses > 100_000) {
        error(col, d.id, "/skillLearnUses", "out_of_range", "skillLearnUses must be 0..100000 (got ${d.skillLearnUses})")
    }
    if (d.skillLearnUses > 0 && d.grantedActionSkillIds.isEmpty()) {
        warn(col, d.id, "/skillLearnUses", "learn_uses_without_skills", "skillLearnUses does nothing without grantedActionSkillIds")
    }
    if (d.adoptPetNpcId > 0) {
        ref(col, d.id, "/adoptPetNpcId", ContentCollection.NPCS, d.adoptPetNpcId, d.adoptPetNpcId in cat.npcs)
        if (d.adoptPetNpcId in cat.npcs && cat.npcs.getValue(d.adoptPetNpcId).pet == null) error(col, d.id, "/adoptPetNpcId", "not_a_pet", "NPC ${d.adoptPetNpcId} has no pet section, so it cannot be adopted")
    }
    if (d.warpMapId > 0) {
        val dest = cat.maps[d.warpMapId]
        if (dest == null) mapLink(col, d.id, "/warpMapId", d.warpMapId, "Warp item")
        else if (!dest.isInBounds(d.warpX, d.warpY)) error(col, d.id, "/warpX", "out_of_bounds", "Warp target outside map ${dest.id}")
    }
    itemRef(col, d.id, "/requiredAmmoItemId", d.requiredAmmoItemId)
    if (d.nextTierItemId > 0) {
        val next = cat.items[d.nextTierItemId]
        when {
            next == null -> itemRef(col, d.id, "/nextTierItemId", d.nextTierItemId, optional = false)
            next.equipmentSlotOrNull() == null || next.equipmentSlotOrNull() != d.equipmentSlotOrNull() ->
                error(col, d.id, "/nextTierItemId", "wrong_slot", "nextTierItemId must be gear for the same equipment slot")
            next.id == d.id -> error(col, d.id, "/nextTierItemId", "self_reference", "an item cannot be its own next tier")
        }
    }
    d.upgradeCost?.let { cost ->
        if (d.nextTierItemId <= 0) warn(col, d.id, "/upgradeCost", "upgrade_cost_without_next", "an upgrade cost needs nextTierItemId")
        if (cost.gold < 0) error(col, d.id, "/upgradeCost/gold", "out_of_range", "gold must be 0 or more")
        cost.materials.forEach { (id, amount) ->
            itemRef(col, d.id, "/upgradeCost/materials/$id", id, optional = false)
            if (amount < 1) error(col, d.id, "/upgradeCost/materials/$id", "out_of_range", "amount must be 1 or more")
        }
    }
    if (d.sockets !in 0..ItemStack.MAX_SOCKETS) error(col, d.id, "/sockets", "out_of_range", "sockets must be 0 to ${ItemStack.MAX_SOCKETS}")
    d.gem?.let { gem ->
        gem.attributeBonuses.keys.forEach { attrId ->
            if (game.attributes.none { it.id == attrId }) error(col, d.id, "/gem/attributeBonuses/$attrId", "unknown_attribute", "Unknown attribute '$attrId'")
        }
        if (gem.isEmpty) warn(col, d.id, "/gem", "empty_gem", "gem adds nothing")
        if (!d.isEffectivelyStackable) warn(col, d.id, "/gem", "gem_not_stackable", "a gem should be a stackable MATERIAL so it can sit in the bag")
    }
    ref(col, d.id, "/animationId", ContentCollection.ANIMATIONS, d.animationId, d.animationId in cat.animations)
    if (d.paperdollTintHex != null && !GameDefinition.COLOR_PATTERN.matches(d.paperdollTintHex)) {
        error(col, d.id, "/paperdollTintHex", "invalid_color", "paperdollTintHex must look like #rrggbb")
    }
    d.paperdollClassTints.forEach { (classId, hex) ->
        ref(col, d.id, "/paperdollClassTints", ContentCollection.CLASSES, classId, classId in cat.classes, optional = false)
        if (!GameDefinition.COLOR_PATTERN.matches(hex)) error(col, d.id, "/paperdollClassTints/$classId", "invalid_color", "paperdollClassTints colours must look like #rrggbb")
    }
    d.classReqIds.forEach { ref(col, d.id, "/classReqIds", ContentCollection.CLASSES, it, it in cat.classes, optional = false) }
    d.attributeReq.keys.forEach { attrId ->
        if (game.attributes.none { it.id == attrId }) error(col, d.id, "/attributeReq/$attrId", "unknown_attribute", "Unknown attribute '$attrId'")
    }
    d.attributeBonuses.keys.forEach { attrId ->
        if (game.attributes.none { it.id == attrId }) error(col, d.id, "/attributeBonuses/$attrId", "unknown_attribute", "Unknown attribute '$attrId'")
    }
    d.vitalMaxBonuses.keys.forEach { vitalId ->
        if (game.vitals.none { it.id == vitalId }) error(col, d.id, "/vitalMaxBonuses/$vitalId", "unknown_vital", "Unknown vital '$vitalId'")
    }
    d.restore.keys.forEach { vitalId ->
        if (game.vitals.none { it.id == vitalId }) error(col, d.id, "/restore/$vitalId", "unknown_vital", "Unknown vital '$vitalId'")
    }
}

// ---- NPCs ----------------------------------------------------------------------------
internal fun ContentValidator.Collector.npc(n: NpcDefinition) {
    val col = ContentCollection.NPCS
    common(col, n.id, n.name, n.schemaVersion)
    val lifeVital = game.vitals.firstOrNull { it.role == VitalRole.LIFE }
    val lifeHp = lifeVital?.let { n.vitals[it.id] } ?: 0
    if (lifeHp < 1) error(col, n.id, "/vitals/${lifeVital?.id ?: "hp"}", "out_of_range", "Life vital must be >= 1")
    if (n.level < 1) error(col, n.id, "/level", "out_of_range", "level must be >= 1")
    if (n.footprintWidth !in 1..8) error(col, n.id, "/footprintWidth", "out_of_range", "footprintWidth must be 1 to 8")
    if (n.footprintHeight !in 1..8) error(col, n.id, "/footprintHeight", "out_of_range", "footprintHeight must be 1 to 8")
    ref(col, n.id, "/shopId", ContentCollection.SHOPS, n.shopId, n.shopId in cat.shops)
    ref(col, n.id, "/eventId", ContentCollection.EVENTS, n.eventId, n.eventId in cat.events)
    ref(col, n.id, "/animationId", ContentCollection.ANIMATIONS, n.animationId, n.animationId in cat.animations)
    if (n.behavior == NpcBehavior.SHOPKEEPER && n.shopId == 0) error(col, n.id, "/shopId", "missing_required", "SHOPKEEPER NPC needs a shopId")
    if (n.behavior == NpcBehavior.QUEST_GIVER && n.eventId == 0) warn(col, n.id, "/eventId", "missing_required", "QUEST_GIVER NPC has no eventId")
    if (n.guildWarRole.isNotEmpty() && n.guildWarRole !in com.morgana.domain.game.GuildWarDefinition.ROLES) error(col, n.id, "/guildWarRole", "invalid_value", "guildWarRole must be blank, POLE or GATE")
    n.spellIds.forEachIndexed { i, s -> ref(col, n.id, "/spellIds/$i", ContentCollection.SPELLS, s, s in cat.spells, optional = false) }
    n.pet?.let { p ->
        if (n.behavior != com.morgana.domain.content.NpcBehavior.FRIENDLY_ROAM) error(col, n.id, "/behavior", "pet_not_friendly", "A pet NPC must have behavior FRIENDLY_ROAM so nothing attacks it")
        if (p.maxLevel !in 1..99) error(col, n.id, "/pet/maxLevel", "out_of_range", "maxLevel must be 1 to 99")
        if (p.xpPerLevel !in 1..1_000_000) error(col, n.id, "/pet/xpPerLevel", "out_of_range", "xpPerLevel must be 1 to 1000000")
        if (p.xpSharePercent !in 0..1000) error(col, n.id, "/pet/xpSharePercent", "out_of_range", "xpSharePercent must be 0 to 1000")
        if (p.damagePerLevelPercent !in 0..1000) error(col, n.id, "/pet/damagePerLevelPercent", "out_of_range", "damagePerLevelPercent must be 0 to 1000")
        if (p.followDistance !in 1..10) error(col, n.id, "/pet/followDistance", "out_of_range", "followDistance must be 1 to 10")
    }
    n.aura?.let { a ->
        val ra = com.morgana.domain.content.NpcAura
        if (a.style !in ra.STYLES) error(col, n.id, "/aura/style", "unknown_style", "style must be one of ${ra.STYLES.joinToString()}")
        if (!ContentValidator.HEX_COLOR.matches(a.colorHex) || a.colorHex.length != 7) error(col, n.id, "/aura/colorHex", "invalid_color", "Expected #RRGGBB, got '${a.colorHex}'")
        if (a.radiusPixels !in ra.RADIUS) error(col, n.id, "/aura/radiusPixels", "out_of_range", "radiusPixels must be 8 to 256")
        if (a.rings !in ra.RINGS) error(col, n.id, "/aura/rings", "out_of_range", "rings must be 1 to 4")
        if (a.glyphsPerRing !in ra.GLYPHS) error(col, n.id, "/aura/glyphsPerRing", "out_of_range", "glyphsPerRing must be 3 to 48")
        if (a.turnMillis !in ra.TURN_MILLIS) error(col, n.id, "/aura/turnMillis", "out_of_range", "turnMillis must be 500 to 120000")
    }
    n.companion?.let { c ->
        if (n.behavior != com.morgana.domain.content.NpcBehavior.FRIENDLY_ROAM) error(col, n.id, "/behavior", "companion_not_friendly", "A companion NPC must have behavior FRIENDLY_ROAM so nothing attacks it")
        if (n.pet != null) error(col, n.id, "/companion", "pet_and_companion", "An NPC cannot be both a pet and a companion")
        if (c.followDistance !in 1..10) error(col, n.id, "/companion/followDistance", "out_of_range", "followDistance must be 1 to 10")
        if (c.engageRangeTiles !in 0..16) error(col, n.id, "/companion/engageRangeTiles", "out_of_range", "engageRangeTiles must be 0 to 16")
        if (c.attackRangeTiles !in 1..10) error(col, n.id, "/companion/attackRangeTiles", "out_of_range", "attackRangeTiles must be 1 to 10")
        if (c.damagePerOwnerLevelPercent !in 0..1000) error(col, n.id, "/companion/damagePerOwnerLevelPercent", "out_of_range", "damagePerOwnerLevelPercent must be 0 to 1000")
        if (c.regroupTiles !in 4..40) error(col, n.id, "/companion/regroupTiles", "out_of_range", "regroupTiles must be 4 to 40")
        if (c.attackAnimationId != 0) ref(col, n.id, "/companion/attackAnimationId", ContentCollection.ANIMATIONS, c.attackAnimationId, c.attackAnimationId in cat.animations)
    }
    n.encounter?.let { enc ->
        if (enc.phases.isEmpty()) error(col, n.id, "/encounter/phases", "missing_required", "A boss encounter needs at least one phase")
        if (enc.lockoutTicks < 0) error(col, n.id, "/encounter/lockoutTicks", "out_of_range", "lockoutTicks must be 0 or more")
        if (enc.enrageAfterTicks !in 0..720000) error(col, n.id, "/encounter/enrageAfterTicks", "out_of_range", "enrageAfterTicks must be 0 (never) to 720000 (ten hours)")
        if (enc.enrageAttackPercent !in 10..1000) error(col, n.id, "/encounter/enrageAttackPercent", "out_of_range", "enrageAttackPercent must be 10 to 1000")
        if (enc.enrageMoveSpeedPercent !in 10..1000) error(col, n.id, "/encounter/enrageMoveSpeedPercent", "out_of_range", "enrageMoveSpeedPercent must be 10 to 1000")
        var previous = Int.MAX_VALUE
        enc.phases.forEachIndexed { pi, ph ->
            val p = "/encounter/phases/$pi"
            if (ph.fromLifePercent !in 1..100) error(col, n.id, "$p/fromLifePercent", "out_of_range", "fromLifePercent must be 1 to 100")
            if (ph.fromLifePercent >= previous) error(col, n.id, "$p/fromLifePercent", "phase_order", "Phases must go down in life percent (each lower than the one before)")
            previous = ph.fromLifePercent
            if (ph.attackPercent !in 10..1000) error(col, n.id, "$p/attackPercent", "out_of_range", "attackPercent must be 10 to 1000")
            if (ph.moveSpeedPercent !in 10..1000) error(col, n.id, "$p/moveSpeedPercent", "out_of_range", "moveSpeedPercent must be 10 to 1000")
            ph.summonNpcIds.forEachIndexed { si, id -> ref(col, n.id, "$p/summonNpcIds/$si", ContentCollection.NPCS, id, id in cat.npcs, optional = false) }
            ph.abilities.forEachIndexed { ai, ab ->
                val ap = "$p/abilities/$ai"
                ref(col, n.id, "$ap/spellId", ContentCollection.SPELLS, ab.spellId, ab.spellId in cat.spells, optional = false)
                if (ab.radiusTiles !in 0..20) error(col, n.id, "$ap/radiusTiles", "out_of_range", "radiusTiles must be 0 to 20")
                if (ab.windUpTicks !in 1..2000) error(col, n.id, "$ap/windUpTicks", "out_of_range", "windUpTicks must be 1 to 2000")
                if (ab.cooldownTicks !in 1..100000) error(col, n.id, "$ap/cooldownTicks", "out_of_range", "cooldownTicks must be 1 to 100000")
            }
        }
    }
    n.drops.forEachIndexed { i, d ->
        itemRef(col, n.id, "/drops/$i/itemId", d.itemId, optional = false)
        if (d.chancePerMillion !in 0..1_000_000) error(col, n.id, "/drops/$i/chancePerMillion", "out_of_range", "chancePerMillion must be 0..1000000")
        if (d.chanceBasisPoints !in 0..10000) error(col, n.id, "/drops/$i/chanceBasisPoints", "out_of_range", "chanceBasisPoints must be 0..10000")
        if (d.minAmount < 1 || d.maxAmount < d.minAmount) error(col, n.id, "/drops/$i", "out_of_range", "Require 1 <= minAmount <= maxAmount")
    }
    n.attributes.keys.forEach { attrId ->
        if (game.attributes.none { it.id == attrId }) error(col, n.id, "/attributes/$attrId", "unknown_attribute", "Unknown attribute '$attrId'")
    }
    n.vitals.keys.forEach { vitalId ->
        if (game.vitals.none { it.id == vitalId }) error(col, n.id, "/vitals/$vitalId", "unknown_vital", "Unknown vital '$vitalId'")
    }
}

// ---- Spells --------------------------------------------------------------------------
internal fun ContentValidator.Collector.spell(s: SpellDefinition) {
    val col = ContentCollection.SPELLS
    common(col, s.id, s.name, s.schemaVersion)
    val lifeVital = game.vitals.firstOrNull { it.role == VitalRole.LIFE }
    s.costs.forEach { (vitalId, cost) ->
        if (game.vitals.none { it.id == vitalId }) error(col, s.id, "/costs/$vitalId", "unknown_vital", "Unknown vital '$vitalId'")
        if (cost < 0) error(col, s.id, "/costs/$vitalId", "out_of_range", "Cost must be >= 0")
        if (lifeVital != null && vitalId == lifeVital.id) error(col, s.id, "/costs/$vitalId", "invalid_cost", "Spell costs may not name the life vital")
    }
    if (s.cooldownTicks < 0 || s.castTimeTicks < 0) error(col, s.id, "/cooldownTicks", "out_of_range", "Timings must be >= 0")
    if (s.targetType == SpellTargetType.WARP) {
        val dest = cat.maps[s.warpMapId]
        if (dest == null) mapLink(col, s.id, "/warpMapId", s.warpMapId, "Warp spell")
        else if (!dest.isInBounds(s.warpX, s.warpY)) error(col, s.id, "/warpX", "out_of_bounds", "Warp target outside map ${dest.id}")
    }
    if ((s.targetType == SpellTargetType.AOE_SELF_CENTERED || s.targetType == SpellTargetType.AOE_TARGET_CENTERED || s.targetType == SpellTargetType.GROUND_AOE) && s.aoeRadiusTiles < 1) {
        warn(col, s.id, "/aoeRadiusTiles", "suspicious_value", "AoE spell has radius ${s.aoeRadiusTiles}")
    }
    if (s.groupTarget && s.targetType != SpellTargetType.SELF) error(col, s.id, "/groupTarget", "invalid_value", "groupTarget only works on SELF spells")
    if (s.cleanses && s.targetType != SpellTargetType.SELF) error(col, s.id, "/cleanses", "invalid_value", "cleanses only works on SELF spells")
    ref(col, s.id, "/animationId", ContentCollection.ANIMATIONS, s.animationId, s.animationId in cat.animations)
    s.classReqIds.forEach { ref(col, s.id, "/classReqIds", ContentCollection.CLASSES, it, it in cat.classes, optional = false) }
}

// ---- Shops ---------------------------------------------------------------------------
internal fun ContentValidator.Collector.shop(s: ShopDefinition) {
    val col = ContentCollection.SHOPS
    common(col, s.id, s.name, s.schemaVersion)
    if (s.buyRatePercent < 0 || s.sellRatePercent < 0) error(col, s.id, "/buyRatePercent", "out_of_range", "Rates must be >= 0")
    itemRef(col, s.id, "/currencyItemId", s.currencyItemId, optional = false)
    s.entries.forEachIndexed { i, e ->
        itemRef(col, s.id, "/entries/$i/itemId", e.itemId, optional = false)
        itemRef(col, s.id, "/entries/$i/currencyItemId", e.currencyItemId, optional = false)
        if (e.amount < 1) error(col, s.id, "/entries/$i/amount", "out_of_range", "amount must be >= 1")
    }
}

// ---- Resources -----------------------------------------------------------------------
internal fun ContentValidator.Collector.resource(r: ResourceDefinition) {
    val col = ContentCollection.RESOURCES
    common(col, r.id, r.name, r.schemaVersion)
    itemRef(col, r.id, "/rewardItemId", r.rewardItemId, optional = false)
    if (r.minYield < 1 || r.maxYield < r.minYield) error(col, r.id, "/maxYield", "out_of_range", "Require 1 <= minYield <= maxYield")
    if (r.maxHealth < 1) error(col, r.id, "/maxHealth", "out_of_range", "maxHealth must be >= 1")
    ref(col, r.id, "/animationId", ContentCollection.ANIMATIONS, r.animationId, r.animationId in cat.animations)
}

// ---- Recipes -------------------------------------------------------------------------
internal fun ContentValidator.Collector.recipe(r: RecipeDefinition) {
    val col = ContentCollection.RECIPES
    common(col, r.id, r.name, r.schemaVersion)
    itemRef(col, r.id, "/outputItemId", r.outputItemId, optional = false)
    if (r.outputAmount < 1) error(col, r.id, "/outputAmount", "out_of_range", "outputAmount must be >= 1")
    if (r.ingredients.isEmpty()) warn(col, r.id, "/ingredients", "empty_list", "Recipe has no ingredients")
    r.ingredients.forEachIndexed { i, ing ->
        itemRef(col, r.id, "/ingredients/$i/itemId", ing.itemId, optional = false)
        if (ing.amount < 1) error(col, r.id, "/ingredients/$i/amount", "out_of_range", "amount must be >= 1")
    }
}

// ---- Quests --------------------------------------------------------------------------
internal fun ContentValidator.Collector.quest(q: QuestDefinition) {
    val col = ContentCollection.QUESTS
    common(col, q.id, q.name, q.schemaVersion)
    if (q.objectives.isEmpty()) warn(col, q.id, "/objectives", "empty_list", "Quest has no objectives")
    if (q.cooldownTicks < 0L) error(col, q.id, "/cooldownTicks", "out_of_range", "cooldownTicks must be >= 0")
    if (q.cooldownTicks > 0L && !q.repeatable) error(col, q.id, "/cooldownTicks", "needs_repeatable", "cooldownTicks only applies to a repeatable quest")
    q.prerequisiteQuestIds.forEach {
        if (it == q.id) error(col, q.id, "/prerequisiteQuestIds", "self_reference", "Quest cannot require itself")
        else ref(col, q.id, "/prerequisiteQuestIds", ContentCollection.QUESTS, it, it in cat.quests, optional = false)
    }
    q.objectives.forEachIndexed { i, o ->
        val p = "/objectives/$i/targetId"
        if (o.requiredCount < 1) error(col, q.id, "/objectives/$i/requiredCount", "out_of_range", "requiredCount must be >= 1")
        when (o.type) {
            QuestObjectiveType.KILL_NPC, QuestObjectiveType.TALK_TO_NPC ->
                ref(col, q.id, p, ContentCollection.NPCS, o.targetId, o.targetId in cat.npcs, optional = false)
            QuestObjectiveType.COLLECT_ITEM -> itemRef(col, q.id, p, o.targetId, optional = false)
            QuestObjectiveType.HARVEST_RESOURCE ->
                ref(col, q.id, p, ContentCollection.RESOURCES, o.targetId, o.targetId in cat.resources, optional = false)
            QuestObjectiveType.CRAFT_RECIPE ->
                ref(col, q.id, p, ContentCollection.RECIPES, o.targetId, o.targetId in cat.recipes, optional = false)
            QuestObjectiveType.VISIT_MAP ->
                ref(col, q.id, p, ContentCollection.MAPS, o.targetId, o.targetId in cat.maps, optional = false)
        }
    }
    q.reward.items.forEachIndexed { i, ing -> itemRef(col, q.id, "/reward/items/$i/itemId", ing.itemId, optional = false) }
    ref(col, q.id, "/reward/teachSpellId", ContentCollection.SPELLS, q.reward.teachSpellId, q.reward.teachSpellId in cat.spells)
}



internal fun ContentValidator.Collector.animation(a: AnimationDefinition) {
    val col = ContentCollection.ANIMATIONS
    common(col, a.id, a.name, a.schemaVersion)
    if (a.frameCount < 1) error(col, a.id, "/frameCount", "out_of_range", "frameCount must be >= 1")
    if (a.frameDurationMs < 1) error(col, a.id, "/frameDurationMs", "out_of_range", "frameDurationMs must be >= 1")
}

// ---- Action combat (rules in ActionCombatValidation) -----------------------------------

internal fun ContentValidator.Collector.actionSkill(s: ActionSkillDefinition) {
    common(ContentCollection.ACTION_SKILLS, s.id, s.name, s.schemaVersion)
    actionCombat.skill(s)
}

internal fun ContentValidator.Collector.weaponSet(w: WeaponSetDefinition) {
    common(ContentCollection.WEAPON_SETS, w.id, w.name, w.schemaVersion)
    actionCombat.weaponSet(w)
}

// ---- Tilesets -------------------------------------------------------------------------
internal fun ContentValidator.Collector.tileset(t: com.morgana.domain.map.TilesetDefinition) {
    val col = ContentCollection.TILESETS
    common(col, t.id, t.name, t.schemaVersion)
    val namePattern = com.morgana.domain.map.TilesetDefinition.NAME_PATTERN
    val maxSpan = com.morgana.domain.map.TilesetDefinition.MAX_SPAN
    if (t.defaultMaterial.isNotEmpty() && !namePattern.matches(t.defaultMaterial)) {
        error(col, t.id, "/defaultMaterial", "invalid_name", "defaultMaterial must be lowercase letters, digits and _ (1..32), got '${t.defaultMaterial}'")
    }
    t.tiles.forEachIndexed { i, p ->
        val at = "/tiles/$i"
        if (p.x < 0 || p.y < 0) error(col, t.id, "$at/x", "out_of_range", "x and y must be >= 0 (got ${p.x}, ${p.y})")
        if (p.width !in 1..maxSpan || p.height !in 1..maxSpan) error(col, t.id, "$at/width", "out_of_range", "width and height must be 1..$maxSpan (got ${p.width}x${p.height})")
        p.material?.let { if (!namePattern.matches(it)) error(col, t.id, "$at/material", "invalid_name", "material must be lowercase letters, digits and _ (1..32), got '$it'") }
        p.tags.forEachIndexed { j, tag -> if (!namePattern.matches(tag)) error(col, t.id, "$at/tags/$j", "invalid_name", "tag must be lowercase letters, digits and _ (1..32), got '$tag'") }
        p.animationFrames?.let { if (it !in 1..com.morgana.domain.map.TileAnimation.MAX_FRAMES) error(col, t.id, "$at/animationFrames", "out_of_range", "animationFrames must be 1..${com.morgana.domain.map.TileAnimation.MAX_FRAMES} (got $it)") }
        p.animationSpeedMs?.let { if (it !in com.morgana.domain.map.TileAnimation.MIN_SPEED_MS..com.morgana.domain.map.TileAnimation.MAX_SPEED_MS) error(col, t.id, "$at/animationSpeedMs", "out_of_range", "animationSpeedMs must be ${com.morgana.domain.map.TileAnimation.MIN_SPEED_MS}..${com.morgana.domain.map.TileAnimation.MAX_SPEED_MS} (got $it)") }
        p.animationFrameStep?.let { if (it !in 1..com.morgana.domain.map.TileAnimation.MAX_FRAME_STEP) error(col, t.id, "$at/animationFrameStep", "out_of_range", "animationFrameStep must be 1..${com.morgana.domain.map.TileAnimation.MAX_FRAME_STEP} (got $it)") }
        p.moveCost?.let { if (it !in 1..16) error(col, t.id, "$at/moveCost", "out_of_range", "moveCost must be 1..16 (got $it)") }
        val maxBase = com.morgana.domain.map.TileProperties.MAX_STANDEE_BASE_PX
        p.standeeBasePx?.let { if (it !in 0..maxBase) error(col, t.id, "$at/standeeBasePx", "out_of_range", "standeeBasePx must be 0..$maxBase (got $it)") }
        val moves = (p.animationFrames ?: 1) > 1
        if (p.standeeBasePx != null && moves && (p.animationFrameStep ?: p.width) < p.width) {
            error(col, t.id, "$at/animationFrameStep", "overlapping_frames", "The frames of a standee ${p.width} tiles wide must be at least that far apart (got ${p.animationFrameStep})")
        }
        if (p.animationSpread && (p.standeeBasePx == null || !moves)) {
            warn(col, t.id, "$at/animationSpread", "no_effect", "animationSpread needs standeeBasePx and animationFrames above 1 on the same entry")
        }
        if (p.standeeTurns.isNotEmpty()) {
            val maxTurns = com.morgana.domain.map.TileProperties.MAX_STANDEE_TURNS
            if (p.standeeBasePx == null) error(col, t.id, "$at/standeeTurns", "not_a_standee", "standeeTurns needs standeeBasePx on the same entry")
            if (p.standeeTurns.size > maxTurns) error(col, t.id, "$at/standeeTurns", "out_of_range", "standeeTurns holds at most $maxTurns views (got ${p.standeeTurns.size})")
            p.standeeTurns.forEachIndexed { j, v ->
                val found = cat.tilesets[v.tilesetId]?.tiles?.any { it.x == v.x && it.y == v.y && it.standeeBasePx != null } ?: false
                if (!found) error(col, t.id, "$at/standeeTurns/$j", "missing_reference", "Tileset ${v.tilesetId} has no standee entry at (${v.x}, ${v.y})")
            }
        }
        if (p.blocks == null && p.material == null && p.flat == null && p.animationFrames == null && p.animationSpeedMs == null && p.animationFrameStep == null && p.tags.isEmpty() && p.moveCost == null && p.standeeBasePx == null) {
            warn(col, t.id, at, "empty_entry", "This entry sets no property")
        }
    }
    val autotileNames = HashSet<String>()
    t.autotiles.forEachIndexed { i, a ->
        for ((field, message) in com.morgana.domain.map.Autotiler.problems(a)) error(col, t.id, "/autotiles/$i/$field", "invalid_autotile", message)
        if (!autotileNames.add(a.name)) error(col, t.id, "/autotiles/$i/name", "duplicate_autotile", "Two autotiles in this tileset are named '${a.name}'")
    }
}
