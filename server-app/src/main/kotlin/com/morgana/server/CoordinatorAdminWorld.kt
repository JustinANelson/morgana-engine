package com.morgana.server

import com.morgana.domain.sim.contentMaps
import com.morgana.server.admin.AdminMetricSample
import com.morgana.server.admin.AdminResult
import com.morgana.server.admin.AdminStatus
import com.morgana.server.moderation.SanctionKind
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.validation.ContentCollection
import com.morgana.domain.validation.ContentValidator
import com.morgana.domain.validation.toContentCatalog
import com.morgana.persistence.GameDefinitionLoader
import com.morgana.protocol.PROTOCOL_VERSION


internal fun MorganaWorldCoordinator.adminStatusImpl(): AdminStatus {
    val rt = Runtime.getRuntime()
    return AdminStatus(
        serverTick = simulation.effectiveWorldTick(),
        uptimeSeconds = (System.currentTimeMillis() - startedAtMillis) / 1000L,
        playersOnline = sessionByCharacterId.size,
        accounts = dataStore.accounts.documents.count(),
        characters = dataStore.characters.documents.count(),
        maps = simulation.contentMaps().size,
        tickAvgMs = tickAvgMicros / 1000.0,
        tickMaxMs = tickMaxMicros / 1000.0,
        heapUsedMb = (rt.totalMemory() - rt.freeMemory()) / (1024 * 1024),
        heapMaxMb = rt.maxMemory() / (1024 * 1024),
        protocolVersion = PROTOCOL_VERSION,
        disabledModules = simulation.modules.disabledKeys(),
        openReports = moderation.openReports().size,
        activeBans = moderation.activeList(SanctionKind.BAN).size,
        activeMutes = moderation.activeList(SanctionKind.MUTE).size
    )
}

internal fun MorganaWorldCoordinator.recordAdminErrorImpl(source: String, message: String) {
    if (recentAdminErrors.size >= 200) recentAdminErrors.removeFirst()
    recentAdminErrors.addLast(
        com.morgana.server.admin.AdminErrorEntry(
            atMillis = System.currentTimeMillis(),
            source = source,
            message = message.take(500)
        )
    )
}

internal fun MorganaWorldCoordinator.adminRecentErrorsImpl(limit: Int): List<com.morgana.server.admin.AdminErrorEntry> =
    recentAdminErrors.toList().takeLast(limit.coerceIn(1, 200))

internal fun MorganaWorldCoordinator.adminWorldStateImpl(): com.morgana.server.admin.AdminWorldState {
    val c = simulation.clockNow()
    val declared = simulation.game.definition.worldFlags?.flags.orEmpty()
    val flags = linkedMapOf<String, Boolean>()
    for (f in declared) {
        flags[f.id] = simulation.worldSwitches[f.id] == true
    }
    return com.morgana.server.admin.AdminWorldState(
        worldTick = simulation.effectiveWorldTick(),
        clockText = c?.clockText ?: "",
        day = c?.day ?: 0L,
        dayOfSeason = c?.dayOfSeason ?: 0,
        season = c?.seasonName ?: "",
        year = c?.year ?: 0L,
        timeOfDayPermille = c?.timeOfDayPermille ?: 0,
        phase = c?.phase?.name?.lowercase() ?: "",
        flags = flags,
        worldTextCount = simulation.worldStringVariables.size
    )
}

internal fun MorganaWorldCoordinator.adminSetWorldFlagImpl(id: String, value: Boolean, actor: String): AdminResult {
    if (id.isBlank()) return AdminResult(false, "Flag id is required.")
    if (simulation.game.definition.worldFlags?.flag(id) == null) {
        return AdminResult(false, "Unknown world flag '$id'.")
    }
    recorder?.markGap("admin world flag")
    val events = mutableListOf<com.morgana.domain.sim.WorldSimulationEvent>()
    val changed = simulation.setWorldFlag(id, value, events)
    if (events.isNotEmpty()) dispatchEvents(events)
    moderation.audit(actor, "world_flag", id, if (value) "on" else "off")
    return AdminResult(true, if (changed) "Set world flag '$id' to ${if (value) "ON" else "OFF"}." else "World flag '$id' was already ${if (value) "ON" else "OFF"}.")
}

internal fun MorganaWorldCoordinator.adminWorldTextImpl(prefix: String = ""): Map<String, String> {
    val out = linkedMapOf<String, String>()
    simulation.worldStringVariables.entries
        .filter { prefix.isBlank() || it.key.startsWith(prefix) }
        .sortedBy { it.key }
        .take(200)
        .forEach { out[it.key] = it.value }
    return out
}

internal fun MorganaWorldCoordinator.adminSetWorldTextImpl(key: String, value: String, actor: String): AdminResult {
    if (key.isBlank()) return AdminResult(false, "Key is required.")
    if (value.isEmpty()) {
        simulation.worldStringVariables.remove(key)
        moderation.audit(actor, "world_text", key, "deleted")
        return AdminResult(true, "Removed world_text '$key'.")
    }
    simulation.worldStringVariables[key] = value
    moderation.audit(actor, "world_text", key, "set (${value.length} chars)")
    return AdminResult(true, "Updated world_text '$key'.")
}

internal fun MorganaWorldCoordinator.adminAdvanceTicksImpl(ticks: Int, actor: String): AdminResult {
    if (ticks !in 1..5000) return AdminResult(false, "ticks must be between 1 and 5000.")
    recorder?.markGap("admin advance ticks")
    repeat(ticks) { stepServerTick() }
    moderation.audit(actor, "advance_ticks", "$ticks", "tick=${simulation.effectiveWorldTick()}")
    val c = simulation.clockNow()
    val clockSuffix = if (c != null) " (${c.clockText}, ${c.seasonName} Day ${c.dayOfSeason})" else ""
    return AdminResult(true, "Advanced $ticks tick(s) to tick ${simulation.effectiveWorldTick()}$clockSuffix.")
}

internal fun MorganaWorldCoordinator.adminListSnapshotsImpl(): List<com.morgana.server.admin.AdminSnapshotInfo> =
    simSnapshots.entries.map { (name, pair) ->
        com.morgana.server.admin.AdminSnapshotInfo(name, pair.first.worldEpochTicks + pair.first.currentTick, pair.second)
    }

internal fun MorganaWorldCoordinator.adminCreateSnapshotImpl(name: String, actor: String): AdminResult {
    if (name.isBlank() || name.length > 64 || !name.matches(Regex("[A-Za-z0-9._-]+"))) {
        return AdminResult(false, "Snapshot name must match [A-Za-z0-9._-]{1,64}.")
    }
    if (!simSnapshots.containsKey(name) && simSnapshots.size >= 16) {
        return AdminResult(false, "Snapshot limit reached (max 16). Overwrite an existing name.")
    }
    val snap = simulation.captureSnapshot()
    simSnapshots[name] = snap to System.currentTimeMillis()
    moderation.audit(actor, "sim_snapshot", name, "tick=${snap.worldEpochTicks + snap.currentTick}")
    return AdminResult(true, "Saved snapshot '$name' at tick ${snap.worldEpochTicks + snap.currentTick}.")
}

internal fun MorganaWorldCoordinator.adminRestoreSnapshotImpl(name: String, actor: String): AdminResult {
    val entry = simSnapshots[name] ?: return AdminResult(false, "Unknown snapshot '$name'.")
    recorder?.markGap("admin restore snapshot $name")
    simulation.restoreSnapshot(entry.first)
    moderation.audit(actor, "sim_restore", name, "tick=${simulation.effectiveWorldTick()}")
    return AdminResult(true, "Restored snapshot '$name' at tick ${simulation.effectiveWorldTick()}.")
}

internal fun MorganaWorldCoordinator.adminSetWeatherImpl(mapId: Int, weather: String, actor: String): AdminResult {
    if (!simulation.maps.containsKey(mapId)) return AdminResult(false, "Unknown mapId $mapId.")
    val normalized = weather.trim().uppercase()
    val parsed = when (normalized) {
        "", "AUTO", "CLEAR_OVERRIDE", "DEFAULT" -> null
        "CLEAR" -> com.morgana.domain.map.WeatherType.NONE
        else -> com.morgana.domain.map.WeatherType.entries.firstOrNull { it.name == normalized }
            ?: return AdminResult(false, "Unknown weather '$weather'. Use AUTO, NONE, RAIN, SNOW, FOG, or ASH.")
    }
    recorder?.markGap("admin weather override")
    simulation.setMapWeatherOverride(mapId, parsed)
    moderation.audit(actor, "set_weather", "map:$mapId", parsed?.name ?: "AUTO")
    return AdminResult(true, "Map $mapId weather set to ${parsed?.name ?: "AUTO"}.")
}

internal fun MorganaWorldCoordinator.adminSetClockImpl(day: Long?, season: String?, timeOfDayPermille: Int?, actor: String): AdminResult {
    val clock = simulation.clock ?: return AdminResult(false, "This game has no clock configured in game.json.")
    val def = clock.definition
    val cur = clock.at(simulation.effectiveWorldTick())
    val dayLen = def.dayLengthTicks.toLong()
    val perSeason = def.daysPerSeason.toLong()
    val seasons = def.seasons
    val targetSeasonIdx = if (season.isNullOrBlank()) cur.seasonIndex else {
        val idx = seasons.indexOfFirst { it.equals(season, ignoreCase = true) }
        if (idx < 0) return AdminResult(false, "Unknown season '$season'. Valid: ${seasons.joinToString(", ")}.")
        idx
    }
    val targetDay = when {
        day != null && day >= 0L -> day
        !season.isNullOrBlank() -> (cur.year * seasons.size.toLong() + targetSeasonIdx.toLong()) * perSeason + (cur.dayOfSeason - 1).toLong()
        else -> cur.day
    }
    val targetPermille = (timeOfDayPermille ?: cur.timeOfDayPermille).coerceIn(0, 999)
    val startOffset = def.startTimePermille.toLong() * dayLen / 1000L
    val targetAbsoluteTick = (targetDay * dayLen + targetPermille.toLong() * dayLen / 1000L - startOffset).coerceAtLeast(0L)
    recorder?.markGap("admin set clock")
    simulation.worldEpochTicks = (targetAbsoluteTick - simulation.currentTick).coerceAtLeast(0L)
    val updated = clock.at(simulation.effectiveWorldTick())
    moderation.audit(actor, "set_clock", updated.clockText, "${updated.seasonName} Day ${updated.dayOfSeason}")
    return AdminResult(true, "Clock set to ${updated.clockText} (${updated.seasonName} Day ${updated.dayOfSeason}, Year ${updated.year + 1}).")
}

internal fun MorganaWorldCoordinator.adminEvalLuaImpl(code: String, dryRun: Boolean, actor: String): com.morgana.server.admin.AdminLuaEvalResult {
    if (code.isBlank()) return com.morgana.server.admin.AdminLuaEvalResult(false, dryRun, error = "code is required.")
    if (code.length > 16_384) return com.morgana.server.admin.AdminLuaEvalResult(false, dryRun, error = "code exceeds 16 KB limit.")
    if (!dryRun && devTickets == null) {
        return com.morgana.server.admin.AdminLuaEvalResult(false, false, error = "Non-dry-run Lua eval requires --dev-login / --agent mode.")
    }
    val res = simulation.scripts.evalSnippet(code, simulation.asScriptWorldView())
    moderation.audit(actor, "lua_eval", if (dryRun) "dry-run" else "live", "ok=${res.ok} effects=${res.effects.size}")
    return com.morgana.server.admin.AdminLuaEvalResult(
        ok = res.ok,
        dryRun = dryRun,
        effects = res.effects,
        instructionsUsed = res.instructionsUsed,
        returnValue = res.returnValue,
        error = res.error
    )
}

internal fun MorganaWorldCoordinator.adminGameJsonGetImpl(): String? {
    val file = listOf(dataStore.gameDir, dataStore.rootDir)
        .map { GameDefinitionLoader.fileIn(it) }
        .firstOrNull { java.nio.file.Files.exists(it) }
    return if (file != null) java.nio.file.Files.readString(file)
    else GameDefinitionLoader.encode(simulation.game.definition)
}

internal fun MorganaWorldCoordinator.adminGameJsonPutImpl(json: String, actor: String): AdminResult {
    val targetDir = if (java.nio.file.Files.exists(GameDefinitionLoader.fileIn(dataStore.gameDir))) dataStore.gameDir else dataStore.gameDir
    val file = GameDefinitionLoader.fileIn(targetDir)
    val compiled = try {
        GameDefinitionLoader.compile(file, json)
    } catch (e: Exception) {
        return AdminResult(false, e.message ?: "Invalid game.json.")
    }
    java.nio.file.Files.createDirectories(targetDir)
    val tmp = file.resolveSibling("${GameDefinitionLoader.FILE_NAME}.tmp")
    java.nio.file.Files.writeString(tmp, GameDefinitionLoader.encode(compiled.definition))
    java.nio.file.Files.move(tmp, file, java.nio.file.StandardCopyOption.REPLACE_EXISTING)
    moderation.audit(actor, "game_json", compiled.definition.id, "saved")
    val liveSwapped = isLiveSwappableGameChange(simulation.game.definition, compiled.definition)
    if (liveSwapped) {
        recorder?.markGap("game rules hot-reloaded")
        simulation.hotSwapGameRules(compiled)
        gameJsonChanged = false
        publishReloadStatus()
        return AdminResult(true, "Saved and hot-reloaded game.json live (no restart needed).")
    }
    gameJsonChanged = compiled.definition != simulation.game.definition
    publishReloadStatus()
    return AdminResult(true, "Saved game.json (validated). Restart server for structural changes.")
}

internal fun MorganaWorldCoordinator.adminInspectPlayerImpl(name: String): com.morgana.server.admin.AdminPlayerDetail? {
    val player = simulation.players.values.firstOrNull {
        sessionByCharacterId.containsKey(it.id) && it.name.equals(name.trim(), ignoreCase = true)
    } ?: return null
    val accountName = dataStore.accounts.findById(player.accountId)?.username ?: player.accountId
    val bag = player.inventory.slots.mapIndexedNotNull { index, stack ->
        stack?.let { com.morgana.server.admin.AdminItemStack(slot = index + 1, itemId = it.itemId, amount = it.amount) }
    }
    val equipment = player.equipment.equipped.entries.associate { (slot, stack) -> slot.name to stack.itemId }
    val quests = player.quests.entries.associate { (qid, st) -> qid.toString() to st.status.name }
    return com.morgana.server.admin.AdminPlayerDetail(
        name = player.name,
        account = accountName,
        online = true,
        mapId = player.position.mapId,
        x = player.position.tileX,
        y = player.position.tileY,
        level = player.level,
        vitals = player.vitals.mapValues { it.value.cur },
        maxVitals = player.vitals.mapValues { it.value.max },
        bag = bag,
        equipment = equipment,
        quests = quests,
        variables = player.variables
    )
}

internal fun MorganaWorldCoordinator.adminInspectMapImpl(mapId: Int, summary: Boolean = false, ascii: Boolean = false): com.morgana.server.admin.AdminMapDetail? {
    val map = simulation.maps[mapId] ?: return null
    val players = simulation.players.values
        .filter { sessionByCharacterId.containsKey(it.id) && it.position.mapId == mapId }
        .sortedBy { it.name.lowercase() }
        .map { com.morgana.server.admin.AdminMapEntity(it.id, it.name, it.position.tileX, it.position.tileY) }
    val lifeId = simulation.game.lifeVitalId
    val npcs = simulation.mapNpcs[mapId].orEmpty().sortedBy { it.instanceId }.map { n ->
        val life = n.vitals[lifeId]
        val npcName = simulation.npcs[n.npcId]?.name ?: "NPC #${n.npcId}"
        com.morgana.server.admin.AdminMapNpc(
            instanceId = n.instanceId,
            npcId = n.npcId,
            name = npcName,
            x = n.tileX,
            y = n.tileY,
            hp = life?.cur ?: 0,
            maxHp = life?.max ?: 0
        )
    }
    val objects = simulation.worldObjectsOn(mapId).sortedBy { it.id }.map { o ->
        val maxHp = simulation.game.definition.worldObjects?.kinds?.firstOrNull { it.id == o.kind }?.maxHp ?: o.hp
        com.morgana.server.admin.AdminMapObject(
            id = o.id,
            kind = o.kind,
            x = o.tileX,
            y = o.tileY,
            hp = o.hp,
            maxHp = maxHp,
            data = o.data
        )
    }
    val drops = simulation.mapGroundItems[mapId].orEmpty().map { d ->
        com.morgana.server.admin.AdminMapDrop(
            id = d.instanceId,
            itemId = d.stack.itemId,
            amount = d.stack.amount,
            x = d.tileX,
            y = d.tileY
        )
    }
    val regions = map.regions.map { r ->
        com.morgana.server.admin.AdminMapRegion(r.id, r.name, r.x, r.y, r.width, r.height, r.tags)
    }
    return com.morgana.server.admin.AdminMapDetail(
        mapId = map.id,
        name = map.name,
        width = map.width,
        height = map.height,
        players = players,
        npcs = npcs,
        objects = objects,
        drops = drops,
        regions = regions,
        summary = if (!summary) null else {
            val catalog = simulation.toContentCatalog()
            // An instance copy holds its generated tiles, so summarise those rather than treating the floor as unknown.
            val live = if (mapId in catalog.maps) map else map.copy(generator = null)
            com.morgana.domain.map.MapSummarizer.summarize(live, catalog, com.morgana.domain.map.MapSummaryOptions(includeAscii = ascii))
        }
    )
}


/**
 * Previews ([dryRun]) or applies a map patch (roadmap M7) through the same rules as any content save: the patch is applied
 * to copies, the whole catalog is validated and the playability lint is run before and after. Nothing is saved when a step
 * fails, a changed map has a validation error, or the patch adds a playability error. An applied patch is saved, hot-swapped
 * to connected clients and kept (the last few) so [adminMapPatchUndo] can revert it.
 */
internal fun MorganaWorldCoordinator.adminMapPatchImpl(patchJson: String, dryRun: Boolean, actor: String): com.morgana.server.admin.AdminMapPatchResult {
    val patch = try {
        MAP_PATCH_JSON.decodeFromString(com.morgana.domain.map.MapPatch.serializer(), patchJson)
    } catch (e: Exception) {
        return com.morgana.server.admin.AdminMapPatchResult(false, false, dryRun, "Not a valid map patch: ${e.message?.take(200)}")
    }
    if (patch.ops.isEmpty()) return com.morgana.server.admin.AdminMapPatchResult(false, false, dryRun, "The patch has no steps.")
    if (patch.ops.size > MAX_MAP_PATCH_OPS) return com.morgana.server.admin.AdminMapPatchResult(false, false, dryRun, "At most $MAX_MAP_PATCH_OPS steps per patch.")
    return applyMapPatch(patch, dryRun, actor, recordUndo = true)
}

/** Reverts applied patch [undoId]; only the most recent patch can be undone, and not after its maps were edited again. */
internal fun MorganaWorldCoordinator.adminMapPatchUndoImpl(undoId: String, dryRun: Boolean, actor: String): com.morgana.server.admin.AdminMapPatchResult {
    val last = appliedMapPatches.lastOrNull()
        ?: return com.morgana.server.admin.AdminMapPatchResult(false, false, dryRun, "There is no map patch to undo.")
    if (last.id != undoId) return com.morgana.server.admin.AdminMapPatchResult(false, false, dryRun,
        "Only the most recent patch (${last.id}) can be undone; undo patches newest first.")
    val edited = last.revisions.filter { (id, rev) -> simulation.maps[id]?.revision != rev }.keys
    if (edited.isNotEmpty()) return com.morgana.server.admin.AdminMapPatchResult(false, false, dryRun,
        "Map(s) ${edited.joinToString()} changed after patch ${last.id}; undoing would lose those edits.")
    val result = applyMapPatch(last.undo, dryRun, actor, recordUndo = false)
    if (result.applied) appliedMapPatches.removeLast()
    return result.copy(undoId = if (result.applied) "" else last.id)
}

internal fun MorganaWorldCoordinator.applyMapPatch(patch: com.morgana.domain.map.MapPatch, dryRun: Boolean, actor: String, recordUndo: Boolean): com.morgana.server.admin.AdminMapPatchResult {
    val catalog = simulation.toContentCatalog()
    val result = com.morgana.domain.map.MapPatcher.apply(catalog.maps, patch)
    if (!result.ok) return com.morgana.server.admin.AdminMapPatchResult(false, false, dryRun, "Nothing changed: a step could not be applied.", problems = result.problems)
    if (result.changed.isEmpty()) return com.morgana.server.admin.AdminMapPatchResult(true, false, dryRun, "The patch changes nothing.")
    val after = catalog.copy(maps = catalog.maps + result.changed)
    val validation = ContentValidator.validate(after, simulation.game.definition).issues
        .filter { it.severity == com.morgana.domain.validation.IssueSeverity.ERROR && it.collection == ContentCollection.MAPS && it.id in result.changed.keys }
        .map { "map ${it.id} ${it.pointer} [${it.code}] ${it.message}" }
    val before = com.morgana.domain.validation.PlayabilityLint.lint(catalog).issues
    val lintAfter = com.morgana.domain.validation.PlayabilityLint.lint(after).issues
    fun key(i: com.morgana.domain.validation.PlayabilityIssue) = Triple(i.code, i.message, i.severity)
    val beforeKeys = before.map(::key).toSet(); val afterKeys = lintAfter.map(::key).toSet()
    val info = com.morgana.domain.validation.PlayabilitySeverity.INFO
    val added = lintAfter.filter { key(it) !in beforeKeys && it.severity != info }
    val resolved = before.filter { key(it) !in afterKeys && it.severity != info }
    val preview = result.bounds.associate { b ->
        val m = result.changed.getValue(b.mapId)
        val art = com.morgana.domain.map.MapSummarizer.summarize(m, after, com.morgana.domain.map.MapSummaryOptions(includeAscii = true, maxSites = 0, maxRoutes = 0)).ascii
        val x0 = (b.minX - 2).coerceAtLeast(0); val x1 = (b.maxX + 2).coerceAtMost(m.width - 1)
        val y0 = (b.minY - 2).coerceAtLeast(0); val y1 = (b.maxY + 2).coerceAtMost(m.height - 1)
        "map ${b.mapId} x $x0..$x1 y $y0..$y1" to (y0..y1).map { art[it].substring(x0, x1 + 1) }
    }
    val newErrors = added.count { it.severity == com.morgana.domain.validation.PlayabilitySeverity.ERROR }
    fun out(ok: Boolean, applied: Boolean, message: String, undoId: String = "") = com.morgana.server.admin.AdminMapPatchResult(
        ok, applied, dryRun, message, result.bounds, emptyList(), validation, added, resolved, preview, undoId)
    if (validation.isNotEmpty() || newErrors > 0) return out(false, false,
        "Nothing changed: the patch would leave ${validation.size} validation error(s) and $newErrors new playability error(s).")
    if (dryRun) return out(true, false, "Preview only: ${result.changed.size} map(s) would change. Send again with dryRun=false to apply.")
    recorder?.markGap("map patch")
    val events = mutableListOf<com.morgana.domain.sim.WorldSimulationEvent>()
    for ((id, m) in result.changed) {
        val bumped = m.copy(revision = maxOf(m.revision, (simulation.maps[id]?.revision ?: 0) + 1))
        simulation.registerMap(bumped)
        dataStore.world.maps.save(id, bumped)
        events += com.morgana.domain.sim.WorldSimulationEvent.MapHotSwapped(bumped)
    }
    dispatchEvents(events)
    val revisions = result.changed.keys.associateWith { simulation.maps.getValue(it).revision }
    var undoId = ""
    if (recordUndo) {
        undoId = "patch-${++mapPatchCounter}"
        appliedMapPatches.addLast(MorganaWorldCoordinator.AppliedMapPatch(undoId, result.undo, revisions))
        while (appliedMapPatches.size > MAX_MAP_PATCH_UNDO) appliedMapPatches.removeFirst()
    }
    moderation.audit(actor, if (recordUndo) "map_patch" else "map_patch_undo", result.changed.keys.joinToString(","), patch.description.take(200))
    return out(true, true, "Applied to ${result.changed.size} map(s).", undoId)
}

/** The playability lint (roadmap M5) over the live content, including unsaved F1 edits. */
internal fun MorganaWorldCoordinator.adminPlayabilityImpl(): com.morgana.domain.validation.PlayabilityReport =
    com.morgana.domain.validation.PlayabilityLint.lint(simulation.toContentCatalog())

internal fun MorganaWorldCoordinator.adminEventTraceImpl(eventId: Int?, player: String?, limit: Int): List<com.morgana.server.admin.AdminEventTraceEntry> {
    val max = limit.coerceIn(1, 128)
    return simulation.eventTraceBuffer
        .filter { (eventId == null || it.eventId == eventId) && (player.isNullOrBlank() || it.playerId == player) }
        .takeLast(max)
        .map {
            com.morgana.server.admin.AdminEventTraceEntry(
                tick = it.tick,
                eventId = it.eventId,
                eventName = it.eventName,
                playerId = it.playerId,
                trigger = it.trigger,
                pageChosen = it.pageChosen,
                conditionChecks = it.conditionChecks,
                commandsRun = it.commandsRun
            )
        }
}

internal fun MorganaWorldCoordinator.adminMetricsImpl(): List<AdminMetricSample> = metricSamples.toList()

internal fun MorganaWorldCoordinator.adminProfileImpl(): com.morgana.server.admin.AdminProfileReport {
    val sections = tickProfiler.snapshot().map {
        com.morgana.server.admin.AdminProfileSection(
            name = it.name,
            count = it.count,
            avgUs = it.avgUs,
            p95Us = it.p95Us,
            maxUs = it.maxUs,
            lastUs = it.lastUs
        )
    }
    val playersByMap = simulation.players.values
        .filter { sessionByCharacterId.containsKey(it.id) }
        .groupingBy { it.position.mapId }
        .eachCount()
    val maps = simulation.maps.values.sortedBy { it.id }.map { map ->
        com.morgana.server.admin.AdminMapPopulation(
            mapId = map.id,
            name = map.name,
            players = playersByMap[map.id] ?: 0,
            npcs = simulation.mapNpcs[map.id]?.size ?: 0,
            worldObjects = simulation.worldObjects[map.id]?.size ?: 0,
            groundItems = simulation.mapGroundItems[map.id]?.size ?: 0
        )
    }
    return com.morgana.server.admin.AdminProfileReport(
        tickCount = simulation.currentTick,
        sections = sections,
        maps = maps
    )
}
