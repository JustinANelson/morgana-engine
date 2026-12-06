package com.morgana.domain.map

import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.content.RecipeDefinition
import com.morgana.domain.content.ResourceDefinition
import com.morgana.domain.content.ShopDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.event.EventCommand
import com.morgana.domain.event.EventDefinition
import com.morgana.domain.event.PlayerQuestState
import com.morgana.domain.event.QuestDefinition
import com.morgana.domain.event.QuestGuide
import com.morgana.domain.event.QuestObjectiveType
import com.morgana.domain.event.QuestStatus
import kotlin.math.abs

/**
 * Quest directions for both on-map targets (including those outside the client's AOI window) and cross-map targets,
 * plus NPC quest-giver (`AVAILABLE`) and quest-completion (`TURN_IN` / `IN_PROGRESS`) marker computation.
 */
object QuestGuides {
    /** Most guides sent at once across all active quest objectives. */
    const val MAX_GUIDES = 12

    data class EventQuestLinks(
        val starts: Set<Int> = emptySet(),
        val completes: Set<Int> = emptySet(),
        val shopIds: Set<Int> = emptySet(),
        val craftingStations: Set<com.morgana.domain.content.CraftingStationType> = emptySet()
    )

    /** Walks every page and nested command branch of [events] to discover quest starts/completions, shops, and stations. */
    fun extractEventQuestLinks(events: Map<Int, EventDefinition>): Map<Int, EventQuestLinks> {
        val out = HashMap<Int, EventQuestLinks>(events.size)
        for ((id, ev) in events) {
            val starts = LinkedHashSet<Int>()
            val completes = LinkedHashSet<Int>()
            val shops = LinkedHashSet<Int>()
            val stations = LinkedHashSet<com.morgana.domain.content.CraftingStationType>()
            fun walk(cmds: List<EventCommand>) {
                for (cmd in cmds) {
                    when (cmd) {
                        is EventCommand.StartQuest -> starts.add(cmd.questId)
                        is EventCommand.CompleteQuest -> completes.add(cmd.questId)
                        is EventCommand.OpenShop -> shops.add(cmd.shopId)
                        is EventCommand.OpenCrafting -> stations.add(cmd.stationType)
                        is EventCommand.ShowDialogue -> {
                            for (choice in cmd.choices) walk(choice.commands)
                        }
                        is EventCommand.Conditional -> {
                            walk(cmd.then)
                            walk(cmd.otherwise)
                        }
                        is EventCommand.Loop -> walk(cmd.commands)
                        else -> {}
                    }
                }
            }
            for (page in ev.pages) walk(page.commands)
            out[id] = EventQuestLinks(starts, completes, shops, stations)
        }
        return out
    }

    /**
     * Computes overhead marker states (`"TURN_IN"`, `"AVAILABLE"`, `"IN_PROGRESS"`) per NPC definition id for [character].
     */
    fun computeNpcMarkers(
        character: CharacterState,
        maps: Map<Int, MapDefinition>,
        npcs: Map<Int, NpcDefinition>,
        events: Map<Int, EventDefinition>,
        quests: Map<Int, QuestDefinition>,
        currentTick: Long = 0L
    ): Map<Int, String> {
        if (events.isEmpty() || quests.isEmpty() || npcs.isEmpty()) return emptyMap()
        val links = extractEventQuestLinks(events)
        val eventsByPos = HashMap<Triple<Int, Int, Int>, MutableList<Int>>()
        for (ev in events.values) {
            eventsByPos.getOrPut(Triple(ev.mapId, ev.tileX, ev.tileY)) { mutableListOf() }.add(ev.id)
        }
        val npcEventIds = HashMap<Int, MutableSet<Int>>()
        for (npc in npcs.values) {
            if (npc.eventId > 0) npcEventIds.getOrPut(npc.id) { LinkedHashSet() }.add(npc.eventId)
        }
        for (map in maps.values) {
            for (spawn in map.npcSpawns) {
                eventsByPos[Triple(map.id, spawn.spawnX, spawn.spawnY)]?.let { evIds ->
                    npcEventIds.getOrPut(spawn.npcId) { LinkedHashSet() }.addAll(evIds)
                }
            }
        }

        val markers = LinkedHashMap<Int, String>()
        for ((npcId, evIds) in npcEventIds) {
            var hasTurnIn = false
            var hasAvailable = false
            var hasInProgress = false
            for (evId in evIds) {
                val link = links[evId] ?: continue
                for (qid in link.completes) {
                    val qDef = quests[qid] ?: continue
                    val qState = character.quests[qid] ?: continue
                    if (qState.status == QuestStatus.IN_PROGRESS) {
                        if (isQuestReadyToTurnIn(qState, qDef)) {
                            hasTurnIn = true
                        } else {
                            hasInProgress = true
                        }
                    }
                }
                for (qid in link.starts) {
                    val qDef = quests[qid] ?: continue
                    if (isQuestAvailable(character, qDef, currentTick)) {
                        hasAvailable = true
                    }
                }
            }
            when {
                hasTurnIn -> markers[npcId] = "TURN_IN"
                hasAvailable -> markers[npcId] = "AVAILABLE"
                hasInProgress -> markers[npcId] = "IN_PROGRESS"
            }
        }
        return markers
    }

    private fun isQuestReadyToTurnIn(state: PlayerQuestState, def: QuestDefinition): Boolean =
        state.status == QuestStatus.IN_PROGRESS &&
            def.objectives.indices.all { i -> state.objectiveCounts.getOrElse(i) { 0 } >= def.objectives[i].requiredCount }

    private fun isQuestAvailable(character: CharacterState, def: QuestDefinition, currentTick: Long): Boolean {
        if (character.level < def.levelReq) return false
        for (preId in def.prerequisiteQuestIds) {
            if (character.quests[preId]?.status != QuestStatus.COMPLETED) return false
        }
        val state = character.quests[def.id] ?: return true
        return when (state.status) {
            QuestStatus.IN_PROGRESS -> false
            QuestStatus.COMPLETED -> def.repeatable && (def.cooldownTicks <= 0 || currentTick - state.completedAtTick >= def.cooldownTicks)
        }
    }

    fun compute(
        maps: Map<Int, MapDefinition>,
        mapId: Int,
        tileX: Int,
        tileY: Int,
        quests: Map<Int, PlayerQuestState>,
        definitions: Map<Int, QuestDefinition>,
        events: Map<Int, EventDefinition> = emptyMap(),
        npcs: Map<Int, NpcDefinition> = emptyMap(),
        resources: Map<Int, ResourceDefinition> = emptyMap(),
        recipes: Map<Int, RecipeDefinition> = emptyMap(),
        shops: Map<Int, ShopDefinition> = emptyMap(),
        liveTargets: ((mapId: Int, type: QuestObjectiveType, targetId: Int) -> List<Pair<Int, Int>>)? = null
    ): List<QuestGuide> {
        val here = maps[mapId] ?: return emptyList()
        val seamless = seamlessComponent(maps, here)
        val hereWX = here.worldX ?: 0
        val hereWY = here.worldY ?: 0
        val playerWX = hereWX + tileX
        val playerWY = hereWY + tileY
        val links = if (events.isNotEmpty()) extractEventQuestLinks(events) else emptyMap()
        val out = mutableListOf<QuestGuide>()

        fun emitGuideToTargets(
            questId: Int,
            objectiveIndex: Int,
            targets: Set<Int>,
            kind: String,
            label: String,
            useLiveType: QuestObjectiveType? = null,
            useLiveTargetId: Int = 0,
            tileFinder: (MapDefinition) -> List<Pair<Int, Int>>
        ): Boolean {
            if (targets.isEmpty()) return false
            val seamlessTargets = targets.filter { it in seamless }
            if (seamlessTargets.isNotEmpty() && seamless.size > 1) {
                fun pickBestSeamless(useLive: Boolean): Triple<MapDefinition, Pair<Int, Int>, Int>? =
                    seamlessTargets.asSequence().flatMap { tid ->
                        val m = maps.getValue(tid)
                        val mWX = m.worldX ?: return@flatMap emptySequence()
                        val mWY = m.worldY ?: return@flatMap emptySequence()
                        val pts = if (useLive && liveTargets != null && useLiveType != null) {
                            liveTargets(tid, useLiveType, useLiveTargetId)
                        } else {
                            tileFinder(m)
                        }
                        pts.asSequence().map { (tx, ty) ->
                            val wx = mWX + tx
                            val wy = mWY + ty
                            Triple(m, wx - hereWX to wy - hereWY, abs(wx - playerWX) + abs(wy - playerWY))
                        }
                    }.minWithOrNull(compareBy<Triple<MapDefinition, Pair<Int, Int>, Int>>({ it.third }, { it.first.id }, { it.second.second }, { it.second.first }))

                val best = (if (liveTargets != null && useLiveType != null) pickBestSeamless(useLive = true) else null)
                    ?: pickBestSeamless(useLive = false)
                if (best != null) {
                    val (targetMap, rel, _) = best
                    out.add(QuestGuide(questId, objectiveIndex, mapId, rel.first, rel.second, targetMap.name, targetMap.name, kind, label))
                    return true
                }
            }

            if (mapId in targets) {
                val livePts = if (useLiveType != null) liveTargets?.invoke(mapId, useLiveType, useLiveTargetId).orEmpty() else emptyList()
                val candidates = livePts.ifEmpty { tileFinder(here) }
                val local = candidates
                    .minWithOrNull(compareBy<Pair<Int, Int>>({ abs(it.first - tileX) + abs(it.second - tileY) }, { it.second }, { it.first }))
                    ?: return false
                out.add(QuestGuide(questId, objectiveIndex, mapId, local.first, local.second, here.name, here.name, kind, label))
                return true
            }

            val seamlessWarp = if (seamless.size > 1) nearestSeamlessWarpTo(maps, seamless, hereWX, hereWY, playerWX, playerWY, targets) else null
            if (seamlessWarp != null) {
                out.add(
                    QuestGuide(
                        questId,
                        objectiveIndex,
                        mapId,
                        seamlessWarp.relX,
                        seamlessWarp.relY,
                        maps.getValue(seamlessWarp.targetMapId).name,
                        maps.getValue(seamlessWarp.viaMapId).name,
                        kind,
                        label
                    )
                )
                return true
            }

            val route = firstHop(maps, mapId, targets) ?: return false
            val tile = exits(here, route.hop)
                .minWithOrNull(compareBy<Pair<Int, Int>>({ abs(it.first - tileX) + abs(it.second - tileY) }, { it.second }, { it.first }))
                ?: return false
            out.add(QuestGuide(questId, objectiveIndex, mapId, tile.first, tile.second, maps.getValue(route.target).name, maps.getValue(route.hop).name, kind, label))
            return true
        }

        for (state in quests.values) {
            if (out.size >= MAX_GUIDES) break
            if (state.status != QuestStatus.IN_PROGRESS) continue
            val def = definitions[state.questId] ?: continue

            if (isQuestReadyToTurnIn(state, def) && events.isNotEmpty()) {
                val turnInEventIds = links.filterValues { state.questId in it.completes }.keys
                val turnInNpcIds = npcs.values.filter { it.eventId in turnInEventIds }.map { it.id }.toSet()
                val turnInMapIds = LinkedHashSet<Int>()
                val turnInTilesByMap = HashMap<Int, MutableList<Pair<Int, Int>>>()
                var turnInLabel = "Turn in: ${def.name}"
                for (evId in turnInEventIds) {
                    val ev = events[evId] ?: continue
                    if (ev.mapId in maps) {
                        turnInMapIds.add(ev.mapId)
                        turnInTilesByMap.getOrPut(ev.mapId) { mutableListOf() }.add(ev.tileX to ev.tileY)
                        if (turnInLabel.startsWith("Turn in: ${def.name}")) {
                            turnInLabel = "Turn in: ${ev.name}"
                        }
                    }
                }
                for (m in maps.values) {
                    for (sp in m.npcSpawns) {
                        if (sp.npcId in turnInNpcIds) {
                            turnInMapIds.add(m.id)
                            turnInTilesByMap.getOrPut(m.id) { mutableListOf() }.add(sp.spawnX to sp.spawnY)
                            npcs[sp.npcId]?.name?.let { turnInLabel = "Turn in: $it" }
                        }
                    }
                }
                if (turnInMapIds.isNotEmpty()) {
                    emitGuideToTargets(
                        questId = state.questId,
                        objectiveIndex = -1,
                        targets = turnInMapIds,
                        kind = "TURN_IN",
                        label = turnInLabel
                    ) { m -> turnInTilesByMap[m.id].orEmpty() }
                }
                continue
            }

            for (index in def.objectives.indices) {
                if (out.size >= MAX_GUIDES) break
                val obj = def.objectives[index]
                if (state.objectiveCounts.getOrElse(index) { 0 } >= obj.requiredCount) continue

                when (obj.type) {
                    QuestObjectiveType.KILL_NPC,
                    QuestObjectiveType.TALK_TO_NPC,
                    QuestObjectiveType.HARVEST_RESOURCE,
                    QuestObjectiveType.VISIT_MAP -> {
                        val targets = mapsHolding(maps, obj.type, obj.targetId)
                        val lbl = obj.description.ifBlank { def.name }
                        emitGuideToTargets(
                            questId = state.questId,
                            objectiveIndex = index,
                            targets = targets,
                            kind = "OBJECTIVE",
                            label = lbl,
                            useLiveType = obj.type,
                            useLiveTargetId = obj.targetId
                        ) { m ->
                            if (obj.type == QuestObjectiveType.VISIT_MAP) {
                                if (m.id == mapId) emptyList() else listOf(m.width / 2 to m.height / 2)
                            } else {
                                localTiles(m, obj.type, obj.targetId)
                            }
                        }
                    }
                    QuestObjectiveType.COLLECT_ITEM -> {
                        val dropNpcIds = npcs.values.filter { n -> n.drops.any { it.itemId == obj.targetId } }.map { it.id }.toSet()
                        val resIds = resources.values.filter { it.rewardItemId == obj.targetId }.map { it.id }.toSet()
                        val shopIds = shops.values.filter { s -> s.entries.any { it.itemId == obj.targetId } }.map { it.id }.toSet()
                        val shopNpcIds = npcs.values.filter { it.shopId in shopIds }.map { it.id }.toSet()
                        val shopEventIds = links.filterValues { lk -> lk.shopIds.any { it in shopIds } }.keys
                        val targetMaps = LinkedHashSet<Int>()
                        val tilesByMap = HashMap<Int, MutableList<Pair<Int, Int>>>()
                        for (m in maps.values) {
                            for (sp in m.npcSpawns) {
                                if (sp.npcId in dropNpcIds || sp.npcId in shopNpcIds) {
                                    targetMaps.add(m.id)
                                    tilesByMap.getOrPut(m.id) { mutableListOf() }.add(sp.spawnX to sp.spawnY)
                                }
                            }
                            if (resIds.isNotEmpty() || shopIds.isNotEmpty()) {
                                for (y in 0 until m.height) for (x in 0 until m.width) {
                                    val cell = m.cells[y * m.width + x]
                                    val rId = cell.find<TileAttribute.ResourceNode>()?.resourceId
                                    val sId = cell.find<TileAttribute.ShopTile>()?.shopId
                                    if ((rId != null && rId in resIds) || (sId != null && sId in shopIds)) {
                                        targetMaps.add(m.id)
                                        tilesByMap.getOrPut(m.id) { mutableListOf() }.add(x to y)
                                    }
                                }
                            }
                        }
                        for (evId in shopEventIds) {
                            val ev = events[evId] ?: continue
                            if (ev.mapId in maps) {
                                targetMaps.add(ev.mapId)
                                tilesByMap.getOrPut(ev.mapId) { mutableListOf() }.add(ev.tileX to ev.tileY)
                            }
                        }
                        val lbl = obj.description.ifBlank { def.name }
                        emitGuideToTargets(state.questId, index, targetMaps, "OBJECTIVE", lbl) { m -> tilesByMap[m.id].orEmpty() }
                    }
                    QuestObjectiveType.CRAFT_RECIPE -> {
                        val recipe = recipes[obj.targetId]
                        if (recipe != null && recipe.stationType != com.morgana.domain.content.CraftingStationType.ANYWHERE) {
                            val stationEvIds = links.filterValues { recipe.stationType in it.craftingStations }.keys
                            val targetMaps = LinkedHashSet<Int>()
                            val tilesByMap = HashMap<Int, MutableList<Pair<Int, Int>>>()
                            for (evId in stationEvIds) {
                                val ev = events[evId] ?: continue
                                if (ev.mapId in maps) {
                                    targetMaps.add(ev.mapId)
                                    tilesByMap.getOrPut(ev.mapId) { mutableListOf() }.add(ev.tileX to ev.tileY)
                                }
                            }
                            val lbl = obj.description.ifBlank { "Craft: ${recipe.name}" }
                            emitGuideToTargets(state.questId, index, targetMaps, "OBJECTIVE", lbl) { m -> tilesByMap[m.id].orEmpty() }
                        }
                    }
                }
            }
        }
        return out
    }

    private data class SeamlessWarpTarget(val relX: Int, val relY: Int, val targetMapId: Int, val viaMapId: Int, val dist: Int)

    private fun seamlessComponent(maps: Map<Int, MapDefinition>, origin: MapDefinition): Set<Int> {
        if (origin.worldX == null || origin.worldY == null) return setOf(origin.id)
        val visited = linkedSetOf(origin.id)
        val queue = ArrayDeque<MapDefinition>()
        queue.add(origin)
        while (queue.isNotEmpty()) {
            val m = queue.removeFirst()
            val mWX = m.worldX ?: continue
            val mWY = m.worldY ?: continue
            val n = m.neighbors
            fun tryLink(neighborId: Int, expectX: Int, expectY: Int) {
                if (neighborId == 0 || neighborId in visited) return
                val nb = maps[neighborId] ?: return
                if (nb.worldX == expectX && nb.worldY == expectY) {
                    visited.add(neighborId)
                    queue.add(nb)
                }
            }
            tryLink(n.eastMapId, mWX + m.width, mWY)
            tryLink(n.westMapId, mWX - (maps[n.westMapId]?.width ?: 0), mWY)
            tryLink(n.southMapId, mWX, mWY + m.height)
            tryLink(n.northMapId, mWX, mWY - (maps[n.northMapId]?.height ?: 0))
        }
        return visited
    }

    private fun nearestSeamlessWarpTo(
        maps: Map<Int, MapDefinition>,
        seamless: Set<Int>,
        hereWX: Int,
        hereWY: Int,
        playerWX: Int,
        playerWY: Int,
        targets: Set<Int>
    ): SeamlessWarpTarget? {
        var best: SeamlessWarpTarget? = null
        for (mid in seamless) {
            val m = maps[mid] ?: continue
            val mWX = m.worldX ?: continue
            val mWY = m.worldY ?: continue
            for (y in 0 until m.height) for (x in 0 until m.width) {
                val warp = m.cells[y * m.width + x].find<TileAttribute.Warp>() ?: continue
                if (warp.targetMapId in seamless) continue
                val reachedTarget = if (warp.targetMapId in targets) warp.targetMapId else firstHop(maps, warp.targetMapId, targets)?.target
                if (reachedTarget != null) {
                    val wx = mWX + x
                    val wy = mWY + y
                    val dist = abs(wx - playerWX) + abs(wy - playerWY)
                    if (best == null || dist < best.dist) {
                        best = SeamlessWarpTarget(wx - hereWX, wy - hereWY, reachedTarget, warp.targetMapId, dist)
                    }
                }
            }
        }
        return best
    }

    /** The maps where an objective's target can be found: spawns for NPCs, resource nodes, or the map itself. */
    fun mapsHolding(maps: Map<Int, MapDefinition>, type: QuestObjectiveType, targetId: Int): Set<Int> = when (type) {
        QuestObjectiveType.KILL_NPC, QuestObjectiveType.TALK_TO_NPC -> maps.values.filter { m -> m.npcSpawns.any { it.npcId == targetId } }.map { it.id }.toSet()
        QuestObjectiveType.HARVEST_RESOURCE -> maps.values.filter { m -> m.cells.any { (it.find<TileAttribute.ResourceNode>())?.resourceId == targetId } }.map { it.id }.toSet()
        QuestObjectiveType.VISIT_MAP -> if (targetId in maps) setOf(targetId) else emptySet()
        QuestObjectiveType.COLLECT_ITEM, QuestObjectiveType.CRAFT_RECIPE -> emptySet()
    }

    private fun localTiles(map: MapDefinition, type: QuestObjectiveType, targetId: Int): List<Pair<Int, Int>> = when (type) {
        QuestObjectiveType.KILL_NPC, QuestObjectiveType.TALK_TO_NPC ->
            map.npcSpawns.filter { it.npcId == targetId }.map { it.spawnX to it.spawnY }
        QuestObjectiveType.HARVEST_RESOURCE -> buildList {
            for (y in 0 until map.height) for (x in 0 until map.width) {
                if ((map.cells[y * map.width + x].find<TileAttribute.ResourceNode>())?.resourceId == targetId) {
                    add(x to y)
                }
            }
        }
        QuestObjectiveType.VISIT_MAP, QuestObjectiveType.COLLECT_ITEM, QuestObjectiveType.CRAFT_RECIPE -> emptyList()
    }

    private class Route(val target: Int, val hop: Int)

    private fun firstHop(maps: Map<Int, MapDefinition>, from: Int, targets: Set<Int>): Route? {
        val hopOf = HashMap<Int, Int>()
        var frontier = listOf(from)
        val seen = hashSetOf(from)
        while (frontier.isNotEmpty()) {
            val found = frontier.filter { it in targets }.minOrNull()
            if (found != null) return Route(found, hopOf.getValue(found))
            val next = sortedSetOf<Int>()
            for (id in frontier) {
                for (n in neighbours(maps[id])) {
                    if (n in maps && seen.add(n)) {
                        hopOf[n] = if (id == from) n else hopOf.getValue(id)
                        next.add(n)
                    }
                }
            }
            frontier = next.toList()
        }
        return null
    }

    private fun neighbours(map: MapDefinition?): List<Int> {
        if (map == null) return emptyList()
        val n = map.neighbors
        val out = sortedSetOf<Int>()
        for (id in listOf(n.northMapId, n.southMapId, n.eastMapId, n.westMapId)) if (id != 0) out.add(id)
        for (cell in map.cells) (cell.find<TileAttribute.Warp>())?.let { out.add(it.targetMapId) }
        return out.toList()
    }

    private fun exits(map: MapDefinition, hop: Int): List<Pair<Int, Int>> {
        val tiles = mutableListOf<Pair<Int, Int>>()
        for (y in 0 until map.height) for (x in 0 until map.width) {
            if ((map.cells[y * map.width + x].find<TileAttribute.Warp>())?.targetMapId == hop) tiles.add(x to y)
        }
        fun open(x: Int, y: Int) = !map.cells[y * map.width + x].isBlocked
        val n = map.neighbors
        if (n.northMapId == hop) for (x in 0 until map.width) if (open(x, 0)) tiles.add(x to 0)
        if (n.southMapId == hop) for (x in 0 until map.width) if (open(x, map.height - 1)) tiles.add(x to map.height - 1)
        if (n.westMapId == hop) for (y in 0 until map.height) if (open(0, y)) tiles.add(0 to y)
        if (n.eastMapId == hop) for (y in 0 until map.height) if (open(map.width - 1, y)) tiles.add(map.width - 1 to y)
        return tiles
    }
}
