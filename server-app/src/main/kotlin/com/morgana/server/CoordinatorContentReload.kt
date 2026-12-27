package com.morgana.server

import com.morgana.domain.access.PermissionFlag
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.sim.settlePlayersOn
import com.morgana.domain.sim.unloadContentMap
import com.morgana.persistence.ServerConfig
import com.morgana.server.assets.GameAssets
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.validation.ContentCatalog
import com.morgana.domain.validation.ContentValidator
import com.morgana.domain.validation.toContentCatalog
import com.morgana.persistence.ContentLoader
import com.morgana.persistence.GameDefinitionLoader
import com.morgana.protocol.ProtocolCapabilities
import com.morgana.protocol.ServerPacket

internal fun MorganaWorldCoordinator.handleSaveGame(session: ClientSession, charId: String, game: com.morgana.domain.game.GameDefinition) {
    val admin = simulation.players[charId] ?: return
    if (!admin.accessLevel.hasPermission(PermissionFlag.SERVER_MAINTENANCE)) {
        sendSystemMessage(session, "Save rejected for game rules: changing the game's rules needs server maintenance rights.")
        return
    }
    val issues = GameDefinitionLoader.issues(game)
    if (issues.isNotEmpty()) {
        sendSystemMessage(session, "Save rejected for game rules: " + issues.take(3).joinToString("; ") + if (issues.size > 3) " (+${issues.size - 3} more)" else "")
        return
    }
    val report = ContentValidator.validate(simulation.toContentCatalog(), game)
    if (!report.isValid) {
        val shown = report.errors.take(3).joinToString("; ") { "${it.collection.directoryName} #${it.id}: ${it.message}" }
        sendSystemMessage(session, "Save rejected for game rules: existing content would break (${report.errors.size} problem(s)): $shown")
        return
    }
    val dir = listOf(dataStore.gameDir, dataStore.rootDir).firstOrNull { java.nio.file.Files.exists(GameDefinitionLoader.fileIn(it)) } ?: dataStore.gameDir
    java.nio.file.Files.createDirectories(dir)
    val file = GameDefinitionLoader.fileIn(dir)
    val tmp = file.resolveSibling("${GameDefinitionLoader.FILE_NAME}.tmp")
    java.nio.file.Files.writeString(tmp, GameDefinitionLoader.encode(game))
    java.nio.file.Files.move(tmp, file, java.nio.file.StandardCopyOption.REPLACE_EXISTING)
    if (isLiveSwappableGameChange(simulation.game.definition, game)) {
        val compiled = GameDefinitionLoader.compile(file, GameDefinitionLoader.encode(game))
        recorder?.markGap("game rules hot-reloaded")
        simulation.hotSwapGameRules(compiled)
        gameJsonChanged = false
        publishReloadStatus()
        sendSystemMessage(session, "Game rules saved to ${GameDefinitionLoader.FILE_NAME} and applied live.")
    } else {
        recorder?.markGap("game rules saved")
        gameJsonChanged = game != simulation.game.definition
        publishReloadStatus()
        sendSystemMessage(session, "Game rules saved to ${GameDefinitionLoader.FILE_NAME}. They take effect after the server restarts.")
    }
}

/**
 * Switches the optional systems from the F1 Systems panel: [disabled] are the built-in `configKey`s to turn off and every
 * other built-in system is turned on (plugin modules are left as `server.json` has them). The choice is saved to
 * `server.json` and used by the running simulation at once; clients see it in their HUD after their next sign-in.
 */
internal fun MorganaWorldCoordinator.handleSetModules(session: ClientSession, charId: String, disabled: List<String>) {
    val admin = simulation.players[charId] ?: return
    if (!admin.accessLevel.hasPermission(PermissionFlag.SERVER_MAINTENANCE)) {
        sendSystemMessage(session, "Save rejected for systems: switching systems on or off needs server maintenance rights.")
        return
    }
    val unknown = disabled.filter { OptionalModule.fromConfigKey(it) == null }
    if (unknown.isNotEmpty()) {
        sendSystemMessage(session, "Save rejected for systems: unknown system(s) ${unknown.joinToString()}.")
        return
    }
    val current = ServerConfig.load(dataStore.rootDir)
    val builtIn = OptionalModule.entries.associate { it.configKey to (it.configKey !in disabled) }
    val updated = current.copy(modules = current.modules.filterKeys { OptionalModule.fromConfigKey(it) == null } + builtIn)
    ServerConfig.save(dataStore.rootDir, updated)
    simulation.modules = updated.moduleFlags()
    recorder?.markGap("optional systems changed")
    sendSystemMessage(session, "Systems saved to ${ServerConfig.FILE_NAME}: " + (if (disabled.isEmpty()) "all on." else "off: ${disabled.sorted().joinToString()}."))
}

// ---- reload status (what an author of generated content reads) ------------------------------------------------------------


internal fun MorganaWorldCoordinator.publishReloadStatus(result: ContentReloadResult? = null, rejected: List<com.morgana.domain.validation.RejectedDocument>? = null) {
    if (result != null) { lastContentResult = result; lastRejected = rejected.orEmpty() }
    val shown = lastContentResult
    ReloadStatusFile.write(
        dataStore.gameDir,
        ReloadStatus(
            atMillis = System.currentTimeMillis(), applied = shown?.applied ?: true, summary = shown?.summary ?: "No content reload yet.",
            changed = shown?.changed.orEmpty(), rejected = lastRejected, warnings = shown?.report?.warnings.orEmpty(),
            assetsUpdated = lastAssetsUpdated, assetErrors = lastAssetErrors, restartRequired = gameJsonChanged
        )
    )
}

/**
 * Rescans `<game>/assets/` after files were added, changed or removed on disk, and sends every new or changed file to the players
 * who are connected (the same `GameArtUpdated` packet an `F1` art import uses), so generated art shows up without a relog. Files that
 * fail the art rules are left out and reported in the status file. Returns the manifest paths that were sent.
 */
internal fun MorganaWorldCoordinator.refreshAssetsImpl(): List<String> {
    recorder?.markGap("game art refreshed")
    val fresh = GameAssets.scan(dataStore.gameDir, simulation.game.definition.id, sprites = simulation.game.definition.sprites, tileArtSize = simulation.game.definition.tileArtSize)
    val before = gameAssets.manifest.assets
    val changed = fresh.manifest.assets.values.filter { before[it.path]?.sha256 != it.sha256 }.sortedBy { it.path }
    gameAssets = fresh
    val sent = mutableListOf<String>()
    for (entry in changed) {
        val file = fresh.fileFor(entry.path) ?: continue
        val bytes = try { java.nio.file.Files.readAllBytes(file) } catch (_: Exception) { continue }
        val encoded = com.morgana.protocol.Base64Codec.encode(bytes)
        for (target in sessionByCharacterId.values) {
            val artV2 = clientCapabilitiesBySession[target.sessionId]?.contains(ProtocolCapabilities.ART_V2) == true
            if (artV2 || entry.kind == com.morgana.protocol.realms.AssetKind.TILESET || entry.kind == com.morgana.protocol.realms.AssetKind.SPRITE) {
                target.send(ServerPacket.GameArtUpdated(entry = entry, manifest = fresh.manifestFor(artV2), pngBase64 = encoded))
            }
        }
        sent += entry.path
    }
    lastAssetsUpdated = sent
    lastAssetErrors = fresh.errors
    publishReloadStatus()
    return sent
}

/**
 * Returns true if the only differences between [current] and [updated] are runtime-safe sections
 * (`tuning`, `farming`, `worldObjects`, `hud`, `ui`) that can hot-swap without a restart.
 */
internal fun MorganaWorldCoordinator.isLiveSwappableGameChange(
    current: com.morgana.domain.game.GameDefinition,
    updated: com.morgana.domain.game.GameDefinition
): Boolean = updated.copy(
    tuning = current.tuning,
    farming = current.farming,
    worldObjects = current.worldObjects,
    hud = current.hud,
    ui = current.ui
) == current

/**
 * Called when `game.json` changed on disk. Runtime-safe sections (`tuning`, `farming`, `worldObjects`, `hud`, `ui`,
 * `name`, `description`) are hot-swapped into the running simulation immediately; structural changes set
 * `restartRequired = true` in `.reload-status.json`. Returns true when a restart is required.
 */
internal fun MorganaWorldCoordinator.noteGameFileChangedImpl(): Boolean {
    val onDisk = try { GameDefinitionLoader.loadFor(dataStore.gameDir, dataStore.rootDir) } catch (_: Exception) { return false }
    if (onDisk.definition == simulation.game.definition) {
        gameJsonChanged = false
        publishReloadStatus()
        return false
    }
    if (isLiveSwappableGameChange(simulation.game.definition, onDisk.definition)) {
        recorder?.markGap("game rules hot-reloaded")
        simulation.hotSwapGameRules(onDisk)
        gameJsonChanged = false
        publishReloadStatus()
        return false
    }
    gameJsonChanged = true
    publishReloadStatus()
    return true
}

internal fun MorganaWorldCoordinator.handleReloadCommand(session: ClientSession, charId: String) {
    val admin = simulation.players[charId] ?: return
    if (!admin.accessLevel.hasPermission(PermissionFlag.SERVER_MAINTENANCE)) return
    val result = reloadContent()
    sendSystemMessage(session, result.summary)
    result.report.errors.take(5).forEach { sendSystemMessage(session, it.toString()) }
}

/**
 * Re-reads every content file under `<data>/world`, validates the complete set, and, only if it is
 * error-free, hot-swaps changed definitions into the live simulation and broadcasts them.
 * This is the same pipeline used by the `F1` editor, so hand/script/agent edits behave identically.
 * A map deleted from disk is unloaded and its players sent to the start; a changed map keeps its monsters and resource nodes
 * where their spawn slots did not change, and players on tiles that became blocked are moved to the nearest open tile.
 */
internal fun MorganaWorldCoordinator.reloadContentImpl(): ContentReloadResult {
    recorder?.markGap("content hot reload")
    // Reload what the store actually serves (a game's data/ folder or the legacy world/), judged by this game's own rules.
    val loaded = ContentLoader.load(dataStore.contentDir)
    // Every file that is fine is applied; one that is not keeps its live version (or, if new, is left out) and is reported.
    val liveCatalog = com.morgana.domain.validation.ContentCatalog(
        maps = simulation.maps, classes = simulation.classes, items = simulation.items, npcs = simulation.npcs, spells = simulation.spells,
        shops = simulation.shops, resources = simulation.resources, recipes = simulation.recipes, quests = simulation.quests,
        events = simulation.events, commonEvents = simulation.commonEvents, animations = simulation.animations,
        actionSkills = simulation.actionSkills, weaponSets = simulation.weaponSets, tilesets = simulation.tilesets
    )
    val salvage = com.morgana.domain.validation.ContentSalvage.salvage(loaded.catalog, loaded.fileIssues, liveCatalog, simulation.game.definition)
    val report = salvage.report
    if (!salvage.applicable) {
        val result = ContentReloadResult(false, emptyList(), report, "Reload rejected: ${report.errors.size} error(s) that could not be set aside; live world unchanged.")
        publishReloadStatus(result, salvage.rejected)
        return result
    }
    val changed = mutableListOf<String>()
    fun <T> sync(label: String, live: MutableMap<Int, T>, incoming: Map<Int, T>) {
        val keys = live.keys + incoming.keys
        for (id in keys.sorted()) {
            val new = incoming[id]
            if (new == null) { live.remove(id); changed += "$label#$id removed" }
            else if (live[id] != new) { live[id] = new; changed += "$label#$id" }
        }
    }
    val c = salvage.catalog
    sync("class", simulation.classes, c.classes)
    sync("item", simulation.items, c.items)
    sync("npc", simulation.npcs, c.npcs)
    sync("spell", simulation.spells, c.spells)
    sync("shop", simulation.shops, c.shops)
    sync("resource", simulation.resources, c.resources)
    sync("recipe", simulation.recipes, c.recipes)
    sync("quest", simulation.quests, c.quests)
    sync("event", simulation.events, c.events)
    sync("commonEvent", simulation.commonEvents, c.commonEvents)
    sync("animation", simulation.animations, c.animations)
    sync("actionSkill", simulation.actionSkills, c.actionSkills)
    sync("weaponSet", simulation.weaponSets, c.weaponSets)
    sync("tileset", simulation.tilesets, c.tilesets)

    simulation.scripts.reset()
    loadScripts()

    val events = mutableListOf<WorldSimulationEvent>()
    if (changed.isNotEmpty()) events += WorldSimulationEvent.ContentCatalogHotSwapped("Content reloaded: ${changed.size} definition(s) changed.")
    for (map in c.maps.values.sortedBy { it.id }) {
        // Compared with the map as loaded, so tiles a script changed at runtime survive a reload that left the map file alone.
        val live = simulation.authoredMap(map.id)
        if (live != null && live.copy(revision = 0) == map.copy(revision = 0)) continue
        val bumped = map.copy(revision = maxOf(map.revision, (live?.revision ?: 0) + 1))
        simulation.registerMap(bumped)
        changed += "map#${map.id}"
        events += WorldSimulationEvent.MapHotSwapped(bumped)
        // Someone standing where a wall now is gets moved to the nearest open tile.
        events += simulation.settlePlayersOn(map.id)
    }
    // A map whose file was deleted is unloaded, with its players sent to the start. An empty maps folder is never taken to mean
    // "delete everything" (a missing or mid-copy directory looks the same).
    if (c.maps.isNotEmpty()) {
        for (id in simulation.maps.keys.filter { it !in c.maps }.sorted()) {
            if (simulation.unloadContentMap(id, events)) changed += "map#$id removed"
        }
    }
    dispatchEvents(events)
    val warnings = if (report.warnings.isNotEmpty()) " (${report.warnings.size} warning(s))" else ""
    val left = if (salvage.rejected.isNotEmpty()) "; ${salvage.rejected.size} file(s) kept as they were because of errors" else ""
    val result = ContentReloadResult(true, changed, report, "Content reloaded: ${changed.size} change(s)$warnings$left.")
    publishReloadStatus(result, salvage.rejected)
    return result
}
