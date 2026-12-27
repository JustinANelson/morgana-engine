package com.morgana.server.admin

import com.morgana.server.moderation.AuditEntry
import com.morgana.server.moderation.Report
import com.morgana.server.moderation.Sanction
import com.morgana.server.moderation.SanctionKind

/**
 * What the admin API needs from the running server. [com.morgana.server.MorganaWorldCoordinator] implements it; tests use a
 * fake, so the API's routing, validation and authentication are tested without a game world or a socket.
 * Every method may be called from any thread.
 */
interface AdminBackend {
    fun status(): AdminStatus
    fun metrics(): List<AdminMetricSample>
    fun players(): List<AdminPlayer>

    /** [actor] is who the audit log names (always the web panel's own name). */
    fun kick(name: String, reason: String, actor: String): AdminResult

    /** [durationMillis] 0 means permanent. */
    fun sanction(kind: SanctionKind, name: String, durationMillis: Long, reason: String, actor: String): AdminResult
    fun lift(kind: SanctionKind, name: String, actor: String): AdminResult
    fun sanctions(kind: SanctionKind): List<Sanction>
    fun openReports(): List<Report>
    fun closeReport(id: Int, note: String, actor: String): AdminResult
    fun audit(name: String?, limit: Int): List<AuditEntry>
    fun reloadContent(actor: String): AdminResult
    fun broadcast(message: String, actor: String): AdminResult

    fun accounts(): List<AdminAccount>
    fun createAccount(username: String, password: String, actor: String): AdminResult
    fun deleteAccount(username: String, actor: String): AdminResult = AdminResult(false, "Account deletion is not supported.")
    fun resetPassword(username: String, newPassword: String, actor: String): AdminResult = AdminResult(false, "Password reset is not supported.")
    fun setAccess(username: String, access: String, actor: String): AdminResult
    fun characters(account: String?): List<AdminCharacter>
    fun createCharacter(account: String, name: String, classId: Int, spriteId: Int, actor: String): AdminResult
    fun deleteCharacter(name: String, actor: String): AdminResult = AdminResult(false, "Character deletion is not supported.")

    /** A one-time login ticket for [username] (null when dev login is off), see [com.morgana.server.DevTickets]. */
    fun mintTicket(username: String, ttlSeconds: Long, actor: String): AdminTicket?
    fun warp(name: String, mapId: Int, x: Int, y: Int, actor: String): AdminResult
    fun give(name: String, itemId: Int, amount: Int, actor: String): AdminResult

    fun contentList(collection: String?): List<AdminContentEntry>

    /** The raw JSON of one document, or null when there is none. */
    fun contentGet(collection: String, id: Int): String?

    /** Validates [json] as a document, writes it, hot-reloads it, and puts the old file back if the reload refuses it. */
    fun contentPut(collection: String, id: Int, json: String, actor: String): AdminResult

    /** Deletes a content document if removing it leaves the world valid; otherwise restores the file. */
    fun contentDelete(collection: String, id: Int, actor: String): AdminResult = AdminResult(false, "Content deletion is not supported.")

    /** Lists built-in optional modules, their enabled state, and genre titles. */
    fun modulesGet(): AdminModulesResponse = AdminModulesResponse()

    /** Persists disabled built-in module keys to `server.json` and applies them live. */
    fun modulesPut(disabled: List<String>, actor: String): AdminResult = AdminResult(false, "Module configuration is not supported.")

    /** Lists validated game art/audio assets and any scan errors. */
    fun assetsList(): AdminAssetListResponse = AdminAssetListResponse()

    /** Reads a validated game asset file by manifest-relative path (e.g. `icons/1.png`). */
    fun assetFile(path: String): AdminBinaryResponse? = null

    /** Validates, writes, and live-broadcasts an uploaded PNG asset. */
    fun assetUploadPng(kind: String, assetId: Int, pngBase64: String, actor: String): AdminResult = AdminResult(false, "Asset upload is not supported.")

    fun inspectPlayer(name: String): AdminPlayerDetail? = null
    fun inspectMap(mapId: Int, summary: Boolean = false, ascii: Boolean = false): AdminMapDetail? = null
    fun recentErrors(limit: Int): List<AdminErrorEntry> = emptyList()

    fun gameJsonGet(): String? = null
    fun gameJsonPut(json: String, actor: String): AdminResult = AdminResult(false, "game.json editing is not supported.")

    fun profile(): AdminProfileReport = AdminProfileReport(0L, emptyList(), emptyList())

    fun schemaList(): List<String> = emptyList()
    fun schemaGet(name: String): String? = null

    fun worldState(): AdminWorldState = AdminWorldState(0L)
    fun setWorldFlag(id: String, value: Boolean, actor: String): AdminResult = AdminResult(false, "World flags are not supported.")
    fun worldText(prefix: String = ""): Map<String, String> = emptyMap()
    fun setWorldText(key: String, value: String, actor: String): AdminResult = AdminResult(false, "World text editing is not supported.")
    fun advanceTicks(ticks: Int, actor: String): AdminResult = AdminResult(false, "Clock advance is not supported.")
    fun listSnapshots(): List<AdminSnapshotInfo> = emptyList()
    fun createSnapshot(name: String, actor: String): AdminResult = AdminResult(false, "Snapshots are not supported.")
    fun restoreSnapshot(name: String, actor: String): AdminResult = AdminResult(false, "Snapshots are not supported.")
    fun setWeather(mapId: Int, weather: String, actor: String): AdminResult = AdminResult(false, "Weather override is not supported.")
    fun setClock(day: Long?, season: String?, timeOfDayPermille: Int?, actor: String): AdminResult = AdminResult(false, "Clock override is not supported.")
    fun evalLua(code: String, dryRun: Boolean, actor: String): AdminLuaEvalResult = AdminLuaEvalResult(false, dryRun, error = "Lua eval is not supported.")
    fun eventTrace(eventId: Int? = null, player: String? = null, limit: Int = 50): List<AdminEventTraceEntry> = emptyList()
    /** The playability lint over the live content (roadmap M5); null when the backend has no content. */
    fun playability(): com.morgana.domain.validation.PlayabilityReport? = null
    /** Previews or applies a map patch (roadmap M7). */
    fun mapPatch(patchJson: String, dryRun: Boolean, actor: String): AdminMapPatchResult = AdminMapPatchResult(false, false, dryRun, "Map patches are not supported.")
    /** Reverts the most recent applied map patch [undoId]. */
    fun mapPatchUndo(undoId: String, dryRun: Boolean, actor: String): AdminMapPatchResult = AdminMapPatchResult(false, false, dryRun, "Map patches are not supported.")
}
