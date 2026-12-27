package com.morgana.domain.sim

import com.morgana.domain.access.PermissionFlag
import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.event.CommonEventTrigger
import com.morgana.domain.event.ConditionMatchMode
import com.morgana.domain.event.DialogueChoice
import com.morgana.domain.event.EventCondition
import com.morgana.domain.event.EventConditionType
import com.morgana.domain.event.QuestCheck
import com.morgana.domain.event.EventCommand
import com.morgana.domain.event.EventDefinition
import com.morgana.domain.event.EventPage
import com.morgana.domain.event.EventScope
import com.morgana.domain.event.EventTriggerType
import com.morgana.domain.event.VariableOperation
import com.morgana.domain.event.PlayerQuestState
import com.morgana.domain.event.QuestObjectiveType
import com.morgana.domain.event.QuestStatus
import com.morgana.domain.event.VariableScope
import com.morgana.domain.spatial.WorldPosition
import kotlin.math.abs


/**
 * Quest advancement/completion and map/common/region/timer event triggers.
 */

internal fun WorldSimulation.checkQuestVisitMap(player: CharacterState, mapId: Int, out: MutableList<WorldSimulationEvent>) {
    advanceQuestProgress(player.id, QuestObjectiveType.VISIT_MAP, contentMapId(mapId), 1, out)
}

internal fun WorldSimulation.advanceQuestProgress(
    characterId: String,
    objectiveType: QuestObjectiveType,
    targetId: Int,
    delta: Int,
    out: MutableList<WorldSimulationEvent>
) {
    val player = players[characterId] ?: return
    var modified = false
    val updatedQuests = player.quests.toMutableMap()

    for ((questId, state) in player.quests) {
        if (state.status != QuestStatus.IN_PROGRESS) continue
        val qDef = quests[questId] ?: continue
        val counts = state.objectiveCounts.toMutableList()
        while (counts.size < qDef.objectives.size) counts.add(0)

        var questChanged = false
        for (i in qDef.objectives.indices) {
            val obj = qDef.objectives[i]
            if (obj.type == objectiveType && obj.targetId == targetId && counts[i] < obj.requiredCount) {
                counts[i] = (counts[i] + delta).coerceAtMost(obj.requiredCount)
                questChanged = true
            }
        }
        if (questChanged) {
            updatedQuests[questId] = state.copy(objectiveCounts = counts)
            modified = true
        }
    }

    if (modified) {
        val nextPlayer = player.copy(quests = updatedQuests)
        players[characterId] = nextPlayer
        out.add(WorldSimulationEvent.CharacterUpdated(nextPlayer))
    }
}

internal fun WorldSimulation.effectiveObjectiveCount(
    player: CharacterState,
    state: PlayerQuestState,
    def: com.morgana.domain.event.QuestDefinition,
    index: Int
): Int {
    val recorded = state.objectiveCounts.getOrElse(index) { 0 }
    val obj = def.objectives.getOrNull(index) ?: return recorded
    return if (obj.type == QuestObjectiveType.COLLECT_ITEM) {
        maxOf(recorded, player.inventory.totalCountOf(obj.targetId))
    } else {
        recorded
    }
}

internal fun WorldSimulation.completeQuestIfEligible(
    characterId: String,
    questId: Int,
    out: MutableList<WorldSimulationEvent>
) {
    var player = players[characterId] ?: return
    val qDef = quests[questId] ?: return
    val qState = player.quests[questId] ?: return
    if (qState.status == QuestStatus.COMPLETED && !qDef.repeatable) return

    // Verify all objectives satisfied
    for (i in qDef.objectives.indices) {
        val required = qDef.objectives[i].requiredCount
        val current = effectiveObjectiveCount(player, qState, qDef, i)
        if (current < required) return
    }

    var workingInv = player.inventory
    // The quest's gold is the game's currency: item 1 when that is one, else the lowest-numbered currency item.
    val goldDef = items[1]?.takeIf { it.type == com.morgana.domain.item.ItemType.CURRENCY }
        ?: items.values.filter { it.type == com.morgana.domain.item.ItemType.CURRENCY }.minByOrNull { it.id }
    if (goldDef != null && qDef.reward.currencyAmount > 0) {
        workingInv = workingInv.addItem(goldDef, qDef.reward.currencyAmount).updatedInventory
    }
    for (rewardItem in qDef.reward.items) {
        val def = items[rewardItem.itemId] ?: continue
        workingInv = workingInv.addItem(def, rewardItem.amount).updatedInventory
    }
    val taughtSpell = if (qDef.reward.teachSpellId > 0) spells[qDef.reward.teachSpellId] else null
    val nextSpells = if (
        taughtSpell != null &&
        qDef.reward.teachSpellId !in player.knownSpellIds &&
        player.level >= taughtSpell.levelReq &&
        (taughtSpell.classReqIds.isEmpty() || player.classId in taughtSpell.classReqIds)
    ) {
        player.knownSpellIds + qDef.reward.teachSpellId
    } else {
        player.knownSpellIds
    }

    val taughtUlt = if (qDef.reward.teachUltimateSkillId > 0) actionSkills[qDef.reward.teachUltimateSkillId] else null
    val nextLearnedUlts = if (taughtUlt != null && taughtUlt.id !in player.learnedUltimateSkillIds) {
        player.learnedUltimateSkillIds + taughtUlt.id
    } else {
        player.learnedUltimateSkillIds
    }
    val nextEquippedUlt = if (taughtUlt != null && player.equippedUltimateSkillId == 0) {
        taughtUlt.id
    } else {
        player.equippedUltimateSkillId
    }

    player = player.copy(
        inventory = workingInv,
        knownSpellIds = nextSpells,
        learnedUltimateSkillIds = nextLearnedUlts,
        equippedUltimateSkillId = nextEquippedUlt,
        quests = player.quests + (questId to qState.copy(status = QuestStatus.COMPLETED, completedAtTick = effectiveWorldTick()))
    )
    players[characterId] = player
    if (taughtUlt != null && taughtUlt.id !in (player.learnedUltimateSkillIds - taughtUlt.id)) {
        out.add(tellPlayer(player, "Learned Ultimate Skill: ${taughtUlt.name}!", "GOOD"))
        out.add(
            WorldSimulationEvent.FloatingTextEmitted(
                mapId = player.position.mapId,
                tileX = player.position.tileX,
                tileY = player.position.tileY,
                text = "Ultimate: ${taughtUlt.name}!",
                category = "LEVEL_UP",
                colorHex = "#FBBF24"
            )
        )
    }
    grantXpToCharacter(characterId, qDef.reward.xp, out)
    fireCommonEvents(characterId, CommonEventTrigger.ON_QUEST_COMPLETE, out) { it == questId.toString() }
}

/** Maximum nesting of map-entry events (an autorun page that warps into another autorun map). */
private const val MAX_AUTORUN_DEPTH = 3

/**
 * Runs `AUTORUN_ON_ENTER` pages for events on the player's current map, in event-id order.
 * Called after login, border crossings, warp tiles, event warp commands, and warp spells.
 * Admin teleports and death respawns intentionally do not fire entry events.
 */
internal fun WorldSimulation.fireMapEntryEvents(characterId: String, out: MutableList<WorldSimulationEvent>) {
    if (autorunDepth >= MAX_AUTORUN_DEPTH) return
    val mapId = players[characterId]?.position?.mapId ?: return
    val contentId = contentMapId(mapId)
    autorunDepth++
    try {
        for (event in events.values.filter { it.mapId == contentId }.sortedBy { it.id }) {
            val current = players[characterId] ?: return
            if (current.position.mapId != mapId) return // an earlier page warped the player away
            val page = resolveActiveEventPage(current, event) ?: continue
            if (page.trigger == EventTriggerType.AUTORUN_ON_ENTER) {
                executeEventCommands(characterId, event.id, page.commands, out)
            }
        }
    } finally {
        autorunDepth--
    }
}

/** Maximum nesting of automatic common events (e.g. an ON_LEVEL_UP event that grants XP causing another level-up). */
private const val MAX_COMMON_EVENT_DEPTH = 4

private fun commonEventRuntimeId(commonEventId: Int): Int = -commonEventId

/**
 * Runs all common events matching [trigger] ([CommonEventTrigger.ON_LOGIN] or [CommonEventTrigger.ON_LEVEL_UP])
 * for [characterId], ordered deterministically by common event id.
 */
internal fun WorldSimulation.fireCommonEvents(
    characterId: String,
    trigger: CommonEventTrigger,
    out: MutableList<WorldSimulationEvent>,
    filterMatch: ((String) -> Boolean)? = null
) {
    if (trigger == CommonEventTrigger.MANUAL || commonEventDepth >= MAX_COMMON_EVENT_DEPTH) return
    val matching = commonEvents.values
        .filter {
            it.trigger == trigger &&
                it.commands.isNotEmpty() &&
                (it.triggerFilter.isBlank() || (filterMatch?.invoke(it.triggerFilter.trim()) == true))
        }
        .sortedBy { it.id }
    if (matching.isEmpty()) return
    commonEventDepth++
    try {
        for (ce in matching) {
            if (characterId !in players) return
            executeEventCommands(characterId, commonEventRuntimeId(ce.id), ce.commands, out)
        }
    } finally {
        commonEventDepth--
    }
}

internal fun WorldSimulation.executeExtraEventCommand(
    characterId: String,
    player: CharacterState,
    cmd: EventCommand,
    out: MutableList<WorldSimulationEvent>
) {
    when (cmd) {
        is EventCommand.FloatingText -> {
            out.add(
                WorldSimulationEvent.FloatingTextEmitted(
                    mapId = player.position.mapId,
                    tileX = player.position.tileX,
                    tileY = player.position.tileY,
                    text = formatEventText(player, cmd.text),
                    category = cmd.category.ifBlank { "INFO" },
                    colorHex = "#F8FAFC"
                )
            )
        }
        is EventCommand.DamagePlayer -> {
            val dmg = cmd.amount.coerceAtLeast(0)
            if (dmg <= 0) return
            val lifeId = game.lifeVitalId
            val cur = player.vitals[lifeId] ?: return
            val updated = player.copy(vitals = player.vitals + (lifeId to cur.copy(cur = (cur.cur - dmg).coerceAtLeast(0))))
            players[characterId] = updated
            out.add(WorldSimulationEvent.CharacterUpdated(updated))
            out.add(WorldSimulationEvent.FloatingTextEmitted(updated.position.mapId, updated.position.tileX, updated.position.tileY, "-$dmg", "DAMAGE", "#EF4444"))
            if (!updated.isAlive(lifeId)) {
                val afterDeath = handlePlayerDeath(updated, maps[updated.position.mapId], out)
                players[characterId] = afterDeath
                out.add(WorldSimulationEvent.CharacterUpdated(afterDeath))
            }
        }
        is EventCommand.ConsumeVital -> {
            val amt = cmd.amount.coerceAtLeast(0)
            val cur = player.vitals[cmd.vitalId] ?: return
            val updated = player.copy(vitals = player.vitals + (cmd.vitalId to cur.copy(cur = (cur.cur - amt).coerceAtLeast(0))))
            players[characterId] = updated
            out.add(WorldSimulationEvent.CharacterUpdated(updated))
        }
        is EventCommand.SetTile -> {
            val targetMapId = if (cmd.mapId > 0) cmd.mapId else player.position.mapId
            val map = maps[targetMapId] ?: return
            if (!map.isInBounds(cmd.x, cmd.y)) return
            val layer = com.morgana.domain.map.MapLayer.entries.firstOrNull { it.name.equals(cmd.layer, ignoreCase = true) }
                ?: com.morgana.domain.map.MapLayer.MASK_1
            val oldCell = map.getCell(cmd.x, cmd.y) ?: return
            val placement = com.morgana.domain.map.TilePlacement(cmd.tilesetId, cmd.srcX, cmd.srcY)
            setTileCell(targetMapId, cmd.x, cmd.y, oldCell.copy(layers = oldCell.layers + (layer to placement)), out)
        }
        is EventCommand.RestoreTile -> {
            val targetMapId = if (cmd.mapId > 0) cmd.mapId else player.position.mapId
            restoreTile(targetMapId, cmd.x, cmd.y, out)
        }
        else -> {}
    }
}

/**
 * Runs [CommonEventTrigger.ON_TIMER] common events whose [com.morgana.domain.event.CommonEventDefinition.intervalTicks]
 * divides [WorldSimulation.currentTick] evenly, once per online player in deterministic id order.
 */
internal fun WorldSimulation.tickTimedCommonEvents(out: MutableList<WorldSimulationEvent>) {
    if (currentTick <= 0L || players.isEmpty() || commonEvents.isEmpty()) return
    val timed = commonEvents.values
        .filter { it.trigger == CommonEventTrigger.ON_TIMER && it.intervalTicks > 0 && currentTick % it.intervalTicks == 0L }
        .sortedBy { it.id }
    if (timed.isEmpty()) return
    val playerIds = players.keys.sorted()
    for (ce in timed) {
        if (ce.commands.isEmpty()) continue
        for (charId in playerIds) {
            if (charId !in players) continue
            executeEventCommands(charId, commonEventRuntimeId(ce.id), ce.commands, out)
        }
    }
}

/**
 * Fires REGION_ENTER / REGION_LEAVE events when a player moves between tiles on a map with named regions (M1, E1).
 */
internal fun WorldSimulation.fireRegionEvents(
    characterId: String,
    mapId: Int,
    oldX: Int,
    oldY: Int,
    newX: Int,
    newY: Int,
    out: MutableList<WorldSimulationEvent>
) {
    val map = maps[mapId] ?: return
    if (map.regions.isEmpty() || map.eventIds.isEmpty()) return
    val prev = map.regionsAt(oldX, oldY).map { it.id }.toSet()
    val next = map.regionsAt(newX, newY).map { it.id }.toSet()
    if (prev == next) return
    val entered = next - prev
    val left = prev - next
    val player = players[characterId] ?: return
    for (eid in map.eventIds.sorted()) {
        val ev = events[eid] ?: continue
        val page = resolveActiveEventPageImpl(player, ev) ?: continue
        if (page.trigger == EventTriggerType.REGION_ENTER && page.regionId in entered) {
            executeEventCommands(characterId, ev.id, page.commands, out)
        } else if (page.trigger == EventTriggerType.REGION_LEAVE && page.regionId in left) {
            executeEventCommands(characterId, ev.id, page.commands, out)
        }
    }
}

/**
 * Runs TIMER, PARALLEL, and CLOCK_PHASE map events for maps with online players (strict no-op when none exist).
 */
internal fun WorldSimulation.tickExtendedMapEvents(out: MutableList<WorldSimulationEvent>) {
    if (currentTick <= 0L || players.isEmpty() || events.isEmpty()) return
    val hasExtended = events.values.any { ev ->
        ev.pages.any { it.trigger == EventTriggerType.TIMER || it.trigger == EventTriggerType.PARALLEL || it.trigger == EventTriggerType.CLOCK_PHASE }
    }
    if (!hasExtended) return
    val curPhase = clockNow()?.phase?.name
    val phaseChanged = curPhase != null && curPhase != lastExtendedClockPhase
    lastExtendedClockPhase = curPhase
    val playersByMap = players.values.groupBy { it.position.mapId }
    for (mapId in playersByMap.keys.sorted()) {
        val map = maps[mapId] ?: continue
        if (map.eventIds.isEmpty()) continue
        val mapPlayers = playersByMap[mapId].orEmpty().sortedBy { it.id }
        for (eid in map.eventIds.sorted()) {
            val ev = events[eid] ?: continue
            if (ev.pages.none { it.trigger == EventTriggerType.TIMER || it.trigger == EventTriggerType.PARALLEL || it.trigger == EventTriggerType.CLOCK_PHASE }) continue
            for (p in mapPlayers) {
                val page = resolveActiveEventPageImpl(p, ev) ?: continue
                when (page.trigger) {
                    EventTriggerType.TIMER -> {
                        val interval = page.timerIntervalTicks.coerceAtLeast(1).toLong()
                        if (currentTick % interval == 0L) executeEventCommands(p.id, ev.id, page.commands, out)
                    }
                    EventTriggerType.PARALLEL -> {
                        val interval = if (page.timerIntervalTicks > 0) page.timerIntervalTicks.toLong() else 20L
                        if (currentTick % interval == 0L) executeEventCommands(p.id, ev.id, page.commands, out)
                    }
                    EventTriggerType.CLOCK_PHASE -> {
                        if (phaseChanged && (page.triggerClockPhase.isBlank() || page.triggerClockPhase.equals(curPhase, ignoreCase = true))) {
                            executeEventCommands(p.id, ev.id, page.commands, out)
                        }
                    }
                    else -> Unit
                }
            }
        }
    }
}

/**
 * Dispatches discrete extended triggers (ITEM_USED, NPC_KILLED, QUEST_STATE_CHANGED, WORLD_FLAG_CHANGED) (E1).
 */
fun WorldSimulation.fireTriggerEvents(
    mapId: Int,
    playerId: String,
    trigger: EventTriggerType,
    matchId: Int = 0,
    matchTag: String = "",
    out: MutableList<WorldSimulationEvent>
) {
    val map = maps[mapId] ?: return
    val player = players[playerId] ?: return
    for (eid in map.eventIds.sorted()) {
        val ev = events[eid] ?: continue
        val page = resolveActiveEventPageImpl(player, ev) ?: continue
        if (page.trigger != trigger) continue
        val matched = when (trigger) {
            EventTriggerType.ITEM_USED -> page.triggerItemId == 0 || page.triggerItemId == matchId
            EventTriggerType.NPC_KILLED -> page.triggerNpcId == 0 || page.triggerNpcId == matchId
            EventTriggerType.QUEST_STATE_CHANGED -> page.triggerQuestId == 0 || page.triggerQuestId == matchId
            EventTriggerType.WORLD_FLAG_CHANGED -> page.triggerFlagId.isBlank() || page.triggerFlagId == matchTag
            else -> false
        }
        if (matched) executeEventCommands(playerId, ev.id, page.commands, out)
    }
}

/**
 * True when a quest that was handed in can be taken again as a new one: it is repeatable with a [QuestDefinition.cooldownTicks],
 * and that many world ticks have passed since the hand-in. Quests with no cooldown keep the old rule (never "not started" again).
 */
internal fun WorldSimulation.questReady(def: com.morgana.domain.event.QuestDefinition?, state: PlayerQuestState): Boolean =
    def != null && def.repeatable && def.cooldownTicks > 0L && state.status == QuestStatus.COMPLETED &&
        effectiveWorldTick() - state.completedAtTick >= def.cooldownTicks
