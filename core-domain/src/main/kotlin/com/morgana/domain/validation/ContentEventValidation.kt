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


// ---- Events --------------------------------------------------------------------------
internal fun ContentValidator.Collector.event(e: EventDefinition) {
    val col = ContentCollection.EVENTS
    common(col, e.id, e.name, e.schemaVersion)
    if (e.mapId != 0) {
        val m = cat.maps[e.mapId]
        if (m == null) error(col, e.id, "/mapId", "missing_reference", "References maps id ${e.mapId} which does not exist")
        else if (!m.isInBounds(e.tileX, e.tileY)) error(col, e.id, "/tileX", "out_of_bounds", "Event tile (${e.tileX},${e.tileY}) is outside map ${m.id}")
    }
    if (e.pages.isEmpty()) error(col, e.id, "/pages", "empty_list", "An event needs at least one page")
    e.pages.forEachIndexed { i, page ->
        val p = "/pages/$i"
        val cond = page.condition
        ref(col, e.id, "$p/condition/requiredQuestId", ContentCollection.QUESTS, cond.requiredQuestId, cond.requiredQuestId in cat.quests)
        itemRef(col, e.id, "$p/condition/requiredItemId", cond.requiredItemId)
        commands(col, e.id, "$p/commands", page.commands)
    }
}

internal fun ContentValidator.Collector.commonEvent(ce: CommonEventDefinition) {
    val col = ContentCollection.COMMON_EVENTS
    common(col, ce.id, ce.name, ce.schemaVersion)
    if (ce.trigger == CommonEventTrigger.ON_TIMER && ce.intervalTicks !in 1..72000) {
        error(col, ce.id, "/intervalTicks", "out_of_range", "Timer interval must be between 1 and 72000 ticks")
    }
    commands(col, ce.id, "/commands", ce.commands)
}

internal fun ContentValidator.Collector.validateEventCondition(col: ContentCollection, id: Int, ptr: String, c: EventCondition) {
    when (c.type) {
        EventConditionType.SWITCH, EventConditionType.VARIABLE ->
            if (c.key.isBlank()) error(col, id, "$ptr/key", "missing_required", "An if step checking a switch or number needs its name")
        EventConditionType.HAS_ITEM -> itemRef(col, id, "$ptr/targetId", c.targetId, optional = false)
        EventConditionType.QUEST ->
            ref(col, id, "$ptr/targetId", ContentCollection.QUESTS, c.targetId, c.targetId in cat.quests, optional = false)
        EventConditionType.CLASS ->
            ref(col, id, "$ptr/targetId", ContentCollection.CLASSES, c.targetId, c.targetId in cat.classes, optional = false)
        EventConditionType.KNOWS_SPELL ->
            ref(col, id, "$ptr/targetId", ContentCollection.SPELLS, c.targetId, c.targetId in cat.spells, optional = false)
        EventConditionType.CHANCE ->
            if (c.value !in 0..100) error(col, id, "$ptr/value", "out_of_range", "A chance must be between 0 and 100")
        EventConditionType.LEVEL, EventConditionType.GUILD_HOLDS_AREA -> {}
    }
}

internal fun ContentValidator.Collector.commands(col: ContentCollection, id: Int, pointer: String, list: List<EventCommand>, depth: Int = 0) {
    if (depth > MAX_EVENT_NESTING) {
        if (list.isNotEmpty()) error(col, id, pointer, "too_deep", "Steps are nested more than $MAX_EVENT_NESTING levels deep")
        return
    }
    list.forEachIndexed { i, cmd ->
        val p = "$pointer/$i"
        when (cmd) {
            is EventCommand.Conditional -> {
                validateEventCondition(col, id, "$p/condition", cmd.condition)
                cmd.extraConditions.forEachIndexed { ci, extra ->
                    validateEventCondition(col, id, "$p/extraConditions/$ci", extra)
                }
                commands(col, id, "$p/then", cmd.then, depth + 1)
                commands(col, id, "$p/otherwise", cmd.otherwise, depth + 1)
            }
            is EventCommand.SetVariable ->
                if (cmd.variableId.isBlank()) error(col, id, "$p/variableId", "missing_required", "set_variable needs the number's name")
            is EventCommand.ShowMessage ->
                if (cmd.text.isBlank()) error(col, id, "$p/text", "missing_required", "message needs some text")
            is EventCommand.UpgradeGear -> {
                if (cmd.amount < 1) error(col, id, "$p/amount", "out_of_range", "upgrade_gear needs an amount of at least 1")
                if (cmd.successPercent !in 1..100) error(col, id, "$p/successPercent", "out_of_range", "successPercent must be 1 to 100")
                itemRef(col, id, "$p/materialItemId", cmd.materialItemId, optional = cmd.materialItemId == 0 && (cmd.kind == GearUpgradeKind.SOCKET_GEM || cmd.kind == GearUpgradeKind.ENHANCE || cmd.kind == GearUpgradeKind.UPGRADE_LEVEL))
            }
            is EventCommand.Rebirth ->
                if (cmd.classId != 0) ref(col, id, "$p/classId", ContentCollection.CLASSES, cmd.classId, cmd.classId in cat.classes, optional = false)
            is EventCommand.RepairGear -> itemRef(col, id, "$p/currencyItemId", cmd.currencyItemId, optional = false)
            is EventCommand.GuildDonate -> {
                if (cmd.amount < 0) error(col, id, "$p/amount", "out_of_range", "guild_donate amount must be 0 (all) or more")
                itemRef(col, id, "$p/itemId", cmd.itemId, optional = cmd.itemId == 0)
            }
            is EventCommand.RespecAttributes -> {
                if (cmd.pricePerPoint < 0) error(col, id, "$p/pricePerPoint", "out_of_range", "pricePerPoint must be 0 or more")
                if (cmd.pricePerPoint > 0) itemRef(col, id, "$p/currencyItemId", cmd.currencyItemId, optional = false)
            }
            is EventCommand.ChangeClass -> {
                ref(col, id, "$p/classId", ContentCollection.CLASSES, cmd.classId, cmd.classId in cat.classes, optional = false)
                if (cmd.cost < 0) error(col, id, "$p/cost", "out_of_range", "cost must be 0 or more")
                if (cmd.cost > 0) itemRef(col, id, "$p/currencyItemId", cmd.currencyItemId, optional = false)
            }
            is EventCommand.ArenaQueue ->
                if (cmd.size < 0) error(col, id, "$p/size", "out_of_range", "size must be 0 or more")
            is EventCommand.TeachSpell ->
                ref(col, id, "$p/spellId", ContentCollection.SPELLS, cmd.spellId, cmd.spellId in cat.spells, optional = false)
            is EventCommand.GiveItem -> itemRef(col, id, "$p/itemId", cmd.itemId, optional = false)
            is EventCommand.TakeItem -> itemRef(col, id, "$p/itemId", cmd.itemId, optional = false)
            is EventCommand.StartQuest ->
                ref(col, id, "$p/questId", ContentCollection.QUESTS, cmd.questId, cmd.questId in cat.quests, optional = false)
            is EventCommand.CompleteQuest ->
                ref(col, id, "$p/questId", ContentCollection.QUESTS, cmd.questId, cmd.questId in cat.quests, optional = false)
            is EventCommand.OpenShop ->
                ref(col, id, "$p/shopId", ContentCollection.SHOPS, cmd.shopId, cmd.shopId in cat.shops, optional = false)
            is EventCommand.PlayAnimation ->
                ref(col, id, "$p/animationId", ContentCollection.ANIMATIONS, cmd.animationId, cmd.animationId in cat.animations, optional = false)
            is EventCommand.RunCommonEvent ->
                ref(col, id, "$p/commonEventId", ContentCollection.COMMON_EVENTS, cmd.commonEventId, cmd.commonEventId in cat.commonEvents, optional = false)
            is EventCommand.Wait ->
                if (cmd.ticks !in 1..12000) error(col, id, "$p/ticks", "out_of_range", "Wait ticks must be between 1 and 12000")
            is EventCommand.PlaySound ->
                if (cmd.soundId.isBlank()) error(col, id, "$p/soundId", "missing_required", "play_sound needs a sound id")
            is EventCommand.PlayMusic -> {
                if (cmd.fadeMs !in 0..10_000) error(col, id, "$p/fadeMs", "out_of_range", "Music fadeMs must be between 0 and 10000")
                if (cmd.trackId.isNotBlank() && !Regex("[a-z0-9_]{1,48}").matches(cmd.trackId)) {
                    error(col, id, "$p/trackId", "invalid_format", "Music trackId must be lower-case letters, digits, or '_'")
                }
            }
            is EventCommand.PlayAmbient -> {
                if (cmd.fadeMs !in 0..10_000) error(col, id, "$p/fadeMs", "out_of_range", "Ambient fadeMs must be between 0 and 10000")
                if (cmd.trackId.isNotBlank() && !Regex("[a-z0-9_]{1,48}").matches(cmd.trackId)) {
                    error(col, id, "$p/trackId", "invalid_format", "Ambient trackId must be lower-case letters, digits, or '_'")
                }
            }
            is EventCommand.ShowPicture -> {
                if (cmd.pictureId.isBlank()) error(col, id, "$p/pictureId", "missing_required", "show_picture needs a picture id")
                if (cmd.durationTicks !in 0..12000) error(col, id, "$p/durationTicks", "out_of_range", "Picture duration ticks must be between 0 and 12000")
            }
            is EventCommand.MoveNpc -> {
                ref(col, id, "$p/npcId", ContentCollection.NPCS, cmd.npcId, cmd.npcId in cat.npcs, optional = false)
                if (cmd.steps !in 1..20) error(col, id, "$p/steps", "out_of_range", "NPC move steps must be between 1 and 20")
            }
            is EventCommand.TextInput -> {
                if (cmd.prompt.isBlank()) error(col, id, "$p/prompt", "missing_required", "text_input needs a prompt")
                if (cmd.variableId.isBlank()) error(col, id, "$p/variableId", "missing_required", "text_input needs a variable name")
                if (cmd.maxLength !in 1..200) error(col, id, "$p/maxLength", "out_of_range", "Text input max length must be between 1 and 200")
            }
            is EventCommand.WarpPlayer -> {
                val dest = cat.maps[cmd.mapId]
                if (dest == null) mapLink(col, id, "$p/mapId", cmd.mapId, "Warp command")
                else if (!dest.isInBounds(cmd.tileX, cmd.tileY)) error(col, id, p, "out_of_bounds", "Warp target (${cmd.tileX},${cmd.tileY}) is outside map ${dest.id}")
            }
            is EventCommand.ShowDialogue ->
                cmd.choices.forEachIndexed { ci, choice -> commands(col, id, "$p/choices/$ci/commands", choice.commands, depth + 1) }
            is EventCommand.Label ->
                if (cmd.name.isBlank()) error(col, id, "$p/name", "missing_required", "label needs a name")
            is EventCommand.JumpToLabel ->
                if (cmd.name.isBlank()) error(col, id, "$p/name", "missing_required", "jump_to_label needs a label name")
            is EventCommand.Loop ->
                commands(col, id, "$p/commands", cmd.commands, depth + 1)
            EventCommand.BreakLoop -> {}
            is EventCommand.ScreenEffect -> {
                val allowed = setOf("flash", "fade_out", "fade_in", "tint", "shake", "letterbox", "clear")
                if (cmd.kind !in allowed) error(col, id, "$p/kind", "invalid_value", "screen_effect kind '${cmd.kind}' must be one of ${allowed.joinToString()}")
                if (!Regex("^#[0-9a-fA-F]{6}$").matches(cmd.colorHex)) error(col, id, "$p/colorHex", "invalid_format", "colorHex must be #RRGGBB (got '${cmd.colorHex}')")
                if (!cmd.alpha.isFinite() || cmd.alpha !in 0f..1f) error(col, id, "$p/alpha", "out_of_range", "alpha must be between 0 and 1")
                if (cmd.durationTicks !in 0..12000) error(col, id, "$p/durationTicks", "out_of_range", "durationTicks must be between 0 and 12000")
                if (!cmd.intensity.isFinite() || cmd.intensity !in 0f..1f) error(col, id, "$p/intensity", "out_of_range", "intensity must be between 0 and 1")
            }
            is EventCommand.CameraControl -> {
                val allowed = setOf("follow", "point", "npc", "rail", "free", "zoom", "reset")
                if (cmd.mode !in allowed) error(col, id, "$p/mode", "invalid_value", "camera_control mode '${cmd.mode}' must be one of ${allowed.joinToString()}")
                if (!cmd.tileX.isFinite() || !cmd.tileY.isFinite()) error(col, id, p, "invalid_value", "camera_control coordinates must be finite")
                if (!cmd.zoom.isFinite() || cmd.zoom !in 0f..6f) error(col, id, "$p/zoom", "out_of_range", "zoom must be between 0 and 6 (0 = unchanged)")
                if (cmd.durationTicks !in 0..12000) error(col, id, "$p/durationTicks", "out_of_range", "durationTicks must be between 0 and 12000")
                if (cmd.rail.size > 16) error(col, id, "$p/rail", "out_of_range", "camera_control rail may have at most 16 waypoints")
                if (cmd.mode == "rail" && cmd.rail.isEmpty()) error(col, id, "$p/rail", "missing_required", "camera_control rail mode needs at least one waypoint")
                cmd.rail.forEachIndexed { wi, wp ->
                    if (!wp.tileX.isFinite() || !wp.tileY.isFinite()) error(col, id, "$p/rail/$wi", "invalid_value", "waypoint coordinates must be finite")
                    if (wp.durationTicks !in 1..12000) error(col, id, "$p/rail/$wi/durationTicks", "out_of_range", "waypoint durationTicks must be 1..12000")
                    if (!wp.zoom.isFinite() || wp.zoom !in 0f..6f) error(col, id, "$p/rail/$wi/zoom", "out_of_range", "waypoint zoom must be 0..6")
                }
            }
            is EventCommand.DamagePlayer ->
                if (cmd.amount < 0) error(col, id, "$p/amount", "out_of_range", "damage_player amount must be 0 or more")
            is EventCommand.ConsumeVital ->
                if (cmd.amount < 0) error(col, id, "$p/amount", "out_of_range", "consume_vital amount must be 0 or more")
            is EventCommand.SetTile ->
                if (cmd.tilesetId < 0) error(col, id, "$p/tilesetId", "out_of_range", "set_tile tilesetId must be 0 or more")
            else -> {}
        }
    }
}
