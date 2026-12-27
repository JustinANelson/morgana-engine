package com.morgana.server.admin

import com.morgana.server.gui.ServerConsoleCommands
import com.morgana.server.gui.ServerLifecycle
import com.morgana.server.gui.ServerLogBuffer
import com.morgana.server.gui.formatPortsSummary
import com.morgana.server.moderation.AuditEntry
import com.morgana.server.moderation.ModerationService
import com.morgana.server.moderation.Report
import com.morgana.server.moderation.Sanction
import com.morgana.server.moderation.SanctionKind
import kotlinx.serialization.KSerializer
import kotlinx.serialization.builtins.ListSerializer
import kotlinx.serialization.builtins.MapSerializer
import kotlinx.serialization.builtins.serializer
import kotlinx.serialization.json.Json
import java.nio.charset.StandardCharsets
import java.security.MessageDigest

/**
 * The admin web panel's routing, authentication and validation, with no sockets: [AdminHttpServer] feeds it requests and
 * writes the answers. Everything under `/api/` needs `Authorization: Bearer <token>`; the panel's own files (`/`,
 * `/app.js`, `/admin.css`) do not, because they contain nothing secret and the page has to load before it can ask for the token.
 *
 * | Method and path | What it does |
 * | :--- | :--- |
 * | `GET /api/status`, `GET /api/metrics` | the server at a glance; the last two hours of population and tick time |
 * | `GET /api/players` | who is online |
 * | `POST /api/players/kick` `{name, reason}` | disconnect a player |
 * | `POST /api/players/mute` `{name, duration, reason}`, `.../unmute` `{name}` | mute (duration like `30m`, `12h`, `7d`, `perm`) |
 * | `POST /api/players/ban` `{name, duration?, reason}`, `.../unban` `{name}` | ban (no duration = permanent) |
 * | `GET /api/sanctions?kind=ban\|mute` | active bans or mutes |
 * | `GET /api/reports`, `POST /api/reports/close` `{id, note}` | the player report queue |
 * | `GET /api/audit?name=&limit=` | the moderation audit log, newest last |
 * | `POST /api/reload` | reload the world content from disk |
 * | `POST /api/broadcast` `{message}` | a server announcement to everyone online |
 * | `GET /api/accounts`, `POST /api/accounts` `{username, password?}`, `POST /api/accounts/access` `{username, access}` | list, create (no password = one nobody knows, log in with a ticket), set access below Owner |
 * | `GET /api/characters?account=`, `POST /api/characters` `{account, name, classId, spriteId?}` | list, create |
 * | `POST /api/tickets` `{username, ttlSeconds?}` | a one-time login ticket (server started with `--dev-login`) |
 * | `POST /api/players/warp` `{name, mapId, x, y}`, `POST /api/players/give` `{name, itemId, amount}` | move an online player, give them an item |
 * | `GET /api/content?collection=`, `GET/PUT /api/content/<collection>/<id>` | list, read and write (validated, hot-reloaded, rolled back on error) a content document |
 * | `GET /api/lifecycle`, `POST /api/lifecycle/{start,stop,restart,save}` | supervisor state and runtime lifecycle controls (available even while stopped) |
 * | `GET /api/logs?level=&filter=&limit=`, `POST /api/logs/clear` | recent server logs from the shared [ServerLogBuffer] |
 * | `POST /api/console` `{command}` | execute an operator command via [ServerConsoleCommands] (echoed to logs) |
 *
 * A refused request answers with `{"error": "..."}` and a 4xx status (or 503 when a world endpoint is called while the
 * server runtime is stopped). A rejected token is counted per client address; after [MAX_AUTH_FAILURES] in a minute that
 * address gets 429 until the minute passes.
 */
class AdminApi(
    private val backendProvider: () -> AdminBackend?,
    token: String,
    private val clock: () -> Long = System::currentTimeMillis,
    private val resource: (String) -> ByteArray? = ::classpathResource,
    private val logBuffer: ServerLogBuffer? = null,
    private val lifecycle: ServerLifecycle? = null
) {
    constructor(
        backend: AdminBackend,
        token: String,
        clock: () -> Long = System::currentTimeMillis,
        resource: (String) -> ByteArray? = ::classpathResource,
        logBuffer: ServerLogBuffer? = null,
        lifecycle: ServerLifecycle? = null
    ) : this({ backend }, token, clock, resource, logBuffer, lifecycle)

    private class ServerStoppedException : RuntimeException()

    private fun requireBackend(): AdminBackend = backendProvider() ?: throw ServerStoppedException()

    private val tokenBytes = token.toByteArray(StandardCharsets.UTF_8)
    private val failures = HashMap<String, ArrayDeque<Long>>()

    fun handle(method: String, uri: String, body: String, authorization: String?, remote: String): AdminResponse {
        val path = uri.substringBefore('?').substringBefore('#')
        val query = parseQuery(uri.substringAfter('?', ""))
        val verb = method.uppercase()
        PANEL_FILES[path]?.let { (resourceName, type) ->
            if (verb != "GET" && verb != "HEAD") return error(405, "Method not allowed")
            val bytes = resource(resourceName) ?: return error(404, "Not found")
            return AdminResponse(200, type, if (verb == "HEAD") ByteArray(0) else bytes, SECURITY_HEADERS + if (type.startsWith("text/html")) mapOf("Content-Security-Policy" to PANEL_CSP) else emptyMap())
        }
        if (!path.startsWith("/api/")) return error(404, "Not found")

        if (tooManyFailures(remote)) return error(429, "Too many failed attempts. Try again in a minute.")
        if (!tokenMatches(authorization)) {
            recordFailure(remote)
            return error(401, "A valid token is required.")
        }
        if (body.length > if (path.startsWith("/api/content/") || path == "/api/game-json" || path == "/api/maps/patch" || path == "/api/assets/upload") MAX_CONTENT_BODY else MAX_BODY) return error(413, "Request too large.")
        return try {
            route(verb, path, query, body)
        } catch (_: ServerStoppedException) {
            error(503, "Server is stopped. Start it from Overview or Console.")
        } catch (e: kotlinx.serialization.SerializationException) {
            error(400, "The request body is not valid JSON of the expected shape.")
        } catch (e: IllegalArgumentException) {
            error(400, e.message ?: "Bad request.")
        }
    }

    private fun route(verb: String, path: String, query: Map<String, String>, body: String): AdminResponse {
        fun needs(expected: String): AdminResponse? = if (verb != expected) error(405, "Use $expected for $path") else null
        when (path) {
            "/api/lifecycle" -> return needs("GET") ?: lifecycleStatus()
            "/api/lifecycle/save" -> return needs("POST") ?: lifecycleSave()
            "/api/lifecycle/stop" -> return needs("POST") ?: lifecycleStop()
            "/api/lifecycle/start" -> return needs("POST") ?: lifecycleStart()
            "/api/lifecycle/restart" -> return needs("POST") ?: lifecycleRestart()
            "/api/logs" -> return needs("GET") ?: logsGet(query)
            "/api/logs/clear" -> return needs("POST") ?: logsClear()
            "/api/console" -> return needs("POST") ?: consoleExec(body)
        }
        val backend = requireBackend()
        return when (path) {
            "/api/status" -> needs("GET") ?: ok(AdminStatus.serializer(), backend.status())
            "/api/metrics" -> needs("GET") ?: ok(ListSerializer(AdminMetricSample.serializer()), backend.metrics())
            "/api/profile" -> needs("GET") ?: ok(AdminProfileReport.serializer(), backend.profile())
            "/api/players" -> needs("GET") ?: ok(ListSerializer(AdminPlayer.serializer()), backend.players())
            "/api/players/kick" -> needs("POST") ?: run {
                val r = parse(NameRequest.serializer(), body)
                result(backend.kick(name(r.name), reason(r.reason), ACTOR))
            }
            "/api/players/mute" -> needs("POST") ?: run {
                val r = parse(SanctionRequest.serializer(), body)
                val duration = ModerationService.parseDuration(r.duration) ?: throw IllegalArgumentException("duration must look like 30m, 12h, 7d or perm")
                result(backend.sanction(SanctionKind.MUTE, name(r.name), duration, reason(r.reason), ACTOR))
            }
            "/api/players/unmute" -> needs("POST") ?: result(backend.lift(SanctionKind.MUTE, name(parse(NameRequest.serializer(), body).name), ACTOR))
            "/api/players/ban" -> needs("POST") ?: run {
                val r = parse(SanctionRequest.serializer(), body)
                val duration = if (r.duration.isBlank()) 0L else ModerationService.parseDuration(r.duration) ?: throw IllegalArgumentException("duration must look like 30m, 12h, 7d or perm")
                result(backend.sanction(SanctionKind.BAN, name(r.name), duration, reason(r.reason), ACTOR))
            }
            "/api/players/unban" -> needs("POST") ?: result(backend.lift(SanctionKind.BAN, name(parse(NameRequest.serializer(), body).name), ACTOR))
            "/api/sanctions" -> needs("GET") ?: run {
                val kind = when (query["kind"]?.lowercase()) {
                    "ban" -> SanctionKind.BAN
                    "mute" -> SanctionKind.MUTE
                    else -> throw IllegalArgumentException("kind must be ban or mute")
                }
                ok(ListSerializer(Sanction.serializer()), backend.sanctions(kind))
            }
            "/api/reports" -> needs("GET") ?: ok(ListSerializer(Report.serializer()), backend.openReports())
            "/api/reports/close" -> needs("POST") ?: run {
                val r = parse(CloseReportRequest.serializer(), body)
                if (r.id <= 0) throw IllegalArgumentException("a report id is required")
                result(backend.closeReport(r.id, reason(r.note, allowBlank = true), ACTOR))
            }
            "/api/audit" -> needs("GET") ?: run {
                val limit = query["limit"]?.toIntOrNull()?.coerceIn(1, MAX_AUDIT) ?: DEFAULT_AUDIT
                ok(ListSerializer(AuditEntry.serializer()), backend.audit(query["name"]?.takeIf { it.isNotBlank() }?.take(MAX_NAME), limit))
            }
            "/api/reload" -> needs("POST") ?: result(backend.reloadContent(ACTOR))
            "/api/broadcast" -> needs("POST") ?: run {
                val message = parse(BroadcastRequest.serializer(), body).message.trim()
                if (message.isEmpty()) throw IllegalArgumentException("a message is required")
                if (message.length > MAX_MESSAGE) throw IllegalArgumentException("the message is too long (max $MAX_MESSAGE characters)")
                result(backend.broadcast(message, ACTOR))
            }
            "/api/accounts" -> when (verb) {
                "GET" -> ok(ListSerializer(AdminAccount.serializer()), backend.accounts())
                "POST" -> {
                    val r = parse(CreateAccountRequest.serializer(), body)
                    if (r.password.length > MAX_PASSWORD) throw IllegalArgumentException("the password is too long")
                    result(backend.createAccount(name(r.username), r.password, ACTOR))
                }
                else -> error(405, "Use GET or POST for $path")
            }
            "/api/accounts/access" -> needs("POST") ?: run {
                val r = parse(SetAccessRequest.serializer(), body)
                result(backend.setAccess(name(r.username), r.access.trim(), ACTOR))
            }
            "/api/characters" -> when (verb) {
                "GET" -> ok(ListSerializer(AdminCharacter.serializer()), backend.characters(query["account"]?.takeIf { it.isNotBlank() }?.take(MAX_NAME)))
                "POST" -> {
                    val r = parse(CreateCharacterRequest.serializer(), body)
                    result(backend.createCharacter(name(r.account), r.name.trim(), r.classId, r.spriteId, ACTOR))
                }
                else -> error(405, "Use GET or POST for $path")
            }
            "/api/tickets" -> needs("POST") ?: run {
                val r = parse(TicketRequest.serializer(), body)
                val ticket = backend.mintTicket(name(r.username), r.ttlSeconds.coerceIn(1, 86_400), ACTOR)
                    ?: return error(400, "Dev login is off: start the server with --dev-login (or MORGANA_DEV_LOGIN=1), or the account does not exist.")
                ok(AdminTicket.serializer(), ticket)
            }
            "/api/players/warp" -> needs("POST") ?: run {
                val r = parse(WarpRequest.serializer(), body)
                result(backend.warp(name(r.name), r.mapId, r.x, r.y, ACTOR))
            }
            "/api/players/give" -> needs("POST") ?: run {
                val r = parse(GiveRequest.serializer(), body)
                if (r.amount !in 1..MAX_GIVE) throw IllegalArgumentException("amount must be 1 to $MAX_GIVE")
                result(backend.give(name(r.name), r.itemId, r.amount, ACTOR))
            }
            "/api/content" -> needs("GET") ?: run {
                val col = query["collection"]?.takeIf { it.isNotBlank() }
                val entries = backend.contentList(col)
                if (query["full"] == "true" && col != null) {
                    val docs = entries.mapNotNull { entry -> backend.contentGet(entry.collection, entry.id)?.trim()?.takeIf { it.startsWith("{") } }
                    val payload = "[" + docs.joinToString(",") + "]"
                    AdminResponse(200, "application/json; charset=utf-8", payload.toByteArray(StandardCharsets.UTF_8), SECURITY_HEADERS)
                } else {
                    ok(ListSerializer(AdminContentEntry.serializer()), entries)
                }
            }
            "/api/inspect/player" -> needs("GET") ?: run {
                val player = backend.inspectPlayer(name(query["name"].orEmpty()))
                    ?: return error(404, "Player not found or offline.")
                ok(AdminPlayerDetail.serializer(), player)
            }
            "/api/inspect/map" -> needs("GET") ?: run {
                val mapId = query["mapId"]?.toIntOrNull() ?: throw IllegalArgumentException("a valid mapId query parameter is required")
                val ascii = query["ascii"] == "true"
                val summary = ascii || query["summary"] != "false"
                val map = backend.inspectMap(mapId, summary, ascii) ?: return error(404, "Map $mapId not found.")
                ok(AdminMapDetail.serializer(), map)
            }
            "/api/errors" -> needs("GET") ?: run {
                val limit = query["limit"]?.toIntOrNull()?.coerceIn(1, 200) ?: 50
                ok(ListSerializer(AdminErrorEntry.serializer()), backend.recentErrors(limit))
            }
            "/api/game-json" -> when (verb) {
                "GET" -> {
                    val json = backend.gameJsonGet() ?: return error(404, "game.json not found.")
                    AdminResponse(200, "application/json; charset=utf-8", json.toByteArray(StandardCharsets.UTF_8), SECURITY_HEADERS)
                }
                "PUT" -> {
                    if (body.isBlank()) throw IllegalArgumentException("a JSON document is required")
                    result(backend.gameJsonPut(body, ACTOR))
                }
                else -> error(405, "Use GET or PUT for /api/game-json")
            }
            "/api/schemas" -> needs("GET") ?: ok(ListSerializer(String.serializer()), backend.schemaList())
            "/api/modules" -> when (verb) {
                "GET" -> ok(AdminModulesResponse.serializer(), backend.modulesGet())
                "PUT" -> result(backend.modulesPut(parse(SetModulesRequest.serializer(), body).disabled, ACTOR))
                else -> error(405, "Use GET or PUT for /api/modules")
            }
            "/api/assets" -> needs("GET") ?: ok(AdminAssetListResponse.serializer(), backend.assetsList())
            "/api/assets/upload" -> needs("POST") ?: run {
                val r = parse(AssetUploadRequest.serializer(), body)
                result(backend.assetUploadPng(r.kind.trim(), r.assetId, r.pngBase64.trim(), ACTOR))
            }
            "/api/world/state" -> needs("GET") ?: ok(AdminWorldState.serializer(), backend.worldState())
            "/api/world/flag" -> needs("POST") ?: run {
                val r = parse(WorldFlagRequest.serializer(), body)
                result(backend.setWorldFlag(r.id.trim(), r.value, ACTOR))
            }
            "/api/world/text" -> when (verb) {
                "GET" -> ok(MapSerializer(String.serializer(), String.serializer()), backend.worldText(query["prefix"].orEmpty()))
                "PUT" -> {
                    val r = parse(WorldTextRequest.serializer(), body)
                    result(backend.setWorldText(r.key.trim(), r.value, ACTOR))
                }
                else -> error(405, "Use GET or PUT for /api/world/text")
            }
            "/api/world/advance-ticks" -> needs("POST") ?: run {
                val r = parse(AdvanceTicksRequest.serializer(), body)
                result(backend.advanceTicks(r.ticks, ACTOR))
            }
            "/api/world/weather" -> needs("POST") ?: run {
                val r = parse(WeatherOverrideRequest.serializer(), body)
                result(backend.setWeather(r.mapId, r.weather.trim(), ACTOR))
            }
            "/api/world/clock" -> needs("POST") ?: run {
                val r = parse(SetClockRequest.serializer(), body)
                result(backend.setClock(r.day, r.season?.trim(), r.timeOfDayPermille, ACTOR))
            }
            "/api/sim/snapshots" -> needs("GET") ?: ok(ListSerializer(AdminSnapshotInfo.serializer()), backend.listSnapshots())
            "/api/sim/snapshot" -> needs("POST") ?: run {
                val r = parse(SnapshotRequest.serializer(), body)
                result(backend.createSnapshot(r.name.trim(), ACTOR))
            }
            "/api/sim/restore" -> needs("POST") ?: run {
                val r = parse(SnapshotRequest.serializer(), body)
                result(backend.restoreSnapshot(r.name.trim(), ACTOR))
            }
            "/api/lua/eval" -> needs("POST") ?: run {
                val r = parse(LuaEvalRequest.serializer(), body)
                ok(AdminLuaEvalResult.serializer(), backend.evalLua(r.code, r.dryRun, ACTOR))
            }
            "/api/events/trace" -> needs("GET") ?: run {
                val eventId = query["eventId"]?.toIntOrNull()
                val player = query["player"]?.takeIf { it.isNotBlank() }?.take(MAX_NAME)
                val limit = query["limit"]?.toIntOrNull()?.coerceIn(1, 128) ?: 50
                ok(ListSerializer(AdminEventTraceEntry.serializer()), backend.eventTrace(eventId, player, limit))
            }
            "/api/maps/patch" -> needs("POST") ?: run {
                val r = parse(MapPatchRequest.serializer(), body)
                ok(AdminMapPatchResult.serializer(), backend.mapPatch(r.patch.toString(), r.dryRun, ACTOR))
            }
            "/api/maps/undo" -> needs("POST") ?: run {
                val r = parse(MapPatchUndoRequest.serializer(), body)
                ok(AdminMapPatchResult.serializer(), backend.mapPatchUndo(r.undoId.trim().take(MAX_NAME), r.dryRun, ACTOR))
            }
            "/api/lint/playability" -> needs("GET") ?: run {
                val report = backend.playability() ?: return error(404, "This server has no content to lint.")
                val minimum = when (query["severity"]?.lowercase()) {
                    "error" -> com.morgana.domain.validation.PlayabilitySeverity.ERROR
                    "info" -> com.morgana.domain.validation.PlayabilitySeverity.INFO
                    else -> com.morgana.domain.validation.PlayabilitySeverity.WARNING
                }
                ok(com.morgana.domain.validation.PlayabilityReport.serializer(), report.copy(issues = report.issues.filter { it.severity.ordinal <= minimum.ordinal }))
            }
            else -> when {
                path.startsWith("/api/schemas/") -> {
                    if (verb != "GET") return error(405, "Use GET for $path")
                    val name = path.removePrefix("/api/schemas/")
                    if (!name.matches(Regex("[a-z0-9_.-]{1,40}"))) throw IllegalArgumentException("Invalid schema name.")
                    val raw = backend.schemaGet(name) ?: return error(404, "Unknown schema '$name'.")
                    AdminResponse(200, "application/json; charset=utf-8", raw.toByteArray(Charsets.UTF_8), SECURITY_HEADERS)
                }
                path.startsWith("/api/assets/") -> {
                    if (verb != "GET") return error(405, "Use GET for $path")
                    val rel = path.removePrefix("/api/assets/")
                    if (rel.contains("..") || !rel.matches(Regex("[a-zA-Z0-9_./-]{1,120}"))) {
                        throw IllegalArgumentException("Invalid asset path.")
                    }
                    val bin = backend.assetFile(rel) ?: return error(404, "Asset '$rel' not found.")
                    AdminResponse(200, bin.contentType, bin.bytes, SECURITY_HEADERS)
                }
                path.startsWith("/api/content/") -> content(verb, path.removePrefix("/api/content/"), body, backend)
                else -> error(404, "Not found")
            }
        }
    }

    private fun lifecycleStatus(): AdminResponse {
        val lc = lifecycle ?: return ok(
            AdminLifecycleStatus.serializer(),
            AdminLifecycleStatus(running = backendProvider() != null, canControl = false)
        )
        val info = lc.currentInfo()
        return ok(
            AdminLifecycleStatus.serializer(),
            AdminLifecycleStatus(
                running = lc.isRunning(),
                canControl = true,
                gameName = info.gameName,
                portsSummary = formatPortsSummary(info),
                tcpPort = info.tcpPort,
                webSocketPort = info.webSocketPort,
                adminPort = info.adminPort,
                devLogin = info.devLogin
            )
        )
    }

    private fun lifecycleSave(): AdminResponse {
        val lc = lifecycle ?: return error(400, "Server lifecycle control is not available.")
        if (!lc.isRunning()) return error(400, "Server is stopped.")
        val saved = lc.saveWorld()
        return result(AdminResult(saved, if (saved) "Saved server state." else "Save failed."))
    }

    private fun lifecycleStop(): AdminResponse {
        val lc = lifecycle ?: return error(400, "Server lifecycle control is not available.")
        if (!lc.isRunning()) return result(AdminResult(true, "Server is already stopped."))
        lc.stopServer()
        logBuffer?.append("INFO", "Workbench", "Server stopped via Admin Workbench.")
        return result(AdminResult(true, "Server stopped."))
    }

    private fun lifecycleStart(): AdminResponse {
        val lc = lifecycle ?: return error(400, "Server lifecycle control is not available.")
        if (lc.isRunning()) return result(AdminResult(true, "Server is already running."))
        val info = lc.startServer()
        val msg = "Server started (${formatPortsSummary(info)})."
        logBuffer?.append("INFO", "Workbench", "$msg via Admin Workbench.")
        return result(AdminResult(true, msg))
    }

    private fun lifecycleRestart(): AdminResponse {
        val lc = lifecycle ?: return error(400, "Server lifecycle control is not available.")
        if (lc.isRunning()) lc.stopServer()
        val info = lc.startServer()
        val msg = "Server restarted (${formatPortsSummary(info)})."
        logBuffer?.append("INFO", "Workbench", "$msg via Admin Workbench.")
        return result(AdminResult(true, msg))
    }

    private fun logsGet(query: Map<String, String>): AdminResponse {
        val buf = logBuffer ?: return ok(AdminLogsResponse.serializer(), AdminLogsResponse(false, 0L, emptyList()))
        val level = query["level"]?.trim()?.ifEmpty { "ALL" } ?: "ALL"
        val filter = query["filter"] ?: ""
        val limit = query["limit"]?.toIntOrNull()?.coerceIn(1, MAX_LOG_LIMIT) ?: DEFAULT_LOG_LIMIT
        val entries = buf.snapshot(minLevel = level, filter = filter).takeLast(limit).map {
            AdminLogEntry(it.timestampMillis, it.level, it.logger, it.message)
        }
        return ok(AdminLogsResponse.serializer(), AdminLogsResponse(true, buf.latestVersion(), entries))
    }

    private fun logsClear(): AdminResponse {
        val buf = logBuffer ?: return error(400, "Log buffer is not attached.")
        buf.clear()
        return result(AdminResult(true, "Logs cleared."))
    }

    private fun consoleExec(body: String): AdminResponse {
        val cmd = parse(ConsoleCommandRequest.serializer(), body).command.trim()
        if (cmd.isEmpty()) throw IllegalArgumentException("a command is required")
        if (cmd.length > MAX_CONSOLE_COMMAND) throw IllegalArgumentException("the command is too long (max $MAX_CONSOLE_COMMAND characters)")
        logBuffer?.append("INFO", "Console", "> $cmd")

        if (cmd.equals("start", ignoreCase = true)) {
            val lc = lifecycle
            val resp = when {
                lc == null -> AdminConsoleResponse(false, listOf("Lifecycle control is not available."))
                lc.isRunning() -> AdminConsoleResponse(true, listOf("Server is already running."))
                else -> {
                    val info = lc.startServer()
                    AdminConsoleResponse(true, listOf("Server started (${formatPortsSummary(info)})."))
                }
            }
            resp.lines.forEach { logBuffer?.append(if (resp.ok) "INFO" else "WARN", "Console", it) }
            return ok(AdminConsoleResponse.serializer(), resp)
        }
        if (cmd.equals("restart", ignoreCase = true)) {
            val lc = lifecycle
            val resp = if (lc == null) {
                AdminConsoleResponse(false, listOf("Lifecycle control is not available."))
            } else {
                if (lc.isRunning()) lc.stopServer()
                val info = lc.startServer()
                AdminConsoleResponse(true, listOf("Server restarted (${formatPortsSummary(info)})."))
            }
            resp.lines.forEach { logBuffer?.append(if (resp.ok) "INFO" else "WARN", "Console", it) }
            return ok(AdminConsoleResponse.serializer(), resp)
        }

        val activeBackend = backendProvider()
        if (activeBackend == null) {
            val resp = if (cmd.equals("help", ignoreCase = true) || cmd == "?") {
                AdminConsoleResponse(true, listOf("Server is stopped. Available commands: start, restart, help."))
            } else {
                AdminConsoleResponse(false, listOf("Server is stopped. Type 'start' or click Start Server."))
            }
            resp.lines.forEach { logBuffer?.append(if (resp.ok) "INFO" else "WARN", "Console", it) }
            return ok(AdminConsoleResponse.serializer(), resp)
        }

        val out = ServerConsoleCommands(
            backend = activeBackend,
            onSave = { lifecycle?.saveWorld() },
            onStop = { lifecycle?.stopServer() },
            onRestart = lifecycle?.let { lc ->
                {
                    if (lc.isRunning()) lc.stopServer()
                    lc.startServer()
                }
            },
            actor = ACTOR
        ).execute(cmd)
        val level = if (out.ok) "INFO" else "WARN"
        out.lines.forEach { logBuffer?.append(level, "Console", it) }
        return ok(AdminConsoleResponse.serializer(), AdminConsoleResponse(out.ok, out.lines))
    }

    /** `/api/content/<collection>/<id>`: read or write one document. The collection and id are checked before they touch a file name. */
    private fun content(verb: String, rest: String, body: String, backend: AdminBackend): AdminResponse {
        val parts = rest.split('/')
        val id = parts.getOrNull(1)?.toIntOrNull()
        if (parts.size != 2 || id == null || id <= 0 || !parts[0].matches(Regex("[a-z_]{1,24}"))) throw IllegalArgumentException("use /api/content/<collection>/<id>")
        return when (verb) {
            "GET" -> {
                val json = backend.contentGet(parts[0], id) ?: return error(404, "No such document.")
                AdminResponse(200, "application/json; charset=utf-8", json.toByteArray(StandardCharsets.UTF_8), SECURITY_HEADERS)
            }
            "PUT" -> {
                if (body.isBlank()) throw IllegalArgumentException("a JSON document is required")
                result(backend.contentPut(parts[0], id, body, ACTOR))
            }
            "DELETE" -> result(backend.contentDelete(parts[0], id, ACTOR))
            else -> error(405, "Use GET, PUT or DELETE for /api/content/${parts[0]}/$id")
        }
    }

    private fun name(raw: String): String {
        val n = raw.trim()
        if (n.isEmpty()) throw IllegalArgumentException("a player name is required")
        if (n.length > MAX_NAME) throw IllegalArgumentException("that player name is too long")
        return n
    }

    private fun reason(raw: String, allowBlank: Boolean = true): String {
        val r = raw.trim()
        if (!allowBlank && r.isEmpty()) throw IllegalArgumentException("a reason is required")
        return r.take(ModerationService.MAX_REASON)
    }

    private fun <T> parse(serializer: KSerializer<T>, body: String): T = JSON.decodeFromString(serializer, body.ifBlank { "{}" })

    private fun <T> ok(serializer: KSerializer<T>, value: T): AdminResponse =
        AdminResponse(200, "application/json; charset=utf-8", JSON.encodeToString(serializer, value).toByteArray(StandardCharsets.UTF_8), SECURITY_HEADERS)

    private fun result(r: AdminResult): AdminResponse =
        if (r.ok) ok(AdminResult.serializer(), r) else error(400, r.message)

    private fun error(status: Int, message: String): AdminResponse =
        AdminResponse(status, "application/json; charset=utf-8", JSON.encodeToString(AdminError.serializer(), AdminError(message)).toByteArray(StandardCharsets.UTF_8), SECURITY_HEADERS)

    /** Constant-time comparison, so response timing never reveals how much of a guess was right. */
    private fun tokenMatches(header: String?): Boolean {
        val given = header?.takeIf { it.startsWith("Bearer ", ignoreCase = true) }?.substring(7)?.trim() ?: return false
        return MessageDigest.isEqual(given.toByteArray(StandardCharsets.UTF_8), tokenBytes)
    }

    @Synchronized
    private fun tooManyFailures(remote: String): Boolean {
        val now = clock()
        val q = failures[remote] ?: return false
        while (q.isNotEmpty() && now - q.first() > WINDOW_MS) q.removeFirst()
        if (q.isEmpty()) failures.remove(remote)
        return q.size >= MAX_AUTH_FAILURES
    }

    @Synchronized
    private fun recordFailure(remote: String) {
        if (failures.size > MAX_TRACKED_ADDRESSES) failures.clear()
        failures.getOrPut(remote) { ArrayDeque() }.addLast(clock())
    }

    companion object {
        /** The name the audit log shows for actions taken through the panel or API. */
        const val ACTOR = "web-admin"
        const val MAX_BODY = 8 * 1024

        /** Content documents (a 240 x 240 map is a few MB) get a larger limit than every other request. */
        const val MAX_CONTENT_BODY = 8 * 1024 * 1024
        const val MAX_PASSWORD = 128
        const val MAX_GIVE = 9999
        const val MAX_NAME = 32
        const val MAX_MESSAGE = 300
        const val MAX_CONSOLE_COMMAND = 500
        const val DEFAULT_LOG_LIMIT = 300
        const val MAX_LOG_LIMIT = 2000
        const val DEFAULT_AUDIT = 50
        const val MAX_AUDIT = 500
        const val MAX_AUTH_FAILURES = 10
        private const val WINDOW_MS = 60_000L
        private const val MAX_TRACKED_ADDRESSES = 1000

        private val JSON = Json { ignoreUnknownKeys = true; encodeDefaults = true }

        /** Nothing in the panel may load from, or send to, anywhere but this server. */
        private const val PANEL_CSP = "default-src 'none'; script-src 'self'; style-src 'self'; connect-src 'self'; img-src 'self' data: blob:; media-src 'self' blob:; base-uri 'none'; form-action 'none'; frame-ancestors 'none'"

        private val SECURITY_HEADERS = mapOf(
            "Cache-Control" to "no-store",
            "X-Content-Type-Options" to "nosniff",
            "X-Frame-Options" to "DENY",
            "Referrer-Policy" to "no-referrer"
        )

        private val PANEL_FILES = mapOf(
            "/" to ("index.html" to "text/html; charset=utf-8"),
            "/index.html" to ("index.html" to "text/html; charset=utf-8"),
            "/app-studio-schema.js" to ("app-studio-schema.js" to "text/javascript; charset=utf-8"),
            "/app-studio-visuals.js" to ("app-studio-visuals.js" to "text/javascript; charset=utf-8"),
            "/app-studio.js" to ("app-studio.js" to "text/javascript; charset=utf-8"),
            "/app-world.js" to ("app-world.js" to "text/javascript; charset=utf-8"),
            "/app-world-atlas.js" to ("app-world-atlas.js" to "text/javascript; charset=utf-8"),
            "/app-workbench-tools.js" to ("app-workbench-tools.js" to "text/javascript; charset=utf-8"),
            "/app.js" to ("app.js" to "text/javascript; charset=utf-8"),
            "/admin.css" to ("admin.css" to "text/css; charset=utf-8")
        )

        fun classpathResource(name: String): ByteArray? =
            AdminApi::class.java.getResourceAsStream("/admin/$name")?.use { it.readBytes() }

        fun parseQuery(raw: String): Map<String, String> =
            raw.split('&').filter { it.contains('=') }.associate { pair ->
                val key = pair.substringBefore('=')
                val value = pair.substringAfter('=')
                fun dec(s: String) = try { java.net.URLDecoder.decode(s, StandardCharsets.UTF_8) } catch (_: Exception) { s }
                dec(key) to dec(value)
            }
    }
}
