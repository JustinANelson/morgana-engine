package com.morgana.server

import com.morgana.domain.sim.contentMaps
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.item.EquipmentLoadout
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import com.morgana.protocol.MapSummary
import com.morgana.protocol.MapRef
import com.morgana.protocol.ProtocolCapabilities
import com.morgana.protocol.PublicPlayerSnapshot
import com.morgana.protocol.ServerPacket
import com.morgana.protocol.WorldContentCatalogDto

internal fun MorganaWorldCoordinator.sendSeamViews() {
    if (!simulation.modules.isEnabled(OptionalModule.SOFT_SEAMS)) return
    for ((charId, session) in sessionByCharacterId) {
        val caps = clientCapabilitiesBySession[session.sessionId]
        if (caps != null && ProtocolCapabilities.SOFT_SEAMS !in caps) continue
        val player = simulation.players[charId] ?: continue
        val views = seamViews.compute(player)
        if (seamViews.changed(charId, views)) session.send(ServerPacket.SeamView(views))
    }
}

/** The client could not rebuild its maps from cache: forget what was sent and send the current map in full. */
internal fun MorganaWorldCoordinator.resyncMaps(session: ClientSession) {
    mapRevisionsSent.remove(session.sessionId)
    val charId = session.characterId ?: return
    val mapId = simulation.players[charId]?.position?.mapId ?: return
    sendFullMapSnapshotTo(session, mapId)
}

internal fun MorganaWorldCoordinator.sendFullMapSnapshotTo(session: ClientSession, mapId: Int) {
    val map = simulation.maps[mapId] ?: return
    val neighborMaps = mutableMapOf<Int, MapDefinition>()
    val neighborOffsets = mutableMapOf<Int, com.morgana.domain.map.TileOffset>()
    if (simulation.layout.isPlaced(mapId)) {
        // A seamless world: every placed map near this one, wherever it touches (edges, corners, different sizes).
        val margin = simulation.game.definition.worldLayout?.neighborMarginTiles ?: com.morgana.domain.map.WorldLayoutDefinition.DEFAULT_MARGIN
        for ((other, offset) in simulation.layout.around(mapId, margin)) {
            neighborMaps[other.id] = other
            neighborOffsets[other.id] = offset
        }
    } else {
        listOf(
            map.neighbors.northMapId,
            map.neighbors.southMapId,
            map.neighbors.eastMapId,
            map.neighbors.westMapId
        ).filter { it > 0 }.forEach { nId ->
            simulation.maps[nId]?.let { neighborMaps[nId] = it }
        }
    }

    val viewerChar = session.characterId?.let { simulation.players[it] }
    val playersOnMap = simulation.players.values
        .filter { it.position.mapId == mapId && (it.id == viewerChar?.id || viewerSeesTile(viewerChar, mapId, it.position.tileX, it.position.tileY)) }
        .map { toPublicSnapshot(it) }
    val npcsOnMap = simulation.mapNpcs[mapId]?.filterNot { isHiddenForViewer(viewerChar, it) }.orEmpty()
    if (viewerChar != null) {
        val revealed = revealedConditionalNpcs.getOrPut(viewerChar.id) { HashSet() }
        revealed.clear()
        for (npc in npcsOnMap) {
            val vis = simulation.npcs[npc.npcId]?.visibleVariable.orEmpty()
            if (vis.isNotEmpty()) revealed.add(npc.instanceId)
        }
        if (simulation.game.definition.exploration?.hideEntitiesOutsideLos == true) {
            val visSet = losVisibleEntities.getOrPut(viewerChar.id) { HashSet() }
            visSet.clear()
            for (p in playersOnMap) if (p.characterId != viewerChar.id) visSet.add("p:${p.characterId}")
            for (n in npcsOnMap) visSet.add("n:${n.instanceId}")
        }
    }
    val groundOnMap = simulation.mapGroundItems[mapId]?.toList().orEmpty()
    val projOnMap = simulation.mapProjectiles[mapId]?.toList().orEmpty()
    val resOnMap = simulation.mapResources[mapId]?.values?.toList().orEmpty()
    val objectsOnMap = simulation.worldObjectsOn(mapId).sortedBy { it.id }

    // With the map cache, maps this connection already holds at the current revision are left out and only referenced.
    val caps = clientCapabilitiesBySession[session.sessionId]
    val cached = caps != null && ProtocolCapabilities.MAP_CACHE in caps
    val sent = if (cached) mapRevisionsSent.getOrPut(session.sessionId) { mutableMapOf() } else null
    fun needed(m: MapDefinition): Boolean = sent == null || sent[m.id] != m.revision
    val mapRefs = if (cached) listOf(MapRef(map.id, map.revision)) + neighborMaps.values.map { MapRef(it.id, it.revision) } else emptyList()
    val activeToSend = map.takeIf { needed(it) }
    val neighborsToSend = neighborMaps.filterValues { needed(it) }
    if (sent != null) {
        activeToSend?.let { sent[it.id] = it.revision }
        neighborsToSend.values.forEach { sent[it.id] = it.revision }
    }

    session.send(
        ServerPacket.MapStateSnapshot(
            activeMap = activeToSend,
            neighborMaps = neighborsToSend,
            mapRefs = mapRefs,
            neighborOffsets = neighborOffsets,
            players = playersOnMap,
            npcs = npcsOnMap,
            groundItems = groundOnMap,
            projectiles = projOnMap,
            resources = resOnMap,
            worldObjects = if (clientCapabilitiesBySession[session.sessionId]?.contains(ProtocolCapabilities.WORLD_OBJECTS) == true) objectsOnMap else emptyList(),
            serverTick = simulation.effectiveWorldTick()
        )
    )
    // Send active turn state for the map if a turn sequence is running.
    simulation.turnStates[mapId]?.let { st ->
        session.send(
            ServerPacket.TurnStateUpdate(
                mapId = mapId,
                active = true,
                round = st.round,
                phase = st.phase,
                activeParticipantId = st.activeParticipantId,
                ticksRemaining = st.ticksRemaining
            )
        )
    }
    simulation.mapSwarms[mapId]?.takeIf { it.isNotEmpty() }?.let { swarm ->
        session.send(
            ServerPacket.SwarmSnapshotPacket(
                mapId = mapId,
                entities = swarm.map {
                    ServerPacket.SwarmEntityDto(
                        id = it.id, kind = it.kind, spriteId = it.spriteId,
                        x = it.x, y = it.y, hp = it.hp, maxHp = it.maxHp, radiusTiles = it.radiusTiles
                    )
                }
            )
        )
    }
    // The client starts from nothing on a new snapshot, so resend the view across the borders straight away.
    if (simulation.modules.isEnabled(OptionalModule.SOFT_SEAMS)) {
        val caps = clientCapabilitiesBySession[session.sessionId]
        if (caps == null || ProtocolCapabilities.SOFT_SEAMS in caps) {
            session.characterId?.let { charId ->
                seamViews.forget(charId)
                simulation.players[charId]?.let { player ->
                    val views = seamViews.compute(player)
                    if (seamViews.changed(charId, views)) session.send(ServerPacket.SeamView(views))
                }
            }
        }
    }
}

internal fun MorganaWorldCoordinator.toPublicSnapshot(player: CharacterState): PublicPlayerSnapshot {
    val guildTag = player.guildId?.let { simulation.guilds[it]?.tag }.orEmpty()
    val bakedGear = simulation.game.definition.sprites?.hasBakedGear(player.spriteId) == true
    return PublicPlayerSnapshot(
        characterId = player.id,
        name = player.name,
        level = player.level,
        spriteId = player.spriteId,
        accessRank = player.accessLevel.rank,
        nameplateColorHex = player.accessLevel.nameplateColorHex,
        guildTag = guildTag,
        isRoguePk = player.isRoguePk,
        isGhost = player.isGhost,
        isAfkTraining = player.trainingState.afkActive,
        stallTitle = simulation.stalls[player.id]?.takeIf { it.open }?.title.orEmpty(),
        pkPoints = player.pkPoints,
        vitals = player.vitals,
        position = player.position,
        paperdollSpriteIds = if (bakedGear) emptyList() else player.equipment.paperdollLayers(simulation.items),
        paperdollLayers = if (simulation.game.definition.sprites?.paperdollingV2 == true) {
            com.morgana.domain.item.PaperdollComposer.resolveCharacterLayers(
                baseLayers = player.paperdollBaseLayers,
                // A sprite whose art already shows its gear (sprites.bakedGear) gets no equipment layers drawn over it.
                equipment = if (bakedGear) com.morgana.domain.item.EquipmentLoadout() else player.equipment,
                itemCatalog = simulation.items,
                direction = player.position.direction,
                classId = player.classId,
                topRarityId = simulation.game.definition.loot?.topRarityId
            )
        } else emptyList(),
        castingSpellId = player.castingSpellId,
        castFinishTick = player.castFinishTick,
        castTotalTicks = player.castTotalTicks,
        castRemainingTicks = if (player.isCasting) (player.castFinishTick - simulation.currentTick).toInt().coerceAtLeast(0) else 0
    )
}

internal fun MorganaWorldCoordinator.buildCatalogDtoImpl(): WorldContentCatalogDto = WorldContentCatalogDto(
    classes = simulation.classes.values.toList(),
    items = simulation.items.values.toList(),
    npcs = simulation.npcs.values.toList(),
    spells = simulation.spells.values.toList(),
    shops = simulation.shops.values.toList(),
    resources = simulation.resources.values.toList(),
    recipes = simulation.recipes.values.toList(),
    quests = simulation.quests.values.toList(),
    events = simulation.events.values.toList(),
    commonEvents = simulation.commonEvents.values.toList(),
    animations = simulation.animations.values.toList(),
    actionSkills = simulation.actionSkills.values.toList(),
    weaponSets = simulation.weaponSets.values.toList(),
    tilesets = simulation.tilesets.values.toList(),
    maps = simulation.contentMaps().values.sortedBy { it.id }.map { MapSummary(it.id, it.name, it.width, it.height, it.revision) }
)

/** Tells the players on [mapId] whose client draws world objects (the `world_objects` capability). */
/**
 * Runtime tile changes go to every connection (any of them may hold the map in its cache, and the map keeps its revision, so a
 * later snapshot would not resend it). A client without `tile_edits` on the map gets the whole map instead.
 */
internal fun MorganaWorldCoordinator.broadcastTileChanges(mapId: Int, changes: List<com.morgana.domain.map.TileChange>) {
    if (changes.isEmpty()) return
    val patch = ServerPacket.MapTilesChanged(mapId, changes)
    val frame = SharedFrame(patch)
    val whole = lazy(LazyThreadSafetyMode.NONE) { simulation.maps[mapId]?.let { ServerPacket.MapDefinitionUpdated(it) } }
    for ((charId, session) in sessionByCharacterId) {
        if (clientCapabilitiesBySession[session.sessionId]?.contains(ProtocolCapabilities.TILE_EDITS) == true) {
            session.sendFrame(frame)
        } else if (simulation.players[charId]?.position?.mapId == mapId) {
            whole.value?.let { session.send(it) }
        }
    }
}

internal fun MorganaWorldCoordinator.broadcastWorldObjects(mapId: Int, packet: ServerPacket) {
    val frame = SharedFrame(packet)
    for (p in simulation.players.values) {
        if (p.position.mapId != mapId) continue
        val session = sessionByCharacterId[p.id] ?: continue
        if (clientCapabilitiesBySession[session.sessionId]?.contains(ProtocolCapabilities.WORLD_OBJECTS) == true) session.sendFrame(frame)
    }
}

internal fun MorganaWorldCoordinator.broadcastToMap(mapId: Int, packet: ServerPacket, exclude: ((CharacterState) -> Boolean)? = null) {
    // Encoded at most once, however many players are on the map (encoding per recipient was most of a busy tick).
    val frame = SharedFrame(packet)
    for (p in simulation.players.values) {
        if (p.position.mapId == mapId && exclude?.invoke(p) != true) {
            sessionByCharacterId[p.id]?.sendFrame(frame)
        }
    }
}

/**
 * Sends [packet] to the players on [mapId] who can see tile ([tileX], [tileY]) or ([alsoX], [alsoY]) (an entity that has
 * just moved is announced to the viewers of both its old and new places), plus [alwaysTo]. With area-of-interest buckets
 * off this is [broadcastToMap].
 */
internal fun MorganaWorldCoordinator.broadcastNear(
    mapId: Int, tileX: Int, tileY: Int, packet: ServerPacket,
    alsoX: Int = tileX, alsoY: Int = tileY, alwaysTo: String? = null,
    exclude: ((CharacterState) -> Boolean)? = null
) {
    val aoi = areaOfInterest ?: return broadcastToMap(mapId, packet, exclude)
    val frame = SharedFrame(packet)
    for (p in simulation.players.values) {
        if (p.position.mapId != mapId || exclude?.invoke(p) == true) continue
        val px = p.position.tileX
        val py = p.position.tileY
        if (p.id == alwaysTo || aoi.sees(px, py, tileX, tileY) || aoi.sees(px, py, alsoX, alsoY)) {
            sessionByCharacterId[p.id]?.sendFrame(frame)
        }
    }
}

internal fun MorganaWorldCoordinator.broadcastPlayerUpdate(character: CharacterState) {
    val snapshot = toPublicSnapshot(character)
    val pkt = ServerPacket.PlayerUpdated(snapshot)
    val x = character.position.tileX
    val y = character.position.tileY
    val before = lastEntityTile.put("p:${character.id}", x to y) ?: (x to y)
    val prev = lastPlayerSent[character.id]
    if (prev != null && prev.position.mapId == snapshot.position.mapId && lookOf(prev) == lookOf(snapshot)) {
        // Nothing others can see changed except perhaps where the player stands.
        if (prev.position == snapshot.position) return
        lastPlayerSent[character.id] = snapshot
        broadcastNearDelta(character.position.mapId, x, y, before.first, before.second, pkt, ServerPacket.PlayerMoved(character.id, snapshot.position), alwaysTo = character.id, exclude = viewerExcludeFor(character.id, character.position.mapId, x, y))
        val across = crossBorderViewers(character.position.mapId, x, y)
        if (across.isNotEmpty()) {
            val movedAcross = ServerPacket.PlayerMoved(character.id, snapshot.position, character.position.mapId)
            for (viewer in across) if (viewer != character.id) queueMove(viewer, movedAcross)
        }
    } else {
        lastPlayerSent[character.id] = snapshot
        broadcastNear(character.position.mapId, x, y, pkt, before.first, before.second, alwaysTo = character.id, exclude = viewerExcludeFor(character.id, character.position.mapId, x, y))
        for (viewer in crossBorderViewers(character.position.mapId, x, y)) if (viewer != character.id) sessionByCharacterId[viewer]?.send(pkt)
    }
}

internal fun MorganaWorldCoordinator.viewerExcludeFor(subjectId: String, mapId: Int, x: Int, y: Int): ((CharacterState) -> Boolean)? {
    val base = capExclude(subjectId)
    if (simulation.game.definition.exploration?.hideEntitiesOutsideLos != true) return base
    return { viewer ->
        (base?.invoke(viewer) == true) || (viewer.id != subjectId && !viewerSeesTile(viewer, mapId, x, y))
    }
}

internal fun MorganaWorldCoordinator.viewerSeesTile(viewer: CharacterState?, mapId: Int, tx: Int, ty: Int): Boolean {
    val exp = simulation.game.definition.exploration ?: return true
    if (!exp.hideEntitiesOutsideLos || viewer == null || viewer.position.mapId != mapId) return true
    val map = simulation.maps[mapId] ?: return true
    if (exp.safeZonesFullVision && map.moral == com.morgana.domain.map.MapMoral.SAFE_ZONE) return true
    val vx = viewer.position.tileX
    val vy = viewer.position.tileY
    val dx = tx - vx
    val dy = ty - vy
    val r = exp.visionRadiusTiles
    if (dx * dx + dy * dy > r * r) return false
    return com.morgana.domain.spatial.GridVisibility.hasLineOfSight(map.width, map.height, vx, vy, tx, ty) { ox, oy ->
        map.getCell(ox, oy)?.isBlocked == true || simulation.isTileBlockedByObject(mapId, ox, oy)
    }
}

internal fun MorganaWorldCoordinator.syncLosEntitiesForViewer(viewer: CharacterState) {
    if (simulation.game.definition.exploration?.hideEntitiesOutsideLos != true) return
    val session = sessionByCharacterId[viewer.id] ?: return
    val mapId = viewer.position.mapId
    val prev = losVisibleEntities.getOrPut(viewer.id) { HashSet() }
    val next = HashSet<String>()
    for (p in simulation.players.values) {
        if (p.id == viewer.id || p.position.mapId != mapId) continue
        if (!viewerSeesTile(viewer, mapId, p.position.tileX, p.position.tileY)) continue
        val key = "p:${p.id}"
        next.add(key)
        if (key !in prev) session.send(ServerPacket.PlayerUpdated(toPublicSnapshot(p)))
    }
    for (key in prev) {
        if (key.startsWith("p:") && key !in next) {
            session.send(ServerPacket.PlayerLeftMap(key.removePrefix("p:"), mapId))
        }
    }
    for (npc in simulation.mapNpcs[mapId].orEmpty()) {
        if (isHiddenForViewer(viewer, npc)) continue
        val key = "n:${npc.instanceId}"
        next.add(key)
        if (key !in prev) session.send(ServerPacket.NpcUpdated(npc))
    }
    prev.clear()
    prev.addAll(next)
}

/** Leaves out the viewers the visible-player cap hides [characterId] from; null (no filter) when there is no cap in force. */
internal fun MorganaWorldCoordinator.capExclude(characterId: String): ((CharacterState) -> Boolean)? =
    if (visiblePlayers.isEmpty()) null else { viewer -> !capAllows(viewer, characterId) }

/** A player's public snapshot without where they stand and without the bars other players never see (only life is shown over their head). */
internal fun MorganaWorldCoordinator.lookOf(s: PublicPlayerSnapshot): PublicPlayerSnapshot =
    s.copy(position = com.morgana.domain.spatial.WorldPosition(0, 0, 0), vitals = s.vitals.filterKeys { it == "hp" })

internal fun MorganaWorldCoordinator.isHiddenForViewer(viewer: CharacterState?, npc: com.morgana.domain.entity.MapNpcInstance): Boolean {
    if (isShadowedByCompanion(viewer, npc)) return true
    if (npc.ownerId == null) {
        val visVar = simulation.npcs[npc.npcId]?.visibleVariable.orEmpty()
        if (visVar.isNotEmpty() && (viewer?.variables?.get(visVar) ?: 0) <= 0) return true
        if (!viewerSeesTile(viewer, npc.mapId, npc.tileX, npc.tileY)) return true
    }
    return false
}

internal fun MorganaWorldCoordinator.syncConditionalNpcsForViewer(character: CharacterState) {
    val session = sessionByCharacterId[character.id] ?: return
    val mapId = character.position.mapId
    val revealed = revealedConditionalNpcs.getOrPut(character.id) { HashSet() }
    for (npc in simulation.mapNpcs[mapId].orEmpty()) {
        if (npc.ownerId != null) continue
        val visVar = simulation.npcs[npc.npcId]?.visibleVariable.orEmpty()
        if (visVar.isEmpty()) continue
        if (!isHiddenForViewer(character, npc) && revealed.add(npc.instanceId)) {
            session.send(ServerPacket.NpcUpdated(npc))
        }
    }
}

internal fun MorganaWorldCoordinator.isShadowedByCompanion(viewer: CharacterState?, npc: com.morgana.domain.entity.MapNpcInstance): Boolean {
    if (!simulation.modules.isEnabled(OptionalModule.COMPANIONS)) return false
    if (viewer == null || npc.ownerId != null || viewer.companionNpcIds.isEmpty()) return false
    val mapMoral = simulation.maps[npc.mapId]?.moral
    val npcName = simulation.npcs[npc.npcId]?.name
    return viewer.companionNpcIds.any { cid ->
        val def = simulation.npcs[cid] ?: return@any false
        val traits = def.companion
        if (traits != null && !traits.followInSafeZone && mapMoral == com.morgana.domain.map.MapMoral.SAFE_ZONE) return@any false
        val hidesId = traits?.hidesNpcId
        if (hidesId != null) hidesId == npc.npcId else (npcName != null && def.name == npcName)
    }
}

internal fun MorganaWorldCoordinator.syncShadowedResidentForCompanion(
    companion: com.morgana.domain.entity.MapNpcInstance,
    prev: com.morgana.domain.entity.MapNpcInstance?
) {
    val ownerId = companion.ownerId ?: return
    val owner = simulation.players[ownerId] ?: return
    if (owner.position.mapId != companion.mapId) return
    val wasActive = prev != null && prev.isAlive && prev.mapId == companion.mapId
    val isActive = companion.isAlive
    if (wasActive == isActive) return
    val session = sessionByCharacterId[ownerId] ?: return
    val compName = simulation.npcs[companion.npcId]?.name ?: return
    val lifeId = simulation.game.lifeVitalId
    for (worldNpc in simulation.mapNpcs[companion.mapId].orEmpty()) {
        if (worldNpc.ownerId != null) continue
        if (simulation.npcs[worldNpc.npcId]?.name != compName) continue
        val pkt = if (isActive) {
            ServerPacket.NpcUpdated(
                worldNpc.copy(
                    vitals = worldNpc.vitals + (lifeId to com.morgana.domain.stats.VitalState(0, worldNpc.vitals[lifeId]?.max ?: 1)),
                    respawnAtTick = 0L
                )
            )
        } else {
            ServerPacket.NpcUpdated(worldNpc)
        }
        session.send(pkt)
    }
}

internal fun MorganaWorldCoordinator.broadcastNpcUpdate(npc: com.morgana.domain.entity.MapNpcInstance) {
    val before = lastEntityTile.put("n:${npc.instanceId}", npc.tileX to npc.tileY) ?: (npc.tileX to npc.tileY)
    val prev = lastNpcSent[npc.instanceId]
    val full = ServerPacket.NpcUpdated(npc)
    val hideShadowed: ((CharacterState) -> Boolean)? = if (npc.ownerId == null) {
        { p -> isHiddenForViewer(p, npc) }
    } else {
        syncShadowedResidentForCompanion(npc, prev)
        null
    }
    val onlyMoved = prev != null && prev.mapId == npc.mapId && npcLook(prev) == npcLook(npc)
    if (onlyMoved) {
        if (prev!!.tileX == npc.tileX && prev.tileY == npc.tileY && prev.direction == npc.direction && prev.subPixel == npc.subPixel &&
            prev.pixelX == npc.pixelX && prev.pixelY == npc.pixelY && prev.wanderX == npc.wanderX && prev.wanderY == npc.wanderY &&
            prev.altitudePx == npc.altitudePx
        ) return // only cooldown clocks and threat changed: no client reads them
        lastNpcSent[npc.instanceId] = npc
        val moved = ServerPacket.NpcMoved(npc.instanceId, npc.tileX, npc.tileY, npc.direction, 0L, npc.subPixel, npc.pixelX, npc.pixelY, npc.wanderX, npc.wanderY, altitudePx = npc.altitudePx)
        broadcastNearDelta(npc.mapId, npc.tileX, npc.tileY, before.first, before.second, full, moved, exclude = hideShadowed)
        val across = crossBorderViewers(npc.mapId, npc.tileX, npc.tileY)
        if (across.isNotEmpty()) {
            val movedAcross = moved.copy(mapId = npc.mapId)
            for (viewer in across) {
                if (hideShadowed == null || simulation.players[viewer]?.let { !hideShadowed(it) } != false) {
                    queueMove(viewer, movedAcross)
                }
            }
        }
    } else {
        lastNpcSent[npc.instanceId] = npc
        broadcastNear(npc.mapId, npc.tileX, npc.tileY, full, before.first, before.second, exclude = hideShadowed)
        crossBorderSend(npc.mapId, npc.tileX, npc.tileY, full)
    }
}

/**
 * In a seamless world, the players on the maps around [mapId] who are within the seam view distance of its tile ([tileX], [tileY]):
 * they see a fight across the border, so what happens there (a monster's changes, damage text, skill effects) is sent to them too
 * (the packet keeps its own map id and the client places it by that map's offset). Only for clients that support soft seams.
 */
internal fun MorganaWorldCoordinator.crossBorderViewers(mapId: Int, tileX: Int, tileY: Int): List<String> {
    val layout = simulation.layout
    if (!layout.isPlaced(mapId) || !simulation.modules.isEnabled(OptionalModule.SOFT_SEAMS)) return emptyList()
    val view = simulation.game.definition.worldLayout?.seamViewTiles ?: com.morgana.domain.map.WorldLayoutDefinition.DEFAULT_SEAM_VIEW
    var out: ArrayList<String>? = null
    for (p in simulation.players.values) {
        if (p.position.mapId == mapId) continue
        val offset = layout.offsetBetween(mapId, p.position.mapId) ?: continue
        if (kotlin.math.abs(p.position.tileX + offset.x - tileX) > view || kotlin.math.abs(p.position.tileY + offset.y - tileY) > view) continue
        val session = sessionByCharacterId[p.id] ?: continue
        val caps = clientCapabilitiesBySession[session.sessionId]
        if (caps != null && ProtocolCapabilities.SOFT_SEAMS !in caps) continue
        (out ?: ArrayList<String>().also { out = it }).add(p.id)
    }
    return out ?: emptyList()
}

internal fun MorganaWorldCoordinator.crossBorderSend(mapId: Int, tileX: Int, tileY: Int, packet: ServerPacket) {
    for (viewer in crossBorderViewers(mapId, tileX, tileY)) sessionByCharacterId[viewer]?.send(packet)
}

/** A monster without where it stands and without the server-only clocks (attack and spell cooldowns, threat, wind-up) that no client reads. */
internal fun MorganaWorldCoordinator.npcLook(n: com.morgana.domain.entity.MapNpcInstance): com.morgana.domain.entity.MapNpcInstance = n.copy(
    tileX = 0, tileY = 0, direction = Direction.DOWN, lastMoveTick = 0L, subPixel = false, pixelX = 0f, pixelY = 0f, wanderX = -1, wanderY = -1,
    lastAttackTick = 0L, lastSpellCastTick = 0L, strikeReadyTick = 0L, threat = emptyMap(), abilityReadyTicks = emptyMap(),
    windUpUntil = 0L, windUpX = 0f, windUpY = 0f
)

/**
 * Like [broadcastNear] for an entity that only moved: a viewer who could already see both its old and new place has the entity and
 * gets the small [compact] packet; anyone else who can see it now gets the [full] one.
 */
internal fun MorganaWorldCoordinator.broadcastNearDelta(
    mapId: Int, tileX: Int, tileY: Int, alsoX: Int, alsoY: Int, full: ServerPacket, compact: ServerPacket,
    alwaysTo: String? = null, exclude: ((CharacterState) -> Boolean)? = null
) {
    val aoi = areaOfInterest
    val fullFrame = SharedFrame(full)
    for (p in simulation.players.values) {
        if (p.position.mapId != mapId || exclude?.invoke(p) == true) continue
        val session = sessionByCharacterId[p.id] ?: continue
        if (aoi == null) { queueMove(p.id, compact); continue }
        val seesNew = aoi.sees(p.position.tileX, p.position.tileY, tileX, tileY)
        val seesOld = aoi.sees(p.position.tileX, p.position.tileY, alsoX, alsoY)
        when {
            seesNew && seesOld -> queueMove(p.id, compact)
            seesNew || seesOld || p.id == alwaysTo -> session.sendFrame(fullFrame)
        }
    }
}

/** True when free-flight shot [b] is [a] a little further along its deterministic path (nothing else changed), so clients can fly it on themselves. */
internal fun MorganaWorldCoordinator.freeFlightAdvanced(a: com.morgana.domain.entity.MapProjectile, b: com.morgana.domain.entity.MapProjectile): Boolean {
    if (!b.free) return false
    if (b.homingTargetId.isNotEmpty() && (a.vx != b.vx || a.vy != b.vy)) return false
    return a.copy(
        px = b.px, py = b.py, vx = b.vx, vy = b.vy, ageTicks = b.ageTicks,
        remainingPixels = b.remainingPixels, currentTileX = b.currentTileX, currentTileY = b.currentTileY,
        remainingTiles = b.remainingTiles, nextStepTick = b.nextStepTick, hitEntityIds = b.hitEntityIds
    ) == b
}

/**
 * When a player's area of interest moves to new cells, tells them the current state of everything in the cells it now
 * covers, because changes there were not sent while they were out of range. Does nothing with the buckets off, when the
 * player has only just arrived on the map (the full snapshot covers that), or while they stay in the same cell.
 */
internal fun MorganaWorldCoordinator.syncViewerArea(character: CharacterState) {
    val aoi = areaOfInterest ?: return
    val session = sessionByCharacterId[character.id] ?: return
    val mapId = character.position.mapId
    val x = character.position.tileX
    val y = character.position.tileY
    val old = viewerAreas.put(character.id, Triple(mapId, x, y))
    if (old == null || old.first != mapId || !aoi.cellChanged(old.second, old.third, x, y)) return
    for (npc in simulation.mapNpcs[mapId].orEmpty()) {
        if (aoi.newlyCovered(old.second, old.third, x, y, npc.tileX, npc.tileY) && !isHiddenForViewer(character, npc)) {
            session.send(ServerPacket.NpcUpdated(npc))
        }
    }
    for (other in simulation.players.values) {
        if (other.id != character.id && other.position.mapId == mapId && capAllows(character, other.id) &&
            aoi.newlyCovered(old.second, old.third, x, y, other.position.tileX, other.position.tileY)
        ) session.send(ServerPacket.PlayerUpdated(toPublicSnapshot(other)))
    }
    for (res in simulation.mapResources[mapId].orEmpty().values) {
        if (aoi.newlyCovered(old.second, old.third, x, y, res.tileX, res.tileY)) session.send(ServerPacket.ResourceNodeUpdated(res))
    }
}

internal fun MorganaWorldCoordinator.broadcastToAll(packet: ServerPacket) {
    val frame = SharedFrame(packet)
    sessionsById.values.forEach { it.sendFrame(frame) }
}

/** How often (ticks) the visible-player cap re-picks who each viewer in a crowded area is sent: once a second. */
internal const val VISIBLE_REFRESH_TICKS = 20L

/** How long the generated game wiki is reused before it is rebuilt from the live content. */
internal const val WIKI_CACHE_MS = 10_000L
