package com.morgana.server

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.sim.MapInstances
import com.morgana.domain.replay.SimInput
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.protocol.ChatChannel
import com.morgana.protocol.FloatingTextCategory
import com.morgana.protocol.ProtocolCapabilities
import com.morgana.protocol.ServerPacket
import com.morgana.protocol.ServerUiWindowType

internal fun MorganaWorldCoordinator.supersededPlayerBroadcasts(events: List<WorldSimulationEvent>): Set<Int> {
    if (events.size < 2) return emptySet()
    val laterSeen = HashSet<Pair<String, Int>>()
    var skipped: MutableSet<Int>? = null
    for (i in events.indices.reversed()) {
        val key = when (val ev = events[i]) {
            is WorldSimulationEvent.CharacterUpdated -> ev.character.id to ev.character.position.mapId
            is WorldSimulationEvent.PlayerMoved -> ev.character.id to ev.currentMapId
            else -> continue
        }
        if (!laterSeen.add(key)) (skipped ?: HashSet<Int>().also { skipped = it }).add(i)
    }
    return skipped ?: emptySet()
}


/** Whether [viewer] is sent [otherId]'s updates under the visible-player cap (always true for themselves and without a cap). */
internal fun MorganaWorldCoordinator.capAllows(viewer: CharacterState, otherId: String): Boolean =
    viewer.id == otherId || visiblePlayers[viewer.id]?.contains(otherId) ?: true

/**
 * Re-picks who each viewer in a crowded area is sent, then tells them: a player who comes into the picked set arrives
 * whole ([ServerPacket.PlayerUpdated]), one who drops out is removed ([ServerPacket.PlayerLeftMap]) and is no longer drawn.
 * Each viewer is re-picked once every [VISIBLE_REFRESH_TICKS], spread over the ticks by a stable slot, so a crowded hub
 * costs a little every tick instead of a long tick once a second.
 */
internal fun MorganaWorldCoordinator.refreshVisiblePlayers() {
    val aoi = areaOfInterest ?: return
    if (aoi.maxVisiblePlayers <= 0) return
    val slot = simulation.currentTick % VISIBLE_REFRESH_TICKS
    val byMap = simulation.players.values.sortedBy { it.id }.groupBy { it.position.mapId }
    for ((mapId, onMap) in byMap) {
        if (onMap.size <= aoi.maxVisiblePlayers + 1 && visiblePlayers.isEmpty()) continue
        for (viewer in onMap) {
            if (Math.floorMod(viewer.id.hashCode(), VISIBLE_REFRESH_TICKS.toInt()).toLong() != slot) continue
            val session = sessionByCharacterId[viewer.id] ?: continue
            val vx = viewer.position.tileX
            val vy = viewer.position.tileY
            val inArea = onMap.filter { it.id != viewer.id && aoi.sees(vx, vy, it.position.tileX, it.position.tileY) }
            val before = visiblePlayers[viewer.id]
            val picked = aoi.pickVisible(vx, vy, inArea.map {
                AreaOfInterest.Candidate(it.id, it.position.tileX, it.position.tileY,
                    (viewer.partyId != null && it.partyId == viewer.partyId) || (viewer.guildId != null && it.guildId == viewer.guildId))
            }, sticky = before.orEmpty())
            if (picked == null) visiblePlayers.remove(viewer.id) else visiblePlayers[viewer.id] = picked
            if (before == picked) continue
            for (other in inArea) {
                val wasSent = before?.contains(other.id) ?: true
                val isSent = picked?.contains(other.id) ?: true
                when {
                    isSent && !wasSent -> session.send(ServerPacket.PlayerUpdated(toPublicSnapshot(other)))
                    wasSent && !isSent -> session.send(ServerPacket.PlayerLeftMap(other.id, mapId))
                }
            }
        }
    }
}




/** Remembers [compact] for [viewerId]; a later move of the same entity before the flush replaces it (only where it ended up matters). */
internal fun MorganaWorldCoordinator.queueMove(viewerId: String, compact: ServerPacket) {
    val key = when (compact) {
        is ServerPacket.NpcMoved -> "n:" + compact.instanceId
        is ServerPacket.PlayerMoved -> "p:" + compact.characterId
        else -> { sessionByCharacterId[viewerId]?.send(compact); return }
    }
    pendingMoves.getOrPut(viewerId) { LinkedHashMap() }[key] = compact
}

/**
 * Sends every viewer the latest place of what moved near them, one packet each, every [MOVE_BATCH_TICKS] ticks (10 times a second):
 * the clients smooth between positions, and it halves what a crowded fight costs in bandwidth.
 */
internal fun MorganaWorldCoordinator.flushMoves() {
    if (pendingMoves.isEmpty() || simulation.currentTick % MOVE_BATCH_TICKS != 0L) return
    for ((viewerId, moves) in pendingMoves) {
        val session = sessionByCharacterId[viewerId] ?: continue
        session.send(ServerPacket.EntityMoves(moves.values.filterIsInstance<ServerPacket.NpcMoved>(), moves.values.filterIsInstance<ServerPacket.PlayerMoved>()))
    }
    pendingMoves.clear()
}




/** Sends [character] directions to quest targets when their map, coarse position, or quest progress changed. */
internal fun MorganaWorldCoordinator.sendQuestGuides(character: CharacterState, force: Boolean = false) {
    val session = sessionByCharacterId[character.id] ?: return
    val active = character.quests.values.filter { it.status == com.morgana.domain.event.QuestStatus.IN_PROGRESS }
    val pos = character.position
    val bucketX = pos.tileX / 6
    val bucketY = pos.tileY / 6
    val key = listOf(pos.mapId, bucketX, bucketY, character.level, character.quests.entries.sortedBy { it.key }.map { it.key to (it.value.status to it.value.objectiveCounts) }).hashCode()
    if (!force && questGuideKeys[character.id] == key) return
    questGuideKeys[character.id] = key
    val fixed = simulation.maps.filterKeys { !com.morgana.domain.sim.MapInstances.isInstanceId(it) }
    val guides = com.morgana.domain.map.QuestGuides.compute(
        fixed,
        pos.mapId,
        pos.tileX,
        pos.tileY,
        active.associateBy { it.questId },
        simulation.quests,
        simulation.events,
        simulation.npcs,
        simulation.resources,
        simulation.recipes,
        simulation.shops
    ) { mid, type, targetId ->
        when (type) {
            com.morgana.domain.event.QuestObjectiveType.KILL_NPC,
            com.morgana.domain.event.QuestObjectiveType.TALK_TO_NPC ->
                simulation.mapNpcs[mid]
                    ?.filter { it.isAlive && it.npcId == targetId }
                    ?.map { it.tileX to it.tileY }
                    ?: emptyList()
            com.morgana.domain.event.QuestObjectiveType.HARVEST_RESOURCE ->
                simulation.mapResources[mid]
                    ?.entries
                    ?.filter { !it.value.depleted && it.value.resourceId == targetId }
                    ?.map { it.key.x to it.key.y }
                    ?: emptyList()
            else -> emptyList()
        }
    }
    val npcMarkers = com.morgana.domain.map.QuestGuides.computeNpcMarkers(
        character = character,
        maps = fixed,
        npcs = simulation.npcs,
        events = simulation.events,
        quests = simulation.quests,
        currentTick = simulation.currentTick
    )
    session.send(ServerPacket.QuestGuides(guides, npcMarkers))
}

internal fun MorganaWorldCoordinator.dispatchEvents(events: List<WorldSimulationEvent>) {
    val superseded = supersededPlayerBroadcasts(events)
    for ((index, ev) in events.withIndex()) {
        when (ev) {
            is WorldSimulationEvent.CharacterUpdated -> {
                sessionByCharacterId[ev.character.id]?.send(characterSync(ev.character))
                if (ev.character.id in spectating && ev.character.isAlive(simulation.game.lifeVitalId) && !ev.character.isGhost) {
                    spectating.remove(ev.character.id)
                    sessionByCharacterId[ev.character.id]?.send(ServerPacket.SpectateTarget(null))
                }
                sendQuestGuides(ev.character)
                if (index !in superseded) broadcastPlayerUpdate(ev.character)
                syncViewerArea(ev.character)
                syncConditionalNpcsForViewer(ev.character)
                tips.onCharacterUpdated(ev.character.id)
            }
            is WorldSimulationEvent.PlayerMoved -> {
                val changedMap = ev.previousMapId != ev.currentMapId
                if (changedMap) {
                    broadcastToMap(ev.previousMapId, ServerPacket.PlayerLeftMap(ev.character.id, ev.previousMapId))
                    lastEntityTile.remove("p:${ev.character.id}")
                    lastPlayerSent.remove(ev.character.id)
                    sessionByCharacterId[ev.character.id]?.let { sendFullMapSnapshotTo(it, ev.currentMapId) }
                    viewerAreas[ev.character.id] = Triple(ev.currentMapId, ev.character.position.tileX, ev.character.position.tileY)
                    visiblePlayers.remove(ev.character.id)
                }
                sendQuestGuides(ev.character, force = changedMap)
                if (index !in superseded) broadcastPlayerUpdate(ev.character)
                syncViewerArea(ev.character)
                syncLosEntitiesForViewer(ev.character)
            }
            // For the server and systems only: players hear a schedule through the chat announcement it also emitted.
            is WorldSimulationEvent.ScheduleTriggered -> Unit
            is WorldSimulationEvent.MapRuntimeReset -> {
                simulation.players.values.filter { it.position.mapId == ev.mapId }
                    .forEach { p -> sessionByCharacterId[p.id]?.let { sendFullMapSnapshotTo(it, ev.mapId) } }
            }
            is WorldSimulationEvent.TilesChanged -> broadcastTileChanges(ev.mapId, ev.changes)
            is WorldSimulationEvent.WorldObjectsChanged -> broadcastWorldObjects(ev.mapId, ServerPacket.WorldObjectsUpdated(ev.mapId, ev.upserted, ev.removedIds))
            is WorldSimulationEvent.BossTelegraph -> {
                broadcastNear(ev.mapId, ev.centerX, ev.centerY, ServerPacket.BossTelegraph(ev.mapId, ev.centerX, ev.centerY, ev.radius, ev.windUpTicks, ev.label))
            }
            is WorldSimulationEvent.NpcUpdated -> {
                broadcastNpcUpdate(ev.npc)
            }
            is WorldSimulationEvent.GroundItemsChanged -> {
                broadcastToMap(ev.mapId, ServerPacket.GroundItemsUpdated(ev.mapId, ev.items))
            }
            is WorldSimulationEvent.OrbsChanged -> {
                broadcastToMap(ev.mapId, ServerPacket.HealthOrbsUpdated(ev.mapId, ev.orbs))
            }
            is WorldSimulationEvent.ProjectilesChanged -> {
                val prev = lastProjectilesSent[ev.mapId]
                if (prev == null) {
                    lastProjectilesSent[ev.mapId] = ev.projectiles
                    broadcastToMap(ev.mapId, ServerPacket.ProjectilesUpdated(ev.mapId, ev.projectiles))
                } else {
                    val prevById = prev.associateBy { it.projectileId }
                    val nowIds = ev.projectiles.mapTo(HashSet()) { it.projectileId }
                    val removed = prev.filter { it.projectileId !in nowIds }.map { it.projectileId }
                    val upserted = ev.projectiles.filter { b -> prevById[b.projectileId].let { a -> a == null || (a != b && !freeFlightAdvanced(a, b)) } }
                    if (removed.isNotEmpty() || upserted.isNotEmpty()) {
                        lastProjectilesSent[ev.mapId] = ev.projectiles
                        broadcastToMap(ev.mapId, ServerPacket.ProjectilesDelta(ev.mapId, upserted, removed))
                    }
                }
            }
            is WorldSimulationEvent.ResourceNodeChanged -> {
                broadcastNear(ev.resource.mapId, ev.resource.tileX, ev.resource.tileY, ServerPacket.ResourceNodeUpdated(ev.resource))
            }
            is WorldSimulationEvent.FloatingTextEmitted -> {
                val cat = runCatching { FloatingTextCategory.valueOf(ev.category) }.getOrDefault(FloatingTextCategory.DAMAGE)
                val pkt = ServerPacket.FloatingText(ev.mapId, ev.tileX, ev.tileY, ev.text, cat, ev.colorHex)
                val targetId = ev.targetCharacterId
                if (!targetId.isNullOrEmpty()) {
                    sessionByCharacterId[targetId]?.send(pkt)
                } else {
                    broadcastNear(ev.mapId, ev.tileX, ev.tileY, pkt)
                    crossBorderSend(ev.mapId, ev.tileX, ev.tileY, pkt)
                }
            }
            is WorldSimulationEvent.MomentumChanged -> {
                sessionByCharacterId[ev.characterId]?.send(ServerPacket.Momentum(ev.momentum, ev.empoweredTicks))
            }
            is WorldSimulationEvent.SkillEffect -> {
                val fx = ServerPacket.SkillEffect(ev.mapId, ev.effect, ev.fromX, ev.fromY, ev.toX, ev.toY, ev.radius, ev.delayTicks, ev.spanTicks, ev.sourceId)
                broadcastNear(ev.mapId, ev.tileX, ev.tileY, fx)
                crossBorderSend(ev.mapId, ev.tileX, ev.tileY, fx)
            }
            is WorldSimulationEvent.AnimationTriggered -> {
                broadcastNear(
                    ev.mapId, ev.tileX, ev.tileY,
                    ServerPacket.TriggerAnimation(ev.mapId, ev.tileX, ev.tileY, ev.animationId, ev.soundId, ev.casterEntityId, ev.spellId)
                )
            }
            is WorldSimulationEvent.SoundPlayed -> {
                val pkt = ServerPacket.PlaySound(ev.soundId)
                if (ev.characterId.isNotEmpty()) {
                    sessionByCharacterId[ev.characterId]?.send(pkt)
                } else if (ev.mapId > 0) {
                    broadcastToMap(ev.mapId, pkt)
                }
            }
            is WorldSimulationEvent.MusicChanged -> {
                val pkt = ServerPacket.PlayMusic(ev.trackId, ev.fadeMs, ev.restoreDefault)
                if (ev.characterId.isNotEmpty()) {
                    sessionByCharacterId[ev.characterId]?.send(pkt)
                } else if (ev.mapId > 0) {
                    broadcastToMap(ev.mapId, pkt)
                }
            }
            is WorldSimulationEvent.AmbientChanged -> {
                val pkt = ServerPacket.PlayAmbient(ev.trackId, ev.fadeMs, ev.restoreDefault)
                if (ev.characterId.isNotEmpty()) {
                    sessionByCharacterId[ev.characterId]?.send(pkt)
                } else if (ev.mapId > 0) {
                    broadcastToMap(ev.mapId, pkt)
                }
            }
            is WorldSimulationEvent.PictureShown -> {
                sessionByCharacterId[ev.characterId]?.send(
                    ServerPacket.ShowPicture(ev.pictureId, ev.title, ev.durationTicks)
                )
            }
            is WorldSimulationEvent.ScriptWindowOpened -> openScriptWindow(ev.characterId, ev.window)
            is WorldSimulationEvent.ScriptWindowClosed -> {
                val id = SCRIPT_WINDOW_PREFIX + ev.name
                if (closePluginWindow(ev.characterId, id)) scriptWindowHooks[ev.characterId]?.remove(id)
            }
            is WorldSimulationEvent.ChatEmitted -> {
                val ch = runCatching { ChatChannel.valueOf(ev.channel) }.getOrDefault(ChatChannel.SYSTEM)
                val pkt = ServerPacket.ChatBroadcast(
                    channel = ch,
                    senderEntityId = ev.senderId,
                    senderName = ev.senderName,
                    message = ev.message,
                    showOverheadBubble = ev.showOverheadBubble,
                    colorHex = ev.colorHex,
                    notice = ev.notice?.let { n -> runCatching { com.morgana.protocol.NoticeKind.valueOf(n) }.getOrNull() }
                )
                if (ev.targetCharacterId != null) {
                    sessionByCharacterId[ev.targetCharacterId]?.send(pkt)
                } else if (ev.mapId <= 0) {
                    broadcastToAll(pkt)
                } else {
                    broadcastToMap(ev.mapId, pkt)
                    // Map chat is heard just across a border too (in a seamless world), by those near the speaker.
                    if (ch == ChatChannel.MAP) simulation.players[ev.senderId]?.takeIf { it.position.mapId == ev.mapId }?.let { speaker ->
                        crossBorderSend(ev.mapId, speaker.position.tileX, speaker.position.tileY, pkt)
                    }
                }
            }
            is WorldSimulationEvent.GuildBankChanged -> simulation.guilds[ev.guildId]?.let { guild ->
                // Save the guild, then show the new vault to every online member.
                dataStore.social.guilds.save(guild.id, guild)
                for (id in guild.memberRanks.keys) sessionByCharacterId[id]?.send(ServerPacket.GuildUpdated(guild))
            }
            is WorldSimulationEvent.OpenUiRequested -> {
                val winType = runCatching { ServerUiWindowType.valueOf(ev.windowType) }.getOrDefault(ServerUiWindowType.DIALOGUE)
                sessionByCharacterId[ev.characterId]?.send(
                    ServerPacket.OpenUiWindow(
                        windowType = winType,
                        shopId = ev.shopId,
                        stationType = ev.stationType,
                        eventId = ev.eventId,
                        speakerName = ev.speakerName,
                        dialogueText = ev.dialogueText,
                        choiceLabels = ev.choiceLabels
                    )
                )
                // A line with no answers pauses the event until the client says it was closed. A client that cannot say so
                // (an older one, a script, or nobody connected) gets the rest of the event at once, as before.
                if (winType == ServerUiWindowType.DIALOGUE && ev.choiceLabels.isEmpty() &&
                    simulation.pendingDialogues[ev.characterId]?.eventId == ev.eventId
                ) {
                    val sessionId = sessionByCharacterId[ev.characterId]?.sessionId
                    val waits = sessionId != null && clientCapabilitiesBySession[sessionId]?.contains(ProtocolCapabilities.DIALOGUE_FLOW) == true
                    if (!waits) dispatchEvents(runInput(SimInput.SelectDialogueChoice(ev.characterId, ev.eventId, -1)))
                }
            }
            is WorldSimulationEvent.TextInputRequested -> {
                val session = sessionByCharacterId[ev.characterId]
                val waits = session != null && clientCapabilitiesBySession[session.sessionId]?.contains(ProtocolCapabilities.DIALOGUE_FLOW) == true
                if (waits) {
                    session.send(
                        ServerPacket.TextInputPrompt(
                            eventId = ev.eventId,
                            prompt = ev.prompt,
                            isNumeric = ev.isNumeric,
                            defaultValue = ev.defaultValue,
                            maxLength = ev.maxLength
                        )
                    )
                } else {
                    dispatchEvents(runInput(SimInput.SubmitTextInput(ev.characterId, ev.eventId, ev.defaultValue)))
                }
            }
            is WorldSimulationEvent.ShopBuybackChanged ->
                sessionByCharacterId[ev.characterId]?.send(ServerPacket.ShopBuyback(ev.shopId, ev.entries))
            is WorldSimulationEvent.TradeUpdated -> {
                ev.participantIds.forEach { pid ->
                    sessionByCharacterId[pid]?.send(ServerPacket.TradeUpdated(ev.session))
                }
            }
            is WorldSimulationEvent.StallViewed -> sessionByCharacterId[ev.viewerId]?.send(ServerPacket.StallViewed(ev.view))
            is WorldSimulationEvent.PartyUpdated -> {
                ev.memberIds.forEach { pid ->
                    sessionByCharacterId[pid]?.send(ServerPacket.PartyUpdated(ev.party))
                }
            }
            is WorldSimulationEvent.GuildWarResult -> {
                ev.guilds.forEach { saveGuild(it); pushGuild(it) }
            }
            is WorldSimulationEvent.GuildUpdated -> {
                ev.memberIds.forEach { pid ->
                    sessionByCharacterId[pid]?.send(ServerPacket.GuildUpdated(ev.guild))
                }
            }
            is WorldSimulationEvent.PlayerModerated -> {
                sessionByCharacterId[ev.targetCharacterId]?.close(ev.reason)
            }
            is WorldSimulationEvent.MapHotSwapped -> {
                broadcastToAll(ServerPacket.MapDefinitionUpdated(ev.map))
                // Every connection just received this revision, so later snapshots need not resend it.
                mapRevisionsSent.values.forEach { it[ev.map.id] = ev.map.revision }
                // Also send fresh snapshots to players on the edited map
                simulation.players.values
                    .filter { it.position.mapId == ev.map.id }
                    .forEach { p -> sessionByCharacterId[p.id]?.let { sendFullMapSnapshotTo(it, ev.map.id) } }
            }
            is WorldSimulationEvent.ScriptMailRequested -> postScriptMail(ev)
            is WorldSimulationEvent.CustomHookRequested -> {
                simulation.players[ev.characterId]?.let { hookRegistry.dispatchCustomHook(it, ev.hookId, ev.payload, simulation) }
            }
            is WorldSimulationEvent.ItemUsed -> {
                simulation.players[ev.characterId]?.let { hookRegistry.dispatchItemUsed(it, ev.itemId, simulation) }
            }
            is WorldSimulationEvent.SpellCast -> {
                simulation.players[ev.characterId]?.let { hookRegistry.dispatchSpellCast(it, ev.spellId, simulation) }
            }
            is WorldSimulationEvent.SpellCooldownStarted -> {
                sessionByCharacterId[ev.characterId]?.send(ServerPacket.SpellCooldown(ev.spellId, ev.durationTicks))
            }
            is WorldSimulationEvent.ActionSkillCooldownStarted -> {
                sessionByCharacterId[ev.characterId]?.send(ServerPacket.ActionSkillCooldown(ev.skillId, ev.durationTicks))
            }
            is WorldSimulationEvent.OfflineTrainingCompleted -> {
                sessionByCharacterId[ev.characterId]?.send(TrainingPacketHandlers.toPacket(ev))
            }
            is WorldSimulationEvent.SpellCastStarted -> {
                // Casting state is already broadcast via CharacterUpdated
            }
            is WorldSimulationEvent.SpellCastInterrupted -> {
                // Interrupted state is already broadcast via CharacterUpdated
            }
            is WorldSimulationEvent.NpcKilled -> {
                hookRegistry.dispatchNpcKilled(ev.npcInstanceId, ev.npcId, ev.mapId, ev.killerCharacterId?.let { simulation.players[it] }, simulation)
            }
            is WorldSimulationEvent.PlayerDied -> {
                simulation.players[ev.characterId]?.let { hookRegistry.dispatchPlayerDeath(it, simulation) }
                tips.onDeath(ev.characterId)
            }
            is WorldSimulationEvent.ContentCatalogHotSwapped -> {
                broadcastToAll(ServerPacket.ContentCatalogUpdated(buildCatalogDto(), ev.summary))
            }
            is WorldSimulationEvent.InstanceClosed -> {
                // Nobody is inside a closed instance, so there is nothing to tell clients.
            }
            is WorldSimulationEvent.CharacterPermadeath -> {
                val fallenChar = simulation.players.remove(ev.characterId)
                val session = sessionByCharacterId.remove(ev.characterId)
                if (session != null) {
                    session.characterId = null
                }
                if (ev.mode == com.morgana.domain.game.PermadeathMode.DELETE) {
                    persistenceWriter.invalidateCharacter(ev.characterId)
                    dataStore.inTransaction {
                        dataStore.characters.delete(ev.characterId)
                        dataStore.social.exploration.deleteById(ev.characterId)
                        val accId = fallenChar?.accountId
                        if (accId != null) {
                            dataStore.accounts.findById(accId)?.let { acc ->
                                dataStore.accounts.save(acc.copy(characterIds = acc.characterIds - ev.characterId))
                            }
                        }
                    }
                } else if (fallenChar != null) {
                    persistenceWriter.saveCharacterNow(fallenChar)
                }
                if (session != null) {
                    val reason = if (ev.mode == com.morgana.domain.game.PermadeathMode.DELETE) {
                        "${ev.characterName} has fallen permanently and been erased."
                    } else {
                        "${ev.characterName} has fallen permanently and entered the Hall of the Fallen."
                    }
                    session.send(ServerPacket.SessionEnded(reason, resumable = false))
                }
            }
            is WorldSimulationEvent.SpectateChanged -> {
                val target = ev.targetId
                if (target == null) spectating.remove(ev.viewerId) else spectating[ev.viewerId] = target
                sessionByCharacterId[ev.viewerId]?.send(ServerPacket.SpectateTarget(ev.targetId))
            }
            is WorldSimulationEvent.ScreenEffectTriggered -> {
                sessionByCharacterId[ev.characterId]?.send(
                    ServerPacket.ScreenEffect(
                        kind = ev.kind,
                        colorHex = ev.colorHex,
                        alpha = ev.alpha,
                        durationTicks = ev.durationTicks,
                        intensity = ev.intensity,
                        hold = ev.hold
                    )
                )
            }
            is WorldSimulationEvent.CameraCommandIssued -> {
                sessionByCharacterId[ev.characterId]?.send(
                    ServerPacket.CameraCommand(
                        mode = ev.mode,
                        tileX = ev.tileX,
                        tileY = ev.tileY,
                        targetEntityId = ev.targetEntityId,
                        zoom = ev.zoom,
                        durationTicks = ev.durationTicks,
                        rail = ev.rail
                    )
                )
            }
            is WorldSimulationEvent.TurnStateChanged -> {
                val st = ev.state
                broadcastToMap(
                    ev.mapId,
                    ServerPacket.TurnStateUpdate(
                        mapId = ev.mapId,
                        active = st != null,
                        round = st?.round ?: 1,
                        phase = st?.phase.orEmpty(),
                        activeParticipantId = st?.activeParticipantId.orEmpty(),
                        ticksRemaining = st?.ticksRemaining ?: 0
                    )
                )
            }
            is WorldSimulationEvent.TileHighlightsChanged -> {
                sessionByCharacterId[ev.characterId]?.send(
                    ServerPacket.TileHighlights(ev.mapId, ev.group, ev.tiles)
                )
            }
            is WorldSimulationEvent.SwarmSnapshotChanged -> {
                val dto = ev.entities.map {
                    ServerPacket.SwarmEntityDto(
                        id = it.id, kind = it.kind, spriteId = it.spriteId,
                        x = it.x, y = it.y, hp = it.hp, maxHp = it.maxHp, radiusTiles = it.radiusTiles
                    )
                }
                broadcastToMap(ev.mapId, ServerPacket.SwarmSnapshotPacket(ev.mapId, dto))
            }
            is WorldSimulationEvent.RunEnded -> {
                // Summary notice was emitted via ChatEmitted; future leaderboard persistence hooks in here.
            }
        }
    }
}

/** Sends each player near a border the entities just across it, but only when they changed. */
