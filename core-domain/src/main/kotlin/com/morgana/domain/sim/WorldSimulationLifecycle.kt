package com.morgana.domain.sim

import com.morgana.domain.access.AccessLevel
import com.morgana.domain.access.PermissionFlag
import com.morgana.domain.combat.CombatModule
import com.morgana.domain.combat.RealtimeCombatModule
import com.morgana.domain.content.AnimationDefinition
import com.morgana.domain.content.ClassDefinition
import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.content.RecipeDefinition
import com.morgana.domain.content.ResourceDefinition
import com.morgana.domain.content.ShopDefinition
import com.morgana.domain.content.SpellDefinition
import com.morgana.domain.content.SpellTargetType
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.GuildDocument
import com.morgana.domain.entity.MapGroundItem
import com.morgana.domain.entity.MapNpcInstance
import com.morgana.domain.entity.MapProjectile
import com.morgana.domain.entity.PkMode
import com.morgana.domain.entity.MapResourceState
import com.morgana.domain.entity.PartyState
import com.morgana.domain.entity.TradeSessionState
import com.morgana.domain.event.CommonEventDefinition
import com.morgana.domain.event.CommonEventTrigger
import com.morgana.domain.event.EventCommand
import com.morgana.domain.event.EventDefinition
import com.morgana.domain.event.EventPage
import com.morgana.domain.event.EventTriggerType
import com.morgana.domain.event.PlayerQuestState
import com.morgana.domain.event.QuestDefinition
import com.morgana.domain.event.QuestObjectiveType
import com.morgana.domain.event.QuestStatus
import com.morgana.domain.item.EquipmentSlot
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemStack
import com.morgana.domain.item.ItemType
import com.morgana.domain.item.ToolType
import com.morgana.domain.item.WeaponStyle
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapMoral
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.map.VitalType
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.VitalRole
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.MovementMode
import com.morgana.domain.spatial.TileCoord
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.stats.ActiveStatusEffect
import com.morgana.domain.stats.StatusEffectType
import com.morgana.domain.stats.VitalState
import com.morgana.domain.script.NoOpScriptRuntime
import com.morgana.domain.script.ScriptEntitySnapshot
import com.morgana.domain.script.ScriptMapSnapshot
import com.morgana.domain.script.ScriptNpcSnapshot
import com.morgana.domain.script.ScriptPlayerSnapshot
import com.morgana.domain.script.ScriptRuntime
import com.morgana.domain.script.ScriptWorldView
import com.morgana.domain.script.ScriptEffect
import kotlin.math.abs
import kotlin.math.max

/** Map registration, tile edits, spawn syncing, and player join/leave lifecycle. */

// -------------------------------------------------------------------------
// Map & World Initialization
// -------------------------------------------------------------------------

/**
 * How fully [mapId] is kept supplied, in percent: 100 unless the game defines `populationScaling` and the map is not exempt, then
 * the density for the players on it now (see [com.morgana.domain.game.PopulationScalingDefinition]). Instance copies are never scaled.
 */
internal fun WorldSimulation.populationPercentImpl(mapId: Int): Int {
    val scaling = game.definition.populationScaling ?: return 100
    if (mapId in scaling.exemptMapIds || MapInstances.isInstanceId(mapId)) return 100
    return scaling.densityPercent(players.values.count { it.position.mapId == mapId })
}

/** Removes the monsters of [npcId] (all when 0) from [mapId] without loot or experience; returns how many went. */
internal fun WorldSimulation.despawnNpcsImpl(mapId: Int, npcId: Int = 0, out: MutableList<WorldSimulationEvent> = mutableListOf()): Int {
    val list = mapNpcs[mapId] ?: return 0
    val before = list.size
    list.removeAll { npcId == 0 || it.npcId == npcId }
    val removed = before - list.size
    if (removed > 0) out += WorldSimulationEvent.MapRuntimeReset(mapId)
    return removed
}

/** Places a script's NPC (see [com.morgana.domain.script.ScriptEffect.SpawnNpc]); true when it was placed. */
internal fun WorldSimulation.spawnScriptNpcImpl(effect: com.morgana.domain.script.ScriptEffect.SpawnNpc, out: MutableList<WorldSimulationEvent>): Boolean {
    val map = maps[effect.mapId] ?: return false
    val def = npcs[effect.npcId] ?: return false
    val list = mapNpcs.getOrPut(map.id) { mutableListOf() }
    if (effect.instanceId.isBlank() || list.any { it.instanceId == effect.instanceId }) return false
    fun free(x: Int, y: Int) = map.isInBounds(x, y) && map.getCell(x, y)?.isBlocked != true &&
        list.none { it.isAlive && it.tileX == x && it.tileY == y } && players.values.none { it.position.mapId == map.id && it.position.tileX == x && it.position.tileY == y }
    val spot = (0..3).asSequence().flatMap { r ->
        (-r..r).asSequence().flatMap { dy -> (-r..r).asSequence().filter { dx -> maxOf(kotlin.math.abs(dx), kotlin.math.abs(dy)) == r }.map { dx -> effect.x + dx to effect.y + dy } }
    }.firstOrNull { (x, y) -> free(x, y) } ?: return false
    val variant = when (effect.variant) {
        null -> rollVariantForNpc(def)
        "none" -> null
        else -> game.definition.combat.enemyVariants.firstOrNull { it.id == effect.variant }
    }
    // A monster joins at the toughness of its kind already there, else of any scaled monster (a dungeon's difficulty).
    val scale = if (def.behavior == NpcBehavior.PASSIVE || def.behavior == NpcBehavior.ATTACK_ON_SIGHT) {
        (list.firstOrNull { it.npcId == def.id && it.scale != null } ?: list.firstOrNull { it.scale != null && it.ownerId == null })?.scale
    } else null
    val npc = MapNpcInstance(
        instanceId = effect.instanceId, spawnSlotIndex = -1, npcId = def.id, mapId = map.id,
        tileX = spot.first, tileY = spot.second, homeX = spot.first, homeY = spot.second,
        vitals = spawnVitalsForNpc(def, variant, scale), variantId = variant?.id, scale = scale
    )
    list.add(npc)
    out.add(WorldSimulationEvent.NpcUpdated(npc))
    return true
}

/** Puts the monsters, resource nodes, loot and projectiles of [mapId] back to a fresh start (see [com.morgana.domain.script.ScriptEffect.ResetMap]). */
internal fun WorldSimulation.resetMapRuntimeImpl(mapId: Int, out: MutableList<WorldSimulationEvent> = mutableListOf()): Boolean {
    restoreAllTiles(mapId, out)
    val map = maps[mapId] ?: return false
    mapNpcs[mapId]?.clear()
    mapResources[mapId]?.clear()
    mapGroundItems.remove(mapId)
    mapProjectiles.remove(mapId)
    syncMapNpcSpawnsImpl(map)
    syncMapResourceNodesImpl(map)
    clearMapNavCaches(mapId)
    out += WorldSimulationEvent.MapRuntimeReset(mapId)
    return true
}

internal fun WorldSimulation.registerMapImpl(map: MapDefinition) {
    // A new version of the map replaces whatever scripts had changed on the old one.
    tileOriginals.remove(map.id)
    maps[map.id] = map
    if (map.worldX != null && game.definition.worldLayout?.enabled == true) relinkWorldImpl()
    syncMapNpcSpawnsImpl(map)
    syncMapResourceNodesImpl(map)
    clearMapNavCaches(map.id)
}

/**
 * Puts [cell] on the tile ([x], [y]) of [mapId] for the rest of the run (see [tileOriginals]) and announces it. The map keeps its
 * revision: the change is runtime state, not a new version of the map. Returns false when the map or tile does not exist or
 * the tile already holds [cell].
 */
internal fun WorldSimulation.setTileCellImpl(mapId: Int, x: Int, y: Int, cell: com.morgana.domain.map.MapCell, out: MutableList<WorldSimulationEvent> = mutableListOf()): Boolean {
    val map = maps[mapId] ?: return false
    if (!map.isInBounds(x, y)) return false
    val index = map.cellIndex(x, y)
    val old = map.cells[index]
    if (old == cell) return false
    val originals = tileOriginals.getOrPut(mapId) { sortedMapOf() }
    when {
        index !in originals -> originals[index] = old
        originals[index] == cell -> originals.remove(index)
    }
    if (originals.isEmpty()) tileOriginals.remove(mapId)
    maps[mapId] = map.withCell(x, y, cell, bumpRevision = false)
    // The seamless world keeps its own copies of the placed maps (border crossings read them).
    if (layout.isPlaced(mapId)) relinkWorldImpl()
    bumpMapNavVersion(mapId)
    out += WorldSimulationEvent.TilesChanged(mapId, listOf(com.morgana.domain.map.TileChange(x, y, cell)))
    return true
}

/** Puts the tile ([x], [y]) of [mapId] back as the map was loaded; false when it was not changed. */
internal fun WorldSimulation.restoreTileImpl(mapId: Int, x: Int, y: Int, out: MutableList<WorldSimulationEvent> = mutableListOf()): Boolean {
    val map = maps[mapId] ?: return false
    if (!map.isInBounds(x, y)) return false
    val original = tileOriginals[mapId]?.get(map.cellIndex(x, y)) ?: return false
    return setTileCell(mapId, x, y, original, out)
}

/** Puts back every tile of [mapId] that scripts changed, announced as one [WorldSimulationEvent.TilesChanged]. */
internal fun WorldSimulation.restoreAllTilesImpl(mapId: Int, out: MutableList<WorldSimulationEvent> = mutableListOf()) {
    val originals = tileOriginals.remove(mapId) ?: return
    val map = maps[mapId] ?: return
    val cells = map.cells.toMutableList()
    val changes = originals.map { (index, cell) ->
        cells[index] = cell
        com.morgana.domain.map.TileChange(index % map.width, index / map.width, cell)
    }
    maps[mapId] = map.copy(cells = cells)
    if (layout.isPlaced(mapId)) relinkWorldImpl()
    bumpMapNavVersion(mapId)
    out += WorldSimulationEvent.TilesChanged(mapId, changes)
}

/** The tile ([x], [y]) of [mapId] as the map was loaded, before any run-time change; null off the map. */
internal fun WorldSimulation.authoredCellImpl(mapId: Int, x: Int, y: Int): com.morgana.domain.map.MapCell? {
    val map = maps[mapId] ?: return null
    if (!map.isInBounds(x, y)) return null
    val index = map.cellIndex(x, y)
    return tileOriginals[mapId]?.get(index) ?: map.cells[index]
}

/** True when a script has changed the tile ([x], [y]) of [mapId]. */
internal fun WorldSimulation.isTileEditedImpl(mapId: Int, x: Int, y: Int): Boolean {
    val map = maps[mapId] ?: return false
    return map.isInBounds(x, y) && tileOriginals[mapId]?.containsKey(map.cellIndex(x, y)) == true
}

/** [mapId] as it was loaded, without the tiles scripts changed since; null for an unknown map. */
internal fun WorldSimulation.authoredMapImpl(mapId: Int): MapDefinition? {
    val map = maps[mapId] ?: return null
    val originals = tileOriginals[mapId] ?: return map
    val cells = map.cells.toMutableList()
    for ((index, cell) in originals) cells[index] = cell
    return map.copy(cells = cells)
}

/** The cells scripts changed, as they are now: map id to cell index to cell, in order (for the replay hash). */
internal fun WorldSimulation.tileEditsSnapshotImpl(): Map<Int, Map<Int, com.morgana.domain.map.MapCell>> =
    tileOriginals.mapValues { (mapId, originals) ->
        val cells = maps[mapId]?.cells
        originals.keys.associateWith { cells?.get(it) ?: com.morgana.domain.map.MapCell() }.toSortedMap()
    }.toSortedMap()

/** Rebuilds [layout] from the registered maps and makes each placed map's N/S/E/W links say what the geometry says. */
internal fun WorldSimulation.relinkWorldImpl() {
    layout = com.morgana.domain.map.WorldLayout(maps.values)
    if (layout.isEmpty) return
    for (m in maps.values.toList()) if (layout.isPlaced(m.id)) {
        val links = layout.linksOf(m)
        if (links != m.neighbors) maps[m.id] = m.copy(neighbors = links)
    }
}


/** The variant rolled for [npc] at spawn, ignoring any dungeon scaling. */
internal fun WorldSimulation.rolledVariantImpl(npc: MapNpcInstance): com.morgana.domain.game.EnemyVariantDefinition? {
    val vid = npc.variantId ?: return null
    return game.definition.combat.enemyVariants.firstOrNull { it.id == vid }
}

/**
 * What toughens [npc]: its rolled variant, with the dungeon's [NpcScale] folded in (attack and XP multiply; the level
 * bonus is added for display and XP offsets through [npcLevelShift], not here). Null for an ordinary monster.
 */
internal fun WorldSimulation.npcVariantImpl(npc: MapNpcInstance): com.morgana.domain.game.EnemyVariantDefinition? {
    val v = rolledVariant(npc)
    val s = npc.scale ?: return v
    val base = v ?: com.morgana.domain.game.EnemyVariantDefinition(id = "scaled", label = "", levelBonus = 0)
    return base.copy(
        attackPercent = base.attackPercent * s.attackPercent / 100,
        xpPercent = base.xpPercent * s.xpPercent / 100,
        dropRatePercent = base.dropRatePercent * s.dropRatePercent / 100
    )
}

/** Levels a dungeon's scaling adds to (or takes from) [npc] for XP offsets. */
internal fun WorldSimulation.npcLevelShiftImpl(npc: MapNpcInstance): Int = npc.scale?.levelBonus ?: 0

internal fun WorldSimulation.rollVariantForNpcImpl(npcDef: NpcDefinition?): com.morgana.domain.game.EnemyVariantDefinition? {
    if (npcDef == null) return null
    val variants = game.definition.combat.enemyVariants
    if (variants.isEmpty()) return null
    if (npcDef.behavior != NpcBehavior.PASSIVE && npcDef.behavior != NpcBehavior.ATTACK_ON_SIGHT) return null
    if (npcDef.xpReward <= 0L || npcDef.title.contains("Boss", ignoreCase = true)) return null
    if (!monsterMayBeElite(npcDef)) return null // a scripted boss is never also an elite
    val roll = rng.nextInt(10_000)
    var acc = 0
    for (v in variants) {
        if (v.spawnBasisPoints <= 0) continue
        acc += v.spawnBasisPoints
        if (roll < acc) return v
    }
    return null
}

internal fun WorldSimulation.spawnVitalsForNpcImpl(
    npcDef: NpcDefinition?,
    variant: com.morgana.domain.game.EnemyVariantDefinition?,
    scale: com.morgana.domain.entity.NpcScale? = null
): Map<String, VitalState> = game.definition.vitals.associate { v ->
    val baseMax = npcDef?.vitals?.get(v.id) ?: if (v.role == VitalRole.LIFE) 50 else 20
    val variantMax = if (v.role == VitalRole.LIFE && variant != null) {
        ((baseMax.toLong() * variant.hpPercent) / 100L).toInt().coerceAtLeast(1)
    } else {
        baseMax
    }
    val maxVal = if (v.role == VitalRole.LIFE && scale != null) {
        ((variantMax.toLong() * scale.hpPercent) / 100L).toInt().coerceAtLeast(1)
    } else {
        variantMax
    }
    v.id to VitalState(cur = maxVal, max = maxVal)
}

internal fun WorldSimulation.syncMapNpcSpawnsImpl(map: MapDefinition) {
    val list = mapNpcs.getOrPut(map.id) { mutableListOf() }
    // A map that is swapped while the world runs (a hot reload, an F1 edit) keeps the monsters whose spawn slot did not change.
    val previous = list.toList()
    list.clear()
    for (slot in map.npcSpawns) {
        val homeX = slot.spawnX.coerceIn(0, map.width - 1)
        val homeY = slot.spawnY.coerceIn(0, map.height - 1)
        val kept = previous.firstOrNull { it.spawnSlotIndex == slot.slotIndex && it.npcId == slot.npcId && it.homeX == homeX && it.homeY == homeY }
        if (kept != null) {
            list.add(kept)
            continue
        }
        val npcDef = npcs[slot.npcId]
        val variant = rollVariantForNpc(npcDef)
        val vMap = spawnVitalsForNpc(npcDef, variant)
        list.add(
            MapNpcInstance(
                instanceId = "npc-${map.id}-${slot.slotIndex}",
                spawnSlotIndex = slot.slotIndex,
                npcId = slot.npcId,
                mapId = map.id,
                tileX = slot.spawnX.coerceIn(0, map.width - 1),
                tileY = slot.spawnY.coerceIn(0, map.height - 1),
                homeX = slot.spawnX.coerceIn(0, map.width - 1),
                homeY = slot.spawnY.coerceIn(0, map.height - 1),
                vitals = vMap,
                variantId = variant?.id
            )
        )
    }
}


internal fun WorldSimulation.syncMapResourceNodesImpl(map: MapDefinition) {
    val nodeMap = mapResources.getOrPut(map.id) { linkedMapOf() }
    // Nodes that are still the same resource on the same tile keep their health and respawn timer.
    val previous = nodeMap.toMap()
    nodeMap.clear()
    for (y in 0 until map.height) {
        for (x in 0 until map.width) {
            val cell = map.getCell(x, y) ?: continue
            val attr = cell.find<TileAttribute.ResourceNode>()
            if (attr != null) {
                val resDef = resources[attr.resourceId]
                val maxHealth = resDef?.maxHealth ?: 3
                val coord = TileCoord(x, y)
                val keptNode = previous[coord]?.takeIf { it.resourceId == attr.resourceId }
                if (keptNode != null) {
                    nodeMap[coord] = keptNode
                    continue
                }
                nodeMap[coord] = MapResourceState(
                    mapId = map.id,
                    tileX = x,
                    tileY = y,
                    resourceId = attr.resourceId,
                    currentHealth = maxHealth,
                    depleted = false,
                    respawnAtTick = 0L
                )
            }
        }
    }
}


internal fun WorldSimulation.spawnOrUpdatePlayerImpl(character: CharacterState): List<WorldSimulationEvent> {
    val isNewSpawn = character.id !in players
    // A character entering the simulation was saved by an earlier run whose clock may be ahead of this one.
    val fromStore = if (isNewSpawn) positionAfterLogin(withTimersFromThisClockImpl(character)) else character
    // A game that raised its bag size gives existing characters the room at their next login (never takes any away).
    val roomy = if (isNewSpawn) fromStore.copy(inventory = fromStore.inventory.grownTo(game.definition.inventorySlots)) else fromStore
    // A spell restricted to other classes (a game that added the restriction after the character learned it) is forgotten.
    val classSafe = if (isNewSpawn) {
        roomy.copy(
            knownSpellIds = roomy.knownSpellIds.filter { id ->
                val sp = spells[id]
                sp == null || sp.classReqIds.isEmpty() || roomy.classId in sp.classReqIds
            }
        )
    } else roomy
    val rested = if (isNewSpawn) withRestedPoolFromAbsence(classSafe) else classSafe
    val loginOut = mutableListOf<WorldSimulationEvent>()
    val trained = if (isNewSpawn) resolveOfflineTrainingOnLogin(rested, loginOut) else rested
    val recalculated = trained.recalculateVitals(game, items, refill = false)
    players[recalculated.id] = recalculated
    // A character who logged out as a ghost wakes at home: the revive window belongs to the session they died in.
    val settled = if (isNewSpawn && recalculated.isGhost) {
        releaseGhostImpl(recalculated.id)
        players.getValue(recalculated.id)
    } else recalculated
    val out = mutableListOf<WorldSimulationEvent>(
        WorldSimulationEvent.CharacterUpdated(settled),
        WorldSimulationEvent.PlayerMoved(settled, settled.position.mapId, settled.position.mapId)
    )
    out.addAll(loginOut)
    if (isNewSpawn) {
        if (game.definition.rested?.enabled == true && settled.restedXp > 0L) {
            out.add(tellPlayer(settled, "You feel rested: kills pay bonus XP for a while.", "GOOD"))
        }
        fireCommonEvents(settled.id, CommonEventTrigger.ON_LOGIN, out)
        fireMapEntryEvents(settled.id, out)
    }
    return out
}


/**
 * [currentTick] restarts at 0 on every launch, but `lastMoveTick`, `lastAttackTick` and `spellCooldowns` are saved
 * with the character as absolute ticks. A value from a longer previous run would sit in this run's future and keep
 * rejecting the player's moves, attacks and spells until this clock caught up. Keeps only values this clock could
 * have produced (so logging out and in within one run cannot shed a real cooldown) and drops the rest.
 */
internal fun WorldSimulation.withTimersFromThisClockImpl(character: CharacterState): CharacterState {
    val keptCooldowns = character.spellCooldowns.filter { (spellId, readyTick) ->
        // A cooldown set by this run is at most one full cooldown ahead of now (it was cast at or before now).
        val spell = spells[spellId]
        readyTick <= currentTick || (spell != null && readyTick - currentTick <= spell.cooldownTicks)
    }
    val moveTick = if (character.lastMoveTick <= currentTick) character.lastMoveTick else 0L
    val attackTick = if (character.lastAttackTick <= currentTick) character.lastAttackTick else 0L
    return if (moveTick == character.lastMoveTick && attackTick == character.lastAttackTick &&
        keptCooldowns.size == character.spellCooldowns.size
    ) {
        character
    } else {
        character.copy(lastMoveTick = moveTick, lastAttackTick = attackTick, spellCooldowns = keptCooldowns)
    }
}

internal fun WorldSimulation.removePlayerImpl(characterId: String): List<WorldSimulationEvent> {
    if (characterId !in players) return emptyList()
    val out = mutableListOf<WorldSimulationEvent>()
    finishPendingEventsOnDisconnect(characterId, out)
    stalls.remove(characterId)
    val removed = players.remove(characterId)?.let { stampTrainingLogout(it) } ?: return out
    if (game.definition.training?.enabled == true) {
        out.add(WorldSimulationEvent.CharacterUpdated(removed))
    }
    lastPvpCombatTick.remove(characterId)
    craftingAnchors.remove(characterId)
    shopSessions.remove(characterId)
    shopBuybacks.remove(characterId)
    pendingDialogues.remove(characterId)
    pendingEventWaits.remove(characterId)
    pendingTextInputs.remove(characterId)
    lastHarvestTick.remove(characterId)
    // Cancel any active trade session involving this player
    val activeTrade = tradeSessions.values.firstOrNull { it.initiatorId == characterId || it.partnerId == characterId }
    if (activeTrade != null) {
        tradeSessions.remove(activeTrade.sessionId)
        out.add(WorldSimulationEvent.TradeUpdated(listOf(activeTrade.initiatorId, activeTrade.partnerId), null))
    }
    return out
}
