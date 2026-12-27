package com.morgana.server

import com.morgana.domain.chat.RolePlayChatSettings
import com.morgana.persistence.InstancesConfig
import com.morgana.persistence.RolePlayConfig
import com.morgana.domain.entity.CharacterState
import com.morgana.server.admin.AdminMetricSample
import com.morgana.server.admin.AdminPlayer
import com.morgana.server.admin.AdminResult
import com.morgana.server.admin.AdminStatus
import com.morgana.domain.entity.ExplorationDocument
import com.morgana.domain.sim.MapInstances
import com.morgana.domain.replay.InputRecorder
import com.morgana.domain.sim.ModuleFlags
import com.morgana.persistence.ServerConfig
import com.morgana.server.assets.GameAssets
import com.morgana.server.moderation.ModerationService
import com.morgana.server.moderation.SanctionKind
import com.morgana.persistence.SessionConfig
import com.morgana.domain.replay.ReplayLog
import com.morgana.domain.replay.SimInput
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.validation.ContentReport
import com.morgana.persistence.GameDefinitionLoader
import com.morgana.persistence.MorganaDataStore
import com.morgana.persistence.ServerState
import com.morgana.persistence.GameScaffolder
import com.morgana.protocol.ChatChannel
import com.morgana.protocol.ClientPacket
import com.morgana.protocol.ProtocolCapabilities
import com.morgana.protocol.PacketCodec
import com.morgana.protocol.PluginWindowDto
import com.morgana.protocol.PublicPlayerSnapshot
import com.morgana.protocol.ServerPacket
import com.morgana.protocol.WorldContentCatalogDto
import com.morgana.script.luak.LuakScriptRuntime

/**
 * Single-threaded authoritative coordinator connecting [MorganaDataStore], [WorldSimulation], and [ClientSession]s.

 */
class MorganaWorldCoordinator(
    val dataStore: MorganaDataStore,
    val simulation: WorldSimulation = WorldSimulation(
        game = GameDefinitionLoader.loadFor(dataStore.gameDir, dataStore.rootDir),
        scripts = LuakScriptRuntime()
    ),
    val hookRegistry: EventHookRegistry = EventHookRegistry(),
    val ownerPolicy: OwnerPolicy = OwnerPolicy(dataStore.rootDir),
    /** Optional-module switches; null reads them from `server.json` in the data directory (default: all on). */
    modules: ModuleFlags? = null,
    /** Packet flood limits; null reads `limits` from `server.json` (default: on). */
    packetLimits: PacketLimitSettings? = null,
    /** The real-world clock the simulation is told about (see [SimInput.WallClock]); tests pass a fixed or stepped one. */
    internal val wallClock: java.time.Clock = java.time.Clock.systemUTC()
) : AutoCloseable {
    /** Authoritative simulation ticks per second from `game.json` (`20`, `30` or `60`). */
    val tickRateHz: Int get() = simulation.game.definition.tickRateHz
    /** Nominal simulation tick duration in milliseconds (`50`, `33` or `16`). */
    val tickDeltaMs: Int get() = simulation.game.definition.tickDeltaMs

    /**
     * Per-connection flood protection. Time is measured in game ticks, so limits are deterministic
     * and tests need no wall clock.
     */
    val limiter: PacketLimiter = PacketLimiter(
        settings = packetLimits ?: ServerConfig.load(dataStore.rootDir).limits?.let { PacketLimitSettings(it.enabled, it.scale) } ?: PacketLimitSettings(),
        moveRateMultiplier = maxOf(1.0, tickRateHz / 20.0)
    ) { simulation.currentTick * tickDeltaMs.toLong() }

    @Volatile
    var lastScriptHealth: com.morgana.domain.script.ScriptHealthStatus = com.morgana.domain.script.ScriptHealthStatus(healthy = true)
        internal set

    internal var lastReportedScriptError: String? = null

    /** Where abuse (packet floods, repeated failed logins) is reported; the connection gate turns repeats into bans. */
    @Volatile
    var connectionGate: ConnectionGate? = null

    internal fun reportAbuse(session: ClientSession, reason: String) {
        val address = session.remoteInetAddress ?: return
        connectionGate?.strike(address, reason)
    }

    /** Closes every live connection from the given ban key (an address, or an IPv6 /64 block). */
    @Synchronized
    fun disconnectBanned(key: String) {
        sessionsById.values.toList()
            .filter { s -> s.remoteInetAddress?.let { ConnectionGate.keyOf(it) } == key }
            .forEach { s ->
                sendSystemMessage(s, "Your address has been temporarily banned for abusive behavior.")
                s.close("IP ban")
            }
    }

    /** Consecutive failed logins per connection; the connection is dropped after [MAX_AUTH_FAILURES]. */
    internal val authFailures: MutableMap<String, Int> = linkedMapOf()

    /** Active input recorder (see [startRecording]); null when not recording. */
    internal var recorder: InputRecorder? = null

    internal val sessionsById: MutableMap<String, ClientSession> = linkedMapOf()
    internal val sessionByCharacterId: MutableMap<String, ClientSession> = linkedMapOf()
    /** Movement steps waiting for the rate limit, and the last step number handled, per session id. */
    internal val moveQueues: MutableMap<String, MoveInputQueue> = linkedMapOf()
    internal val clientCapabilitiesBySession: MutableMap<String, Set<String>> = linkedMapOf()

    /** How many players are logged in right now. A plain size read for status displays, so it may lag a tick behind. */
    val onlineCount: Int get() = sessionByCharacterId.size

    /** Connections that gave the right password and are choosing a character (see [ServerPacket.CharacterList]): session id to account id. */
    internal val pendingAccountBySession: MutableMap<String, String> = linkedMapOf()

    /**
     * Per connection, the revision of each map already sent (send-once map cache, see [ProtocolCapabilities.MAP_CACHE]).
     * Only connections that negotiated the capability have an entry. It dies with the connection: a reconnect or resume is a
     * new session, so the client's matching cache is rebuilt from scratch.
     */
    internal val mapRevisionsSent: MutableMap<String, MutableMap<Int, Int>> = mutableMapOf()

    /** Which entities across each shared border a player should see (soft seams). */
    internal val seamViews: SeamViews by lazy { SeamViews(simulation) { toPublicSnapshot(it) } }

    /** Session resume and timeout settings from `server.json` (defaults when absent). */
    val sessionConfig: SessionConfig = ServerConfig.load(dataStore.rootDir).session ?: SessionConfig()

    /** How far role-play speech carries, from the `roleplay` section of `server.json` (defaults when absent). */
    val rolePlayChat: RolePlayChatSettings = (ServerConfig.load(dataStore.rootDir).roleplay ?: RolePlayConfig()).toSettings()

    /** Bans, mutes, the report queue and the audit log (see [ModerationService]). */
    val moderation: ModerationService = ModerationService(dataStore.rootDir)

    /** New-player tips: once per account, state-driven, sent only to clients that advertise the tips capability. */
    val tips: TipService = TipService(dataStore.accounts, simulation) { charId, packet ->
        val session = sessionByCharacterId[charId]
        val caps = session?.let { clientCapabilitiesBySession[it.sessionId] }
        if (session != null && caps != null && ProtocolCapabilities.TIPS in caps) { session.send(packet); true } else false
    }

    /** The game's own art (`<game>/assets/`), scanned at start and refreshed when an admin imports art live in F1. */
    @Volatile
    var gameAssets: GameAssets = GameAssets.scan(
        dataStore.gameDir,
        simulation.game.definition.id,
        sprites = simulation.game.definition.sprites,
        tileArtSize = simulation.game.definition.tileArtSize
    ).also { scan ->
        val log = org.slf4j.LoggerFactory.getLogger("GameAssets")
        scan.errors.forEach { log.warn("{}", it) }
        if (!scan.isEmpty) log.info("Game art: {} file(s) from {}", scan.manifest.assets.size, dataStore.gameDir.resolve(GameAssets.FOLDER))
    }

    /**
     * Where clients download [gameAssets] from (may contain `{host}`), set by the runtime once the HTTP address is known.
     * Null means the art cannot be served, so no manifest is sent and clients use their built-in art.
     */
    @Volatile
    var assetBaseUrl: String? = null

    /** One-time login tickets for automation (see [DevTickets]); null unless the server was started with `--dev-login`. */
    @Volatile
    var devTickets: DevTickets? = null

    /** Tokens that let a dropped client resume its character without the password (see [ResumeTokens]). */
    val resumeTokens: ResumeTokens = ResumeTokens(graceMs = sessionConfig.graceMinutes * 60_000L)

    /** Offloads periodic autosaves and exploration writes from the synchronized tick loop. */
    internal val persistenceWriter = AsyncPersistenceWriter(dataStore)

    /** Rolling microsecond profiler for simulation tick phases, systems, and Lua hooks. */
    val tickProfiler = TickProfiler()

    /** Waits for any queued background persistence writes to finish (useful in tests and shutdown). */
    fun flushPersistence() = persistenceWriter.flush()

    init {
        val serverState = dataStore.loadServerState()
        simulation.worldEpochTicks = serverState.worldEpochTicks
        simulation.worldSwitches.putAll(serverState.worldSwitches)
        simulation.worldVariables.putAll(serverState.worldVariables)
        simulation.worldStringVariables.putAll(serverState.worldStringVariables)
        simulation.scheduleCalendar = com.morgana.persistence.JavaTimeScheduleCalendar
        for (def in simulation.game.definition.schedules) {
            for ((field, message) in simulation.scheduleCalendar.problems(def)) {
                org.slf4j.LoggerFactory.getLogger("Scheduler").warn("Schedule '{}' will never run: {} {}", def.id, field, message)
            }
        }
        simulation.scheduleCursorMillis = serverState.scheduleCursorMillis
        simulation.scheduleLastFired.putAll(serverState.scheduleLastFired)
        simulation.scheduleOneShots.putAll(serverState.scheduleOneShots)
        if (dataStore.gameDir == dataStore.rootDir) {
            GameScaffolder.seedIfEmpty(dataStore.world)
        }
        dataStore.world.loadIntoSimulation(simulation)
        simulation.loadWorldObjects(dataStore.worldObjects.loadAll { org.slf4j.LoggerFactory.getLogger("WorldState").warn(it) })
        simulation.loadHomes(dataStore.homes.loadAll { org.slf4j.LoggerFactory.getLogger("Housing").warn(it) })
        dataStore.social.guilds.findAll().forEach { simulation.guilds[it.id] = it }
        simulation.modules = modules ?: ServerConfig.load(dataStore.rootDir).moduleFlags()
        simulation.instanceSettings = (ServerConfig.load(dataStore.rootDir).instances ?: InstancesConfig()).toSettings(tickRateHz)
        simulation.tickProfiler = { section, block -> tickProfiler.measure(section, block) }
        (simulation.scripts as? LuakScriptRuntime)?.hookProfiler = { hook, block -> tickProfiler.measure(hook, block) }
        loadScripts()
    }

    fun loadScripts() {
        val scriptDirs = listOf(
            dataStore.gameDir.resolve("scripts"),
            dataStore.rootDir.resolve("scripts")
        ).distinct()

        val worldView = simulation.asScriptWorldView()
        for (scriptsDir in scriptDirs) {
            if (java.nio.file.Files.isDirectory(scriptsDir)) {
                java.nio.file.Files.walk(scriptsDir).use { stream ->
                    stream.filter { java.nio.file.Files.isRegularFile(it) && it.toString().endsWith(".lua") }.sorted().forEach { file ->
                        val relPath = scriptsDir.relativize(file).toString().replace('\\', '/')
                        if (!simulation.scripts.hasModule(relPath)) {
                            val source = java.nio.file.Files.readString(file)
                            simulation.scripts.loadModule(relPath, source, worldView)
                        }
                    }
                }
            }
        }
    }

    /**
     * Starts recording every simulation input into a replay log. Only possible on a pristine world (tick 0,
     * nobody online) because a replay must start from the freshly loaded content.
     */
    @Synchronized
    fun startRecording(seed: Long = WorldSimulation.DEFAULT_SEED) {
        check(recorder == null) { "Already recording" }
        check(simulation.currentTick == 0L && simulation.players.isEmpty()) { "Recording must start before the first tick or login" }
        recorder = InputRecorder(simulation, seed)
    }

    /** Stops recording and returns the log, or null if not recording. */
    @Synchronized
    fun stopRecording(): ReplayLog? = recorder?.finish().also { recorder = null }

    /** Applies an input to the simulation, recording it when a recorder is active. */
    internal fun runInput(input: SimInput): List<WorldSimulationEvent> =
        recorder?.apply(input) ?: input.applyTo(simulation)

    /**
     * Places a world object as the game would (recorded, announced to the players on the map who draw objects, saved with the map). False when
     * the placement was refused (see `WorldStateSystem`). For tools and tests; players place objects with items.
     */
    @Synchronized
    fun placeWorldObject(
        kind: String, mapId: Int, tileX: Int, tileY: Int,
        ownerCharacterId: String? = null, ownerGuildId: String? = null, data: Map<String, String> = emptyMap()
    ): Boolean {
        val events = runInput(SimInput.PlaceWorldObject(kind, mapId, tileX, tileY, ownerCharacterId, ownerGuildId, data))
        dispatchEvents(events)
        return events.any { it is WorldSimulationEvent.WorldObjectsChanged }
    }

    /** Takes a world object away (recorded and announced). False when there is no such object. */
    @Synchronized
    fun removeWorldObject(id: String, reason: String = "removed"): Boolean {
        val events = runInput(SimInput.RemoveWorldObject(id, reason))
        dispatchEvents(events)
        return events.any { it is WorldSimulationEvent.WorldObjectsChanged }
    }

    /**
     * Applies a script effect as a script would (recorded, limited by the game's script capabilities, announced) and returns what it
     * caused. For tools and tests, such as changing a tile at runtime without writing a script.
     */
    @Synchronized
    fun applyScriptEffect(effect: com.morgana.domain.script.ScriptEffect): List<WorldSimulationEvent> {
        val events = runInput(SimInput.ExecuteScriptEffect(effect))
        dispatchEvents(events)
        return events
    }

    /** Replaces a player's state wholesale (recorded so replays reproduce coordinator-side edits). */
    internal fun setPlayerState(character: CharacterState) {
        runInput(SimInput.SetPlayerState(character))
    }

    @Synchronized
    fun onSessionConnected(session: ClientSession) {
        sessionsById[session.sessionId] = session
    }

    /**
     * True once the connection has signed in: it plays a character, or it gave the right password and is on the
     * character screen choosing or making one. The transport's pre-login timeout must not drop the latter.
     */
    @Synchronized
    fun isSignedIn(session: ClientSession): Boolean =
        session.characterId != null || pendingAccountBySession.containsKey(session.sessionId)

    @Synchronized
    fun onSessionDisconnected(session: ClientSession) {
        sessionsById.remove(session.sessionId)
        moveQueues.remove(session.sessionId)
        clientCapabilitiesBySession.remove(session.sessionId)
        pendingAccountBySession.remove(session.sessionId)
        mapRevisionsSent.remove(session.sessionId)
        authFailures.remove(session.sessionId)
        limiter.forget(session.sessionId)
        resumeTokens.sessionEnded(session.sessionId)
        val charId = session.characterId ?: return
        seamViews.forget(charId)
        // A session that was superseded by a newer login for the same character must not remove that character.
        if (sessionByCharacterId[charId] !== session) return
        sessionByCharacterId.remove(charId)
        questGuideKeys.remove(charId)
        viewerAreas.remove(charId)
        visiblePlayers.remove(charId)
        spectating.remove(charId)
        revealedConditionalNpcs.remove(charId); losVisibleEntities.remove(charId)
        lastEntityTile.remove("p:$charId")
        lastPlayerSent.remove(charId)
        tips.forget(charId)
        pluginWindows.remove(charId)
        scriptWindowHooks.remove(charId)
        val player = simulation.players[charId]
        if (player != null) {
            persistenceWriter.saveCharacterNow(player)
            val combatTicks = sessionConfig.combatLogSeconds * tickRateHz.toLong()
            if (combatTicks > 0 && simulation.inPvpCombat(charId, combatTicks)) {
                // Left a PvP fight: stay in the world as a ghost (no session) so the other side can finish it.
                ghostRemoveAtTick[charId] = simulation.currentTick + combatTicks
                org.slf4j.LoggerFactory.getLogger("CombatLog").info("{} disconnected in PvP combat; kept in the world for {} s", player.name, sessionConfig.combatLogSeconds)
            } else {
                removeFromWorld(player)
            }
        }
    }

    /** Characters whose player disconnected in PvP combat and who are still standing in the world, with the tick they are removed at. */
    internal val ghostRemoveAtTick: MutableMap<String, Long> = linkedMapOf()

    /** The ids of characters currently kept in the world after their player disconnected in PvP combat. */
    fun ghostCharacterIds(): Set<String> = ghostRemoveAtTick.keys.toSet()

    /** Saves a character, tells plugins they left, and removes them from the world (flushing any non-choice pending event). */
    internal fun removeFromWorld(player: CharacterState) {
        val live = simulation.players[player.id] ?: return
        val events = runInput(SimInput.RemovePlayer(live.id))
        val finalState = events.filterIsInstance<WorldSimulationEvent.CharacterUpdated>()
            .lastOrNull { it.character.id == live.id }?.character ?: live
        persistenceWriter.saveCharacterNow(finalState)
        hookRegistry.dispatchLogout(finalState, simulation)
        notifyFriendWatchers(finalState.name, false, finalState.id)
        exploration.remove(finalState.id)?.let { persistenceWriter.saveExplorationNow(it) }
        dispatchEvents(events)
        broadcastToMap(live.position.mapId, ServerPacket.PlayerLeftMap(live.id, live.position.mapId))
        if (finalState.position.mapId != live.position.mapId) {
            broadcastToMap(finalState.position.mapId, ServerPacket.PlayerLeftMap(live.id, finalState.position.mapId))
        }
    }

    /** Removes ghosts whose time is up (or all of them with [all], at shutdown). */
    internal fun expireGhosts(all: Boolean = false) {
        if (ghostRemoveAtTick.isEmpty()) return
        val due = ghostRemoveAtTick.filterValues { all || it <= simulation.currentTick }.keys.toList()
        for (id in due) {
            ghostRemoveAtTick.remove(id)
            simulation.players[id]?.let { removeFromWorld(it) }
        }
    }

    @Synchronized
    fun stepServerTick(deltaMs: Int = simulation.game.definition.tickDeltaMs) {
        val startedNanos = System.nanoTime()
        val events = runInput(SimInput.Tick(deltaMs))
        dispatchEvents(events)
        if (simulation.currentTick % WALL_CLOCK_INTERVAL_TICKS == 0L) reportWallClock()
        if (simulation.currentTick % SCRIPT_HEARTBEAT_INTERVAL_TICKS == 0L) runScriptHeartbeat()
        applyQueuedMoves()
        expireGhosts()
        if (simulation.currentTick % SeamViews.INTERVAL_TICKS == 0L) sendSeamViews()

        // Periodically auto-save online characters and server state every 200 ticks (10 seconds) off-lock.
        if (simulation.currentTick % 200L == 0L) {
            persistenceWriter.enqueueAutosave(
                simulation.players.values.toList(),
                currentServerStateSnapshot()
            )
        }
        saveChangedWorldObjects(everyTicks = 200L)
        saveChangedHomes(everyTicks = 200L)
        if (simulation.currentTick % 1200L == 0L) expireMarketListings()
        if (simulation.currentTick % 10L == 0L) updateExploration()
        refreshVisiblePlayers()
        flushMoves()
        recordTick(startedNanos)
    }

    /** Saves the maps whose world objects changed, off the tick thread (checked every [everyTicks] ticks; 0 saves now, synchronously). */
    internal fun saveChangedWorldObjects(everyTicks: Long, synchronous: Boolean = false) {
        if (simulation.dirtyWorldObjectMaps.isEmpty()) return
        if (!synchronous && simulation.currentTick % everyTicks != 0L) return
        for (mapId in simulation.dirtyWorldObjectMaps.toList()) {
            if (com.morgana.domain.sim.MapInstances.isInstanceId(mapId)) continue
            val snapshot = simulation.worldObjectsOn(mapId).toList()
            if (synchronous) persistenceWriter.saveWorldObjectsNow(mapId, snapshot) else persistenceWriter.enqueueWorldObjects(mapId, snapshot)
        }
        simulation.dirtyWorldObjectMaps.clear()
    }

    /** Saves home interiors that changed, off the tick thread (checked every [everyTicks] ticks; 0 saves now, synchronously). */
    internal fun saveChangedHomes(everyTicks: Long, synchronous: Boolean = false) {
        if (simulation.dirtyHomeOwners.isEmpty()) return
        if (!synchronous && simulation.currentTick % everyTicks != 0L) return
        for (ownerId in simulation.dirtyHomeOwners.toList()) {
            val home = simulation.homes[ownerId] ?: continue
            if (synchronous) persistenceWriter.saveHomeNow(home) else persistenceWriter.enqueueHome(home)
        }
        simulation.dirtyHomeOwners.clear()
    }

    /**
     * Tells the simulation the real-world time, as a recorded input (time is an input, so a replay raises the same scheduled events).
     * When the scheduler raised something, the server state is saved at once so a crash cannot start the same occurrence twice.
     */
    internal fun reportWallClock() {
        val events = runInput(SimInput.WallClock(wallClock.millis()))
        if (events.isEmpty()) return
        dispatchEvents(events)
        if (events.any { it is WorldSimulationEvent.ScheduleTriggered }) saveServerState()
    }

    /**
     * Periodically probes the Lua runtime so a broken or disabled script module is logged and reported to online players
     * immediately rather than silently failing on interactions.
     */
    fun runScriptHeartbeat() {
        val status = simulation.scripts.probeHealth()
        lastScriptHealth = status
        if (!status.healthy) {
            val reason = status.lastError ?: "disabled"
            if (lastReportedScriptError != reason) {
                recordAdminError("script-heartbeat", reason)
                org.slf4j.LoggerFactory.getLogger("ServerHeartbeat")
                    .error("Lua script health check failed: {}", reason)
                broadcastToAll(
                    ServerPacket.ChatBroadcast(
                        channel = ChatChannel.SYSTEM,
                        senderEntityId = "",
                        senderName = "Server",
                        message = "Server warning: script system degraded ($reason). Some interactions may not work.",
                        notice = com.morgana.protocol.NoticeKind.WARNING,
                        showOverheadBubble = false
                    )
                )
                lastReportedScriptError = reason
            }
        } else if (lastReportedScriptError != null) {
            org.slf4j.LoggerFactory.getLogger("ServerHeartbeat")
                .info("Lua script health check recovered.")
            broadcastToAll(
                ServerPacket.ChatBroadcast(
                    channel = ChatChannel.SYSTEM,
                    senderEntityId = "",
                    senderName = "Server",
                    message = "Server notice: script system recovered.",
                    notice = com.morgana.protocol.NoticeKind.GOOD,
                    showOverheadBubble = false
                )
            )
            lastReportedScriptError = null
        }
    }

    /** Applies one waiting movement step per session whose rate limit allows it this tick (oldest session first). */
    internal fun applyQueuedMoves() {
        if (moveQueues.isEmpty()) return
        for ((sessionId, queue) in moveQueues.entries.toList()) {
            val head = queue.peek() ?: continue
            val charId = sessionsById[sessionId]?.characterId
            if (charId == null || simulation.players[charId] == null) {
                queue.clear() // logged out or left the world: the steps no longer have a player to move
                continue
            }
            queue.pollReady(simulation.moveAllowedNow(charId, head.mode))?.let { applyMove(charId, queue, it) }
        }
    }

    internal fun applyMove(charId: String, queue: MoveInputQueue, step: ClientPacket.MoveInput) {
        // Marked first, so the CharacterSync this step produces already acknowledges it.
        queue.markHandled(step)
        dispatchEvents(runInput(SimInput.Move(charId, step.direction, step.mode, step.deltaPixelsX, step.deltaPixelsY)))
    }

    /** The owner's character sync, carrying the last movement step its session has had handled. */
    internal fun characterSync(character: CharacterState): ServerPacket.CharacterSync =
        ServerPacket.CharacterSync(
            character,
            ackMoveSeq = sessionByCharacterId[character.id]?.let { moveQueues[it.sessionId]?.lastHandledSeq } ?: 0,
            xpToNext = simulation.game.xpToNext(character)
        )

    internal fun currentServerStateSnapshot(): ServerState =
        ServerState(
            worldEpochTicks = simulation.effectiveWorldTick(),
            worldSwitches = simulation.worldSwitches.toMap(),
            worldVariables = simulation.worldVariables.toMap(),
            worldStringVariables = simulation.worldStringVariables.toMap(),
            scheduleCursorMillis = simulation.scheduleCursorMillis,
            scheduleLastFired = simulation.scheduleLastFired.toMap(),
            scheduleOneShots = simulation.scheduleOneShots.toMap()
        )

    /** Saves runtime server state (e.g. cumulative world epoch ticks) to `<data dir>/server-state.json`. */
    @Synchronized
    fun saveServerState() {
        persistenceWriter.saveServerStateNow(currentServerStateSnapshot())
    }

    @Synchronized
    override fun close() {
        expireGhosts(all = true)
        saveChangedWorldObjects(everyTicks = 0L, synchronous = true)
        saveChangedHomes(everyTicks = 0L, synchronous = true)
        saveServerState()
        persistenceWriter.close()
    }

    /**
     * Result of the expensive PBKDF2 work for a login, computed outside the coordinator lock.
     * [storedHash] is the hash it was verified against; it is only trusted if the account still holds it.
     */
    class CredentialCheck(val storedHash: String?, val verified: Boolean, val freshHash: String?)


    // --- State fields used by Coordinator*.kt extension modules ---
    /** The plugin windows currently open for each character (what the server sent and has not closed), keyed by character id. */
    internal val pluginWindows: MutableMap<String, MutableMap<String, PluginWindowDto>> = HashMap()
    /** For windows a Lua script opened (`world.open_window`, ids `script:<name>`): the `event_command` each one's presses run. */
    internal val scriptWindowHooks: MutableMap<String, MutableMap<String, String>> = HashMap()
    /** What the plugin loader uses to reach players' clients. */
    val pluginUi: com.morgana.server.plugins.PluginUiBridge = object : com.morgana.server.plugins.PluginUiBridge {
        override fun sendMessage(characterId: String, channel: String, payload: Map<String, String>) = sendPluginMessage(characterId, channel, payload)
        override fun openWindow(characterId: String, window: PluginWindowDto) = openPluginWindow(characterId, window)
        override fun closeWindow(characterId: String, windowId: String) = closePluginWindow(characterId, windowId)
    }
    /** Last timestamp (ms) each character used built-in `/unstuck`. Not saved. */
    internal val lastUnstuckAtMs = java.util.concurrent.ConcurrentHashMap<String, Long>()
    /** Who last whispered to each character (character id to sender name), for `/r`. Not saved. */
    internal val lastWhisperFrom = java.util.concurrent.ConcurrentHashMap<String, String>()
    internal val startedAtMillis = System.currentTimeMillis()
    internal var tickAvgMicros = 0.0
    internal var tickMaxMicros = 0L
    internal val metricSamples = ArrayDeque<AdminMetricSample>()

    internal val recentAdminErrors = ArrayDeque<com.morgana.server.admin.AdminErrorEntry>()

    internal val simSnapshots: MutableMap<String, Pair<com.morgana.domain.sim.WorldSnapshot, Long>> = linkedMapOf()
    internal class AppliedMapPatch(val id: String, val undo: com.morgana.domain.map.MapPatch, val revisions: Map<Int, Int>)
    internal val appliedMapPatches = ArrayDeque<AppliedMapPatch>()
    internal var mapPatchCounter = 0
    /** The plugin loader of this server (set by [MorganaServerRuntime]); null when it loads no plugins. */
    @Volatile
    var plugins: com.morgana.server.plugins.PluginManager? = null
    internal var lastContentResult: ContentReloadResult? = null
    internal var lastRejected: List<com.morgana.domain.validation.RejectedDocument> = emptyList()
    internal var lastAssetsUpdated: List<String> = emptyList()
    internal var lastAssetErrors: List<String> = emptyList()
    internal var gameJsonChanged: Boolean = false
    /** Guild invitations waiting for an answer: invited character id to guild id. Transient, like party invitations. */
    internal val pendingGuildInvites = HashMap<String, String>()

    internal var wikiCache: Map<String, ByteArray> = emptyMap()
    internal var wikiBuiltAtMs = 0L
    /** What each online character has explored, loaded at login and written back when it changes. */
    internal val exploration = HashMap<String, ExplorationDocument>()
    /** Area-of-interest buckets from the `areaOfInterest` section of `server.json`; null (the default) sends every map change to everyone on the map. */
    internal val areaOfInterest: AreaOfInterest? =
        ServerConfig.load(dataStore.rootDir).areaOfInterest?.takeIf { it.enabled }?.let { AreaOfInterest(it.cellTiles, it.radiusCells, it.maxVisiblePlayers) }

    /**
     * For each viewer whose area holds more players than `areaOfInterest.maxVisiblePlayers`, the players they are sent
     */
    internal val visiblePlayers = HashMap<String, Set<String>>()
    /** Who each fallen player is watching (`/spectate`), so their camera can be handed back when they stand again. */
    internal val spectating = HashMap<String, String>()
    /** Where each broadcast entity (`p:<character id>`, `n:<npc instance id>`) was when it was last announced, so a move out of view still reaches the viewers who saw it leave. */
    internal val lastEntityTile = HashMap<String, Pair<Int, Int>>()
    /** What was last broadcast in full for each monster and player, so a move that changes nothing else goes out as a compact packet. */
    internal val lastNpcSent = HashMap<String, com.morgana.domain.entity.MapNpcInstance>()
    internal val lastPlayerSent = HashMap<String, PublicPlayerSnapshot>()
    /** Compact moves waiting for the end of the tick, per viewing character, so each viewer gets one packet for everything that moved. */
    internal val pendingMoves = HashMap<String, LinkedHashMap<String, ServerPacket>>()
    /** The projectile list last broadcast per map: a tick that only moved free-flight shots is not sent again, the clients fly them on. */
    internal val lastProjectilesSent = HashMap<Int, List<com.morgana.domain.entity.MapProjectile>>()
    /** Each online player's map and tile when their area of interest was last brought up to date. */
    internal val viewerAreas = HashMap<String, Triple<Int, Int, Int>>()
    internal val revealedConditionalNpcs = HashMap<String, MutableSet<String>>()
    internal val losVisibleEntities = HashMap<String, MutableSet<String>>()
    /** What each online character's quest guides were last worked out from (map and quest progress), so they are re-sent only on a change. */
    internal val questGuideKeys = HashMap<String, Int>()

    // --- Synchronized public entry points delegating to Coordinator*.kt ---
    fun handleClientPacketOffLock(session: ClientSession, packet: ClientPacket) = handleClientPacketOffLockImpl(session, packet)
    fun handleClientPacket(session: ClientSession, packet: ClientPacket) = handleClientPacketImpl(session, packet)
    fun messagePlayer(characterId: String, text: String): Boolean = messagePlayerImpl(characterId, text)
    @Synchronized fun sendPluginMessage(characterId: String, channel: String, payload: Map<String, String>): Boolean = sendPluginMessageImpl(characterId, channel, payload)
    @Synchronized fun openPluginWindow(characterId: String, window: PluginWindowDto): Boolean = openPluginWindowImpl(characterId, window)
    @Synchronized fun closePluginWindow(characterId: String, windowId: String): Boolean = closePluginWindowImpl(characterId, windowId)
    fun openPluginWindowIds(characterId: String): Set<String> = openPluginWindowIdsImpl(characterId)
    @Synchronized fun adminStatus(): AdminStatus = adminStatusImpl()
    @Synchronized fun recordAdminError(source: String, message: String) = recordAdminErrorImpl(source, message)
    @Synchronized fun adminRecentErrors(limit: Int): List<com.morgana.server.admin.AdminErrorEntry> = adminRecentErrorsImpl(limit)
    @Synchronized fun adminWorldState(): com.morgana.server.admin.AdminWorldState = adminWorldStateImpl()
    @Synchronized fun adminSetWorldFlag(id: String, value: Boolean, actor: String): AdminResult = adminSetWorldFlagImpl(id, value, actor)
    @Synchronized fun adminWorldText(prefix: String = ""): Map<String, String> = adminWorldTextImpl(prefix)
    @Synchronized fun adminSetWorldText(key: String, value: String, actor: String): AdminResult = adminSetWorldTextImpl(key, value, actor)
    @Synchronized fun adminAdvanceTicks(ticks: Int, actor: String): AdminResult = adminAdvanceTicksImpl(ticks, actor)
    @Synchronized fun adminListSnapshots(): List<com.morgana.server.admin.AdminSnapshotInfo> = adminListSnapshotsImpl()
    @Synchronized fun adminCreateSnapshot(name: String, actor: String): AdminResult = adminCreateSnapshotImpl(name, actor)
    @Synchronized fun adminRestoreSnapshot(name: String, actor: String): AdminResult = adminRestoreSnapshotImpl(name, actor)
    @Synchronized fun adminSetWeather(mapId: Int, weather: String, actor: String): AdminResult = adminSetWeatherImpl(mapId, weather, actor)
    @Synchronized fun adminSetClock(day: Long?, season: String?, timeOfDayPermille: Int?, actor: String): AdminResult = adminSetClockImpl(day, season, timeOfDayPermille, actor)
    @Synchronized fun adminEvalLua(code: String, dryRun: Boolean, actor: String): com.morgana.server.admin.AdminLuaEvalResult = adminEvalLuaImpl(code, dryRun, actor)
    @Synchronized fun adminGameJsonGet(): String? = adminGameJsonGetImpl()
    @Synchronized fun adminGameJsonPut(json: String, actor: String): AdminResult = adminGameJsonPutImpl(json, actor)
    @Synchronized fun adminInspectPlayer(name: String): com.morgana.server.admin.AdminPlayerDetail? = adminInspectPlayerImpl(name)
    @Synchronized fun adminInspectMap(mapId: Int, summary: Boolean = false, ascii: Boolean = false): com.morgana.server.admin.AdminMapDetail? = adminInspectMapImpl(mapId, summary, ascii)
    @Synchronized fun adminMapPatch(patchJson: String, dryRun: Boolean, actor: String): com.morgana.server.admin.AdminMapPatchResult = adminMapPatchImpl(patchJson, dryRun, actor)
    @Synchronized fun adminMapPatchUndo(undoId: String, dryRun: Boolean, actor: String): com.morgana.server.admin.AdminMapPatchResult = adminMapPatchUndoImpl(undoId, dryRun, actor)
    @Synchronized fun adminPlayability(): com.morgana.domain.validation.PlayabilityReport = adminPlayabilityImpl()
    @Synchronized fun adminEventTrace(eventId: Int?, player: String?, limit: Int): List<com.morgana.server.admin.AdminEventTraceEntry> = adminEventTraceImpl(eventId, player, limit)
    @Synchronized fun adminMetrics(): List<AdminMetricSample> = adminMetricsImpl()
    @Synchronized fun adminProfile(): com.morgana.server.admin.AdminProfileReport = adminProfileImpl()
    @Synchronized fun adminKick(name: String, reason: String, actor: String): AdminResult = adminKickImpl(name, reason, actor)
    @Synchronized fun adminSanction(kind: SanctionKind, name: String, durationMillis: Long, reason: String, actor: String): AdminResult = adminSanctionImpl(kind, name, durationMillis, reason, actor)
    @Synchronized fun adminLift(kind: SanctionKind, name: String, actor: String): AdminResult = adminLiftImpl(kind, name, actor)
    @Synchronized fun adminBroadcast(message: String, actor: String): AdminResult = adminBroadcastImpl(message, actor)
    fun adminReload(actor: String): AdminResult = adminReloadImpl(actor)
    @Synchronized fun adminCreateAccount(username: String, password: String, actor: String): AdminResult = adminCreateAccountImpl(username, password, actor)
    @Synchronized fun adminSetAccess(username: String, access: String, actor: String): AdminResult = adminSetAccessImpl(username, access, actor)
    @Synchronized fun adminCharacters(account: String?): List<com.morgana.server.admin.AdminCharacter> = adminCharactersImpl(account)
    @Synchronized fun adminCreateCharacter(account: String, name: String, classId: Int, spriteId: Int, actor: String): AdminResult = adminCreateCharacterImpl(account, name, classId, spriteId, actor)
    @Synchronized fun adminDeleteAccount(username: String, actor: String): AdminResult = adminDeleteAccountImpl(username, actor)
    @Synchronized fun adminResetPassword(username: String, newPassword: String, actor: String): AdminResult = adminResetPasswordImpl(username, newPassword, actor)
    @Synchronized fun adminDeleteCharacter(name: String, actor: String): AdminResult = adminDeleteCharacterImpl(name, actor)
    @Synchronized fun adminMintTicket(username: String, ttlSeconds: Long, actor: String): com.morgana.server.admin.AdminTicket? = adminMintTicketImpl(username, ttlSeconds, actor)
    @Synchronized fun adminWarp(name: String, mapId: Int, x: Int, y: Int, actor: String): AdminResult = adminWarpImpl(name, mapId, x, y, actor)
    @Synchronized fun adminGive(name: String, itemId: Int, amount: Int, actor: String): AdminResult = adminGiveImpl(name, itemId, amount, actor)
    @Synchronized fun adminContentList(collection: String?): List<com.morgana.server.admin.AdminContentEntry> = adminContentListImpl(collection)
    @Synchronized fun adminContentGet(collection: String, id: Int): String? = adminContentGetImpl(collection, id)
    @Synchronized fun adminContentPut(collection: String, id: Int, json: String, actor: String): AdminResult = adminContentPutImpl(collection, id, json, actor)
    @Synchronized fun adminContentDelete(collection: String, id: Int, actor: String): AdminResult = adminContentDeleteImpl(collection, id, actor)
    @Synchronized fun adminModulesGet(): com.morgana.server.admin.AdminModulesResponse = adminModulesGetImpl()
    @Synchronized fun adminModulesPut(disabled: List<String>, actor: String): AdminResult = adminModulesPutImpl(disabled, actor)
    @Synchronized fun adminAssetsList(): com.morgana.server.admin.AdminAssetListResponse = adminAssetsListImpl()
    @Synchronized fun adminAssetFile(path: String): com.morgana.server.admin.AdminBinaryResponse? = adminAssetFileImpl(path)
    @Synchronized fun adminAssetUploadPng(kind: String, assetId: Int, pngBase64: String, actor: String): AdminResult = adminAssetUploadPngImpl(kind, assetId, pngBase64, actor)
    @Synchronized fun refreshAssets(): List<String> = refreshAssetsImpl()
    @Synchronized fun noteGameFileChanged(): Boolean = noteGameFileChangedImpl()
    @Synchronized fun reloadContent(): ContentReloadResult = reloadContentImpl()
    @Synchronized fun gameWikiPages(): Map<String, ByteArray> = gameWikiPagesImpl()
    @Synchronized fun adminPlayers(): List<AdminPlayer> = adminPlayersImpl()
    @Synchronized fun adminAccounts(): List<com.morgana.server.admin.AdminAccount> = adminAccountsImpl()
    fun buildCatalogDto(): WorldContentCatalogDto = buildCatalogDtoImpl()
}
