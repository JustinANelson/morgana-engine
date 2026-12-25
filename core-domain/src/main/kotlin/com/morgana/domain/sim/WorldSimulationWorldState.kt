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

/** Tick orchestration, jump/PvP rules, world-object queries/loading, and snapshots. */

internal fun WorldSimulation.stepTickImpl(deltaMs: Int = 50): List<WorldSimulationEvent> {
    require(deltaMs > 0) { "deltaMs must be positive" }
    currentTick += 1L
    val out = mutableListOf<WorldSimulationEvent>()

    // 1. Expire temporary unlocked doors
    profile("doors") {
        for ((_, doorMap) in unlockedDoors) {
            val iter = doorMap.entries.iterator()
            while (iter.hasNext()) {
                val entry = iter.next()
                if (currentTick >= entry.value) {
                    iter.remove()
                }
            }
        }
    }

    // 2. Respawn depleted resource nodes
    profile("resources") {
        for ((_, resOnMap) in mapResources) {
            for ((coord, state) in resOnMap.entries) {
                if (state.depleted && state.respawnAtTick > 0L && currentTick >= state.respawnAtTick) {
                    val resDef = resources[state.resourceId]
                    val restored = state.copy(
                        currentHealth = resDef?.maxHealth ?: 3,
                        depleted = false,
                        respawnAtTick = 0L
                    )
                    resOnMap[coord] = restored
                    out.add(WorldSimulationEvent.ResourceNodeChanged(restored))
                }
            }
        }
    }

    // 3. Despawn old ground items
    profile("groundItems") {
        for ((mapId, itemList) in mapGroundItems) {
            val removedAny = itemList.removeAll { it.despawnAtTick in 1..currentTick }
            if (removedAny) {
                out.add(WorldSimulationEvent.GroundItemsChanged(mapId, itemList.toList()))
            }
        }
    }

    // 4. Advance active projectiles
    profile("projectiles") { combat.tickProjectiles(this, out) }

    // 5. Tick status effects & natural regeneration on players + HealTrap tiles
    profile("players") {
        combat.tickPlayers(this, out)
        // A dash or leap may have carried a player over a map border: hand them to the map that lies there.
        settleBorderCrossings(out)
    }

    // 6. Tick NPC AI, status effects, combat, and respawns
    profile("npcs") {
        tickNpcs(out)
        tickHealthOrbs(out)
    }
    profile("swarms") { tickSwarms(out) }

    // 6b. Systems that run after the monsters (the Guild War starts and ends on schedule)
    tickSystems(TickStage.AFTER_NPCS, out)

    // 7. Resume timed event waits whose delay has elapsed
    profile("eventWaits") { tickEventWaits(out) }

    // 8. Run timer common events whose tick interval matches currentTick
    profile("commonEvents") { tickTimedCommonEvents(out) }
    profile("extendedEvents") { tickExtendedMapEvents(out) }

    // 8b. Systems that run after events (arena fights are paired and run, pets follow their owners and help in fights)
    tickSystems(TickStage.AFTER_EVENTS, out)

    // 8b. Online AFK mastery training (daily-capped, no offline food consumed)
    profile("afkTraining") { tickOnlineAfkTraining(out) }

    // 9. Close instances that have stood empty long enough
    profile("instances") { tickInstances(out) }

    return out
}

internal fun WorldSimulation.jumpToImpl(characterId: String, targetX: Int, targetY: Int): List<WorldSimulationEvent> {
    if (activePhysics() != null) {
        val player = players[characterId] ?: return emptyList()
        if (!player.isAlive(game.lifeVitalId)) return emptyList()
        if (player.isCasting || player.statusEffects.any { it.preventsActions || it.preventsMovement }) return emptyList()
        requestKinematicJump(characterId, dropThrough = targetY > 0)
        return emptyList()
    }
    val jumpDef = game.definition.jump?.takeIf { it.enabled } ?: return emptyList()
    val player = players[characterId] ?: return emptyList()
    if (!player.isAlive(game.lifeVitalId)) return emptyList()
    if (player.isCasting || player.statusEffects.any { it.preventsActions || it.preventsMovement }) return emptyList()
    val lastJump = lastJumpTickByPlayer[characterId]
    if (lastJump != null && currentTick - lastJump < jumpDef.cooldownTicks) return emptyList()

    val map = maps[player.position.mapId] ?: return emptyList()
    if (map.id in jumpDef.disabledMapIds) return emptyList()
    val targetCoord = TileCoord(targetX, targetY)
    if (!map.isInBounds(targetCoord)) return emptyList()
    val targetCell = map.getCell(targetX, targetY) ?: return emptyList()
    if (targetCell.isBlocked) return emptyList()

    val dx = targetX - player.position.tileX
    val dy = targetY - player.position.tileY
    val dist = maxOf(kotlin.math.abs(dx), kotlin.math.abs(dy))
    if (dist !in 1..jumpDef.maxRangeTiles) return emptyList()

    // A cost of 0 makes jumping free: no stamina vital is needed and none is touched.
    val curStamina = player.vitals[jumpDef.staminaVitalId]
    if (jumpDef.staminaCost > 0 && (curStamina == null || curStamina.cur < jumpDef.staminaCost)) {
        return listOf(
            WorldSimulationEvent.FloatingTextEmitted(
                mapId = map.id,
                tileX = player.position.tileX,
                tileY = player.position.tileY,
                text = "Low Stamina",
                category = "MISS_DODGE",
                colorHex = "#EAB308",
                targetCharacterId = characterId
            )
        )
    }

    val dir = when {
        kotlin.math.abs(dx) >= kotlin.math.abs(dy) -> if (dx > 0) Direction.RIGHT else Direction.LEFT
        else -> if (dy > 0) Direction.DOWN else Direction.UP
    }
    val spentVitals = if (jumpDef.staminaCost > 0 && curStamina != null) {
        player.vitals + (jumpDef.staminaVitalId to curStamina.copy(cur = (curStamina.cur - jumpDef.staminaCost).coerceAtLeast(0)))
    } else player.vitals
    val updated = player.copy(
        vitals = spentVitals,
        position = WorldPosition.fromTile(
            mapId = map.id,
            tileX = targetX,
            tileY = targetY,
            direction = dir,
            tileSize = map.tileSize
        )
    )
    lastJumpTickByPlayer[characterId] = currentTick
    players[characterId] = updated
    return listOf(
        WorldSimulationEvent.CharacterUpdated(updated),
        WorldSimulationEvent.PlayerMoved(updated, map.id, map.id)
    )
}

/** Sets the player's PvP targeting mode ([PkMode]) and emits a sync + system notice. */
internal fun WorldSimulation.setPkModeImpl(characterId: String, mode: PkMode): List<WorldSimulationEvent> {
    val cur = players[characterId] ?: return emptyList()
    if (cur.pkMode == mode) return emptyList()
    val updated = cur.copy(pkMode = mode)
    players[characterId] = updated
    return listOf(
        WorldSimulationEvent.CharacterUpdated(updated),
        WorldSimulationEvent.ChatEmitted(
            channel = "SYSTEM",
            mapId = updated.position.mapId,
            senderId = "server",
            senderName = "System",
            message = "PK Mode set to ${mode.label}.",
            targetCharacterId = characterId
        )
    )
}

/**
 * Returns true when [attacker] is allowed to damage [defender] under the active PK mode rules.
 * Games without `combat.pk` configured ignore [PkMode] so existing OPEN_PVP behavior is unchanged.
 */
internal fun WorldSimulation.canAttackPlayerImpl(attacker: CharacterState, defender: CharacterState): Boolean {
    if (attacker.id == defender.id) return false
    // In an arena fight the teams decide, whatever the PK mode.
    arbitratedMayFight(attacker, defender)?.let { return it }
    if (game.definition.combat.pk == null) return true
    return when (attacker.pkMode) {
        PkMode.PEACE -> false
        PkMode.TEAM -> attacker.partyId == null || attacker.partyId != defender.partyId
        PkMode.GUILD -> (attacker.partyId == null || attacker.partyId != defender.partyId) &&
            (attacker.guildId == null || attacker.guildId != defender.guildId)
        PkMode.PK -> true
    }
}

internal fun WorldSimulation.worldObjectImpl(id: String): com.morgana.domain.entity.WorldObject? = worldObjects.values.firstNotNullOfOrNull { it[id] }

/** The object on a tile, or null. */
internal fun WorldSimulation.worldObjectAtImpl(mapId: Int, tileX: Int, tileY: Int): com.morgana.domain.entity.WorldObject? =
    worldObjectTiles[mapId]?.get(tileKey(tileX, tileY))?.let { worldObjects[mapId]?.get(it) }

/** Every object of [kind] on a map, in the order they were placed. */
internal fun WorldSimulation.worldObjectsOfKindImpl(mapId: Int, kind: String): List<com.morgana.domain.entity.WorldObject> {
    val byId = worldObjects[mapId] ?: return emptyList()
    return worldObjectsByKind[mapId]?.get(kind)?.mapNotNull { byId[it] }.orEmpty()
}

/** Every object on a map. */
internal fun WorldSimulation.worldObjectsOnImpl(mapId: Int): Collection<com.morgana.domain.entity.WorldObject> = worldObjects[mapId]?.values.orEmpty()

/** True when a blocking object stands on the tile, so nobody can walk onto it. */
internal fun WorldSimulation.isTileBlockedByObjectImpl(mapId: Int, tileX: Int, tileY: Int): Boolean {
    val obj = worldObjectAt(mapId, tileX, tileY) ?: return false
    return game.definition.worldObjects?.kind(obj.kind)?.blocksMovement ?: true
}

/** All tiles occupied by [obj], falling back to its anchor tile when its kind is missing. */
internal fun WorldSimulation.objectFootprintImpl(obj: com.morgana.domain.entity.WorldObject): List<TileCoord> {
    val kind = game.definition.worldObjects?.kind(obj.kind)
    return kind?.footprintTiles(obj.tileX, obj.tileY) ?: listOf(TileCoord(obj.tileX, obj.tileY))
}

/** Adds or replaces [obj] in the world and marks its map to be saved. For the placing code and for loading; it makes no event. */
internal fun WorldSimulation.storeWorldObjectImpl(obj: com.morgana.domain.entity.WorldObject) {
    worldObjects[obj.mapId]?.get(obj.id)?.let { prev ->
        val tileIndex = worldObjectTiles[obj.mapId]
        if (tileIndex != null) {
            for (t in objectFootprintImpl(prev)) {
                val key = tileKey(t.x, t.y)
                if (tileIndex[key] == obj.id) tileIndex.remove(key)
            }
        }
    }
    worldObjects.getOrPut(obj.mapId) { linkedMapOf() }[obj.id] = obj
    val tileIndex = worldObjectTiles.getOrPut(obj.mapId) { linkedMapOf() }
    for (t in objectFootprintImpl(obj)) tileIndex[tileKey(t.x, t.y)] = obj.id
    worldObjectsByKind.getOrPut(obj.mapId) { linkedMapOf() }.getOrPut(obj.kind) { linkedSetOf() } += obj.id
    dirtyWorldObjectMaps += obj.mapId
    if (game.definition.worldObjects?.kind(obj.kind)?.blocksMovement != false) bumpMapNavVersion(obj.mapId)
}

internal fun WorldSimulation.eraseWorldObjectImpl(obj: com.morgana.domain.entity.WorldObject) {
    worldObjects[obj.mapId]?.remove(obj.id)
    val tileIndex = worldObjectTiles[obj.mapId]
    if (tileIndex != null) {
        for (t in objectFootprintImpl(obj)) {
            val key = tileKey(t.x, t.y)
            if (tileIndex[key] == obj.id) tileIndex.remove(key)
        }
    }
    worldObjectsByKind[obj.mapId]?.get(obj.kind)?.remove(obj.id)
    if (worldObjects[obj.mapId]?.isEmpty() == true) { worldObjects.remove(obj.mapId); worldObjectTiles.remove(obj.mapId); worldObjectsByKind.remove(obj.mapId) }
    dirtyWorldObjectMaps += obj.mapId
    if (game.definition.worldObjects?.kind(obj.kind)?.blocksMovement != false) bumpMapNavVersion(obj.mapId)
}

/** Puts saved objects back (at boot, and when a replay starts). They are not marked to be saved again, and make no event. */
internal fun WorldSimulation.loadWorldObjectsImpl(objects: Collection<com.morgana.domain.entity.WorldObject>) {
    for (obj in objects) {
        worldObjects.getOrPut(obj.mapId) { linkedMapOf() }[obj.id] = obj
        val tileIndex = worldObjectTiles.getOrPut(obj.mapId) { linkedMapOf() }
        for (t in objectFootprintImpl(obj)) tileIndex[tileKey(t.x, t.y)] = obj.id
        worldObjectsByKind.getOrPut(obj.mapId) { linkedMapOf() }.getOrPut(obj.kind) { linkedSetOf() } += obj.id
        // Ids are `obj-<n>` from the shared entity counter: keep it ahead of every loaded id so a new object never reuses one.
        obj.id.substringAfterLast('-').toLongOrNull()?.let { if (it >= entitySeq) entitySeq = it + 1 }
    }
}

/** Puts saved home records back at boot without marking them dirty. */
internal fun WorldSimulation.loadHomesImpl(loaded: Collection<com.morgana.domain.entity.OwnedHome>) {
    for (home in loaded) {
        homes[home.ownerId] = home
    }
}

internal fun WorldSimulation.tileKeyImpl(x: Int, y: Int): Long = (x.toLong() shl 32) or (y.toLong() and 0xFFFFFFFFL)

internal fun WorldSimulation.captureSnapshotImpl(): WorldSnapshot = WorldSnapshot(
    currentTick = currentTick,
    worldEpochTicks = worldEpochTicks,
    entitySeq = entitySeq,
    worldSwitches = LinkedHashMap(worldSwitches),
    worldVariables = LinkedHashMap(worldVariables),
    worldStringVariables = LinkedHashMap(worldStringVariables),
    mapWeatherOverrides = LinkedHashMap(mapWeatherOverrides),
    players = LinkedHashMap(players),
    worldObjects = worldObjects.values.flatMap { it.values.toList() },
    mapNpcs = LinkedHashMap(mapNpcs.mapValues { (_, list) -> ArrayList(list) }),
    mapGroundItems = LinkedHashMap(mapGroundItems.mapValues { (_, list) -> ArrayList(list) })
)

/** Restores a previously captured [WorldSnapshot], rebuilding derived world-object indices cleanly. */
internal fun WorldSimulation.restoreSnapshotImpl(snapshot: WorldSnapshot) {
    currentTick = snapshot.currentTick
    worldEpochTicks = snapshot.worldEpochTicks
    entitySeq = snapshot.entitySeq
    worldSwitches.clear(); worldSwitches.putAll(snapshot.worldSwitches)
    worldVariables.clear(); worldVariables.putAll(snapshot.worldVariables)
    worldStringVariables.clear(); worldStringVariables.putAll(snapshot.worldStringVariables)
    mapWeatherOverrides.clear(); mapWeatherOverrides.putAll(snapshot.mapWeatherOverrides)
    players.clear(); players.putAll(snapshot.players)
    worldObjects.clear(); worldObjectTiles.clear(); worldObjectsByKind.clear()
    loadWorldObjects(snapshot.worldObjects)
    npcPathCache.clear()
    flowFieldCache.clear()
    mapNpcs.clear(); snapshot.mapNpcs.forEach { (k, v) -> mapNpcs[k] = ArrayList(v) }
    mapGroundItems.clear(); snapshot.mapGroundItems.forEach { (k, v) -> mapGroundItems[k] = ArrayList(v) }
}

/** Equips a learned ultimate action skill (or `0` to clear) into the character's single ultimate slot. */
internal fun WorldSimulation.equipUltimateSkillImpl(characterId: String, skillId: Int): CharacterState? {
    val player = players[characterId] ?: return null
    if (skillId != 0 && skillId !in player.learnedUltimateSkillIds) return null
    val updated = player.copy(equippedUltimateSkillId = skillId)
    players[characterId] = updated
    return updated
}

internal fun WorldSimulation.setMapWeatherOverrideImpl(mapId: Int, weather: com.morgana.domain.map.WeatherType?) {
    if (weather == null || weather == com.morgana.domain.map.WeatherType.NONE) {
        if (weather == null) mapWeatherOverrides.remove(mapId) else mapWeatherOverrides[mapId] = weather
    } else {
        mapWeatherOverrides[mapId] = weather
    }
}

internal fun WorldSimulation.effectiveWeatherAtImpl(mapId: Int): Pair<com.morgana.domain.map.WeatherType, Float> {
    val override = mapWeatherOverrides[mapId]
    if (override != null) {
        return override to if (override == com.morgana.domain.map.WeatherType.NONE) 0f else 1f
    }
    val map = maps[mapId] ?: return com.morgana.domain.map.WeatherType.NONE to 0f
    val w = com.morgana.domain.game.WorldWeather.effective(map, game.definition.weather, effectiveWorldTick())
    return w.type to w.intensity
}

internal fun WorldSimulation.inPvpCombatImpl(characterId: String, withinTicks: Long): Boolean {
    val last = lastPvpCombatTick[characterId] ?: return false
    return currentTick - last <= withinTicks
}

internal fun WorldSimulation.moveAllowedNowImpl(characterId: String, mode: MovementMode): Boolean {
    val player = players[characterId] ?: return false
    val effective = if (modules.isEnabled(OptionalModule.SUB_TILE_MOVEMENT)) mode else MovementMode.GRID_LOCKED
    return !MovementRules.isTooSoon(player.lastMoveTick, currentTick, effective, game.definition.tickRateHz)
}

internal fun WorldSimulation.movePlayerDelegated(
    characterId: String,
    direction: Direction,
    mode: MovementMode = MovementMode.GRID_LOCKED,
    deltaPixelsX: Float = 0f,
    deltaPixelsY: Float = 0f
): List<WorldSimulationEvent> = movePlayerImpl(
    characterId, direction,
    // Free pixel movement is optional: when it is off every move is a grid step.
    if (modules.isEnabled(OptionalModule.SUB_TILE_MOVEMENT)) mode else MovementMode.GRID_LOCKED,
    deltaPixelsX, deltaPixelsY
)

internal fun WorldSimulation.handleActionImpl(
    characterId: String,
    actionId: String,
    params: Map<String, String> = emptyMap()
): List<WorldSimulationEvent> {
    val combatResult = combat.handleAction(this, characterId, actionId, params)
    if (combatResult.handled) return combatResult.events
    val scriptEffects = scripts.registry.executeAction(characterId, actionId, params, asScriptWorldView())
    if (scriptEffects != null) {
        val out = mutableListOf<WorldSimulationEvent>()
        for (effect in scriptEffects) {
            out.addAll(applyScriptEffect(effect))
        }
        return out
    }
    return emptyList()
}

internal fun WorldSimulation.scriptWindowActionImpl(characterId: String, hook: String, window: String, button: String, values: Map<String, String>): List<WorldSimulationEvent> {
    val view = asScriptWorldView()
    val snapshot = view.getPlayer(characterId) ?: return emptyList()
    val params = values + mapOf("window" to window, "button" to button)
    val effects = scripts.registry.executeEventCommand(hook, snapshot, 0, params, view) ?: return emptyList()
    return effects.flatMap { applyScriptEffect(it) }
}

internal fun WorldSimulation.advanceWallClockImpl(nowMillis: Long): List<WorldSimulationEvent> {
    if (nowMillis <= 0L) return emptyList()
    wallClockMillis = nowMillis
    val out = mutableListOf<WorldSimulationEvent>()
    notifyWallClock(nowMillis, out)
    return out
}

internal fun WorldSimulation.installIntoSeams(system: Any) {
    if (systems.any { it === system }) return
    systems += system
    if (system is EventCommandHandler) eventCommandHandlers += system
    if (system is RequirementGate) requirementGates += system
    if (system is TickParticipant) tickParticipants += system
    if (system is CombatArbiter) combatArbiters += system
    if (system is KillObserver) killObservers += system
    if (system is BossObserver) bossObservers += system
    if (system is ActionGate) actionGates += system
    if (system is ActivityInterrupter) activityInterrupters += system
    if (system is CombatObserver) combatObservers += system
    if (system is MonsterBehavior) monsterBehaviors += system
    if (system is WarpRouter) warpRouters += system
    if (system is ChatCommandHandler) chatCommandHandlers += system
    if (system is ItemUseHandler) itemUseHandlers += system
    if (system is WallClockListener) wallClockListeners += system
    if (system is ScheduleHandler) scheduleHandlers += system
    if (system is WorldObjectGate) worldObjectGates += system
    if (system is StanceForcer) stanceForcers += system
    if (system is WorldObjectDamageGate) worldObjectDamageGates += system
    if (system is WorldObjectInteraction) worldObjectInteractions += system
    if (system is WorldObjectObserver) worldObjectObservers += system
    if (system is WorldObjectTickHandler) worldObjectTickHandlers += system
    if (system is TileWorkGate) tileWorkGates += system
    if (system is GroundInteraction) groundInteractions += system
    if (system is TileEntryObserver) tileEntryObservers += system
    if (system is NpcInteraction) npcInteractions += system
}
