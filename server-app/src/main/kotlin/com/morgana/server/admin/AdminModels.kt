package com.morgana.server.admin

import kotlinx.serialization.Serializable

/** The result of an admin action: [ok] false means nothing was changed and [message] says why. */
@Serializable
data class AdminResult(val ok: Boolean, val message: String)

/** A player who is online right now. */
@Serializable
data class AdminPlayer(
    val characterId: String,
    val name: String,
    val accountId: String,
    val level: Int,
    val mapId: Int,
    val tileX: Int,
    val tileY: Int,
    val access: String
)

/** One sample of how busy the server was. */
@Serializable
data class AdminMetricSample(val atMillis: Long, val players: Int, val tickAvgMs: Double)

/** The server at a glance. */
@Serializable
data class AdminStatus(
    val serverTick: Long,
    val uptimeSeconds: Long,
    val playersOnline: Int,
    val accounts: Int,
    val characters: Int,
    val maps: Int,
    val tickAvgMs: Double,
    val tickMaxMs: Double,
    val heapUsedMb: Long,
    val heapMaxMb: Long,
    val protocolVersion: Int,
    val disabledModules: List<String>,
    val openReports: Int,
    val activeBans: Int,
    val activeMutes: Int
)

/** An account, without its password hash. */
@Serializable
data class AdminAccount(val id: String, val username: String, val access: String, val characters: Int, val banned: Boolean)

/** A stored character (online or not). */
@Serializable
data class AdminCharacter(val id: String, val name: String, val accountId: String, val classId: Int, val level: Int, val mapId: Int, val tileX: Int, val tileY: Int, val online: Boolean)

/** One content document's address, for listing. */
@Serializable
data class AdminContentEntry(val collection: String, val id: Int, val file: String)

/** A ticket for [AdminResult]-style answers that carry a value. */
@Serializable
data class AdminTicket(val ticket: String, val username: String, val expiresInSeconds: Long)

/** Request bodies. Every field has a default so a missing one is reported by the API, not by the JSON parser. */
@Serializable data class NameRequest(val name: String = "", val reason: String = "")
@Serializable data class SanctionRequest(val name: String = "", val duration: String = "", val reason: String = "")
@Serializable data class CloseReportRequest(val id: Int = 0, val note: String = "")
@Serializable data class BroadcastRequest(val message: String = "")
@Serializable data class CreateAccountRequest(val username: String = "", val password: String = "")
@Serializable data class SetAccessRequest(val username: String = "", val access: String = "")
@Serializable data class CreateCharacterRequest(val account: String = "", val name: String = "", val classId: Int = 0, val spriteId: Int = 0)
@Serializable data class TicketRequest(val username: String = "", val ttlSeconds: Long = 600)
@Serializable data class WarpRequest(val name: String = "", val mapId: Int = 0, val x: Int = 0, val y: Int = 0)
@Serializable data class GiveRequest(val name: String = "", val itemId: Int = 0, val amount: Int = 1)
@Serializable data class WorldFlagRequest(val id: String = "", val value: Boolean = true)
@Serializable data class WorldTextRequest(val key: String = "", val value: String = "")
@Serializable data class AdvanceTicksRequest(val ticks: Int = 0)
@Serializable data class WeatherOverrideRequest(val mapId: Int = 0, val weather: String = "")
@Serializable data class SetClockRequest(val day: Long? = null, val season: String? = null, val timeOfDayPermille: Int? = null)
@Serializable data class SnapshotRequest(val name: String = "")
@Serializable data class AdminSnapshotInfo(val name: String, val worldTick: Long, val capturedAtMs: Long)
/** A map patch (roadmap M7) and whether only to preview it. [patch] is a [com.morgana.domain.map.MapPatch] as JSON (`_type` tags). */
@Serializable data class MapPatchRequest(val patch: kotlinx.serialization.json.JsonElement = kotlinx.serialization.json.JsonNull, val dryRun: Boolean = true)
@Serializable data class MapPatchUndoRequest(val undoId: String = "", val dryRun: Boolean = false)

/**
 * What a map patch did or would do: the area changed on each map, problems that stopped steps, content validation errors,
 * playability findings the patch adds or removes, an ASCII picture of each changed area afterwards, and the id to undo it.
 */
@Serializable data class AdminMapPatchResult(
    val ok: Boolean,
    val applied: Boolean,
    val dryRun: Boolean,
    val message: String,
    val changed: List<com.morgana.domain.map.MapPatchBounds> = emptyList(),
    val problems: List<String> = emptyList(),
    val validationErrors: List<String> = emptyList(),
    val newIssues: List<com.morgana.domain.validation.PlayabilityIssue> = emptyList(),
    val resolvedIssues: List<com.morgana.domain.validation.PlayabilityIssue> = emptyList(),
    val preview: Map<String, List<String>> = emptyMap(),
    val undoId: String = ""
)

@Serializable data class LuaEvalRequest(val code: String = "", val dryRun: Boolean = true)
@Serializable data class AdminLuaEvalResult(
    val ok: Boolean,
    val dryRun: Boolean = true,
    val effects: List<String> = emptyList(),
    val instructionsUsed: Int = 0,
    val returnValue: String = "",
    val error: String = ""
)

@Serializable
data class AdminWorldState(
    val worldTick: Long,
    val clockText: String = "",
    val day: Long = 0L,
    val dayOfSeason: Int = 0,
    val season: String = "",
    val year: Long = 0L,
    val timeOfDayPermille: Int = 0,
    val phase: String = "",
    val flags: Map<String, Boolean> = emptyMap(),
    val worldTextCount: Int = 0
)

/** The error body for every refused request. */
@Serializable
data class AdminError(val error: String)

@Serializable data class AdminItemStack(val slot: Int, val itemId: Int, val amount: Int)

@Serializable
data class AdminPlayerDetail(
    val name: String,
    val account: String,
    val online: Boolean,
    val mapId: Int,
    val x: Int,
    val y: Int,
    val level: Int,
    val vitals: Map<String, Int>,
    val maxVitals: Map<String, Int>,
    val bag: List<AdminItemStack>,
    val equipment: Map<String, Int>,
    val quests: Map<String, String>,
    val variables: Map<String, Int>
)

@Serializable data class AdminMapEntity(val id: String, val name: String, val x: Int, val y: Int)
@Serializable data class AdminMapNpc(val instanceId: String, val npcId: Int, val name: String, val x: Int, val y: Int, val hp: Int, val maxHp: Int)
@Serializable data class AdminMapObject(val id: String, val kind: String, val x: Int, val y: Int, val hp: Int, val maxHp: Int, val data: Map<String, String>)
@Serializable data class AdminMapDrop(val id: String, val itemId: Int, val amount: Int, val x: Int, val y: Int)
@Serializable data class AdminMapRegion(val id: String, val name: String, val x: Int, val y: Int, val width: Int, val height: Int, val tags: List<String> = emptyList())
@Serializable data class AdminEventTraceEntry(
    val tick: Long,
    val eventId: Int,
    val eventName: String,
    val playerId: String,
    val trigger: String,
    val pageChosen: Int,
    val conditionChecks: List<String> = emptyList(),
    val commandsRun: List<String> = emptyList()
)

@Serializable
data class AdminMapDetail(
    val mapId: Int,
    val name: String,
    val width: Int,
    val height: Int,
    val players: List<AdminMapEntity>,
    val npcs: List<AdminMapNpc>,
    val objects: List<AdminMapObject>,
    val drops: List<AdminMapDrop>,
    val regions: List<AdminMapRegion> = emptyList(),
    /** Landmarks, open areas, build sites, routes and (when asked) an ASCII picture (roadmap M6); null unless asked for. */
    val summary: com.morgana.domain.map.MapSummary? = null
)

@Serializable
data class AdminErrorEntry(val atMillis: Long, val source: String, val message: String)

@Serializable
data class AdminProfileSection(
    val name: String,
    val count: Long,
    val avgUs: Double,
    val p95Us: Double,
    val maxUs: Double,
    val lastUs: Double
)

@Serializable
data class AdminMapPopulation(
    val mapId: Int,
    val name: String,
    val players: Int,
    val npcs: Int,
    val worldObjects: Int,
    val groundItems: Int
)

@Serializable
data class AdminProfileReport(
    val tickCount: Long,
    val sections: List<AdminProfileSection>,
    val maps: List<AdminMapPopulation>
)

/** One response of [AdminApi]: status code, media type and body, ready to be written to the socket. */
class AdminResponse(val status: Int, val contentType: String, val body: ByteArray, val headers: Map<String, String> = emptyMap())

/** One captured log line exposed to the Workbench console tab. */
@Serializable
data class AdminLogEntry(
    val timestampMillis: Long,
    val level: String,
    val logger: String,
    val message: String
)

/** Snapshot of recent server logs plus a monotonic [version] for cheap polling. */
@Serializable
data class AdminLogsResponse(
    val available: Boolean,
    val version: Long,
    val entries: List<AdminLogEntry>
)

/** Request body for `POST /api/console`. */
@Serializable
data class ConsoleCommandRequest(val command: String = "")

/** Result of executing one operator console command via `POST /api/console`. */
@Serializable
data class AdminConsoleResponse(
    val ok: Boolean,
    val lines: List<String>
)

/** Current supervisor lifecycle state reported by `GET /api/lifecycle`. */
@Serializable
data class AdminLifecycleStatus(
    val running: Boolean,
    val canControl: Boolean,
    val gameName: String = "",
    val portsSummary: String = "",
    val tcpPort: Int = 0,
    val webSocketPort: Int? = null,
    val adminPort: Int? = null,
    val devLogin: Boolean = false
)

/** One optional gameplay system exposed by `GET /api/modules`. */
@Serializable
data class AdminModuleDescriptor(
    val id: String,
    val displayName: String,
    val description: String = "",
    val enabled: Boolean = true,
    val builtIn: Boolean = true,
    val tags: List<String> = emptyList(),
    val requires: List<String> = emptyList()
)

/** Full list of optional systems and genre titles returned by `GET /api/modules`. */
@Serializable
data class AdminModulesResponse(
    val modules: List<AdminModuleDescriptor> = emptyList(),
    val genreTitles: Map<String, String> = emptyMap()
)

/** Request body for `PUT /api/modules`. */
@Serializable
data class SetModulesRequest(val disabled: List<String> = emptyList())

/** One game art/audio file reported by `GET /api/assets`. */
@Serializable
data class AdminAssetEntry(
    val path: String,
    val kind: String,
    val sizeBytes: Long,
    val sha256: String
)

/** Asset manifest listing and scan errors returned by `GET /api/assets`. */
@Serializable
data class AdminAssetListResponse(
    val assets: List<AdminAssetEntry> = emptyList(),
    val errors: List<String> = emptyList()
)

/** Request body for `POST /api/assets/upload`. */
@Serializable
data class AssetUploadRequest(
    val kind: String = "",
    val assetId: Int = 0,
    val pngBase64: String = ""
)

/** Binary response returned by [AdminBackend.assetFile]. */
class AdminBinaryResponse(val contentType: String, val bytes: ByteArray)
