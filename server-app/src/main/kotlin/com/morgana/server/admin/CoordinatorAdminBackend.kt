package com.morgana.server.admin

import com.morgana.domain.validation.ContentCollection
import com.morgana.persistence.ContentSchemaExporter
import com.morgana.server.MorganaWorldCoordinator
import com.morgana.server.adminAccounts
import com.morgana.server.adminAssetFile
import com.morgana.server.adminAssetUploadPng
import com.morgana.server.adminAssetsList
import com.morgana.server.adminAdvanceTicks
import com.morgana.server.adminBroadcast
import com.morgana.server.adminCharacters
import com.morgana.server.adminContentDelete
import com.morgana.server.adminContentGet
import com.morgana.server.adminContentList
import com.morgana.server.adminContentPut
import com.morgana.server.adminCreateAccount
import com.morgana.server.adminCreateCharacter
import com.morgana.server.adminCreateSnapshot
import com.morgana.server.adminDeleteAccount
import com.morgana.server.adminDeleteCharacter
import com.morgana.server.adminEvalLua
import com.morgana.server.adminEventTrace
import com.morgana.server.adminGameJsonGet
import com.morgana.server.adminGameJsonPut
import com.morgana.server.adminGive
import com.morgana.server.adminInspectMap
import com.morgana.server.adminInspectPlayer
import com.morgana.server.adminKick
import com.morgana.server.adminLift
import com.morgana.server.adminListSnapshots
import com.morgana.server.adminMapPatch
import com.morgana.server.adminMapPatchUndo
import com.morgana.server.adminMetrics
import com.morgana.server.adminMintTicket
import com.morgana.server.adminModulesGet
import com.morgana.server.adminModulesPut
import com.morgana.server.adminPlayability
import com.morgana.server.adminPlayers
import com.morgana.server.adminProfile
import com.morgana.server.adminRecentErrors
import com.morgana.server.adminReload
import com.morgana.server.adminResetPassword
import com.morgana.server.adminRestoreSnapshot
import com.morgana.server.adminSanction
import com.morgana.server.adminSetAccess
import com.morgana.server.adminSetClock
import com.morgana.server.adminSetWeather
import com.morgana.server.adminSetWorldFlag
import com.morgana.server.adminSetWorldText
import com.morgana.server.adminStatus
import com.morgana.server.adminWarp
import com.morgana.server.adminWorldState
import com.morgana.server.adminWorldText
import kotlinx.serialization.encodeToString
import kotlinx.serialization.json.Json
import com.morgana.server.moderation.AuditEntry
import com.morgana.server.moderation.Report
import com.morgana.server.moderation.Sanction
import com.morgana.server.moderation.SanctionKind

/** The running world as [AdminApi] sees it: every call is a thin hop to the coordinator's own admin operations. */
class CoordinatorAdminBackend(private val coordinator: MorganaWorldCoordinator) : AdminBackend {
    override fun status() = coordinator.adminStatus()
    override fun metrics() = coordinator.adminMetrics()
    override fun players() = coordinator.adminPlayers()
    override fun kick(name: String, reason: String, actor: String) = coordinator.adminKick(name, reason, actor)
    override fun sanction(kind: SanctionKind, name: String, durationMillis: Long, reason: String, actor: String) =
        coordinator.adminSanction(kind, name, durationMillis, reason, actor)
    override fun lift(kind: SanctionKind, name: String, actor: String) = coordinator.adminLift(kind, name, actor)
    override fun sanctions(kind: SanctionKind): List<Sanction> = coordinator.moderation.activeList(kind)
    override fun openReports(): List<Report> = coordinator.moderation.openReports()
    override fun closeReport(id: Int, note: String, actor: String): AdminResult {
        val closed = coordinator.moderation.closeReport(id, actor, note)
        return if (closed == null) AdminResult(false, "No open report #$id.") else AdminResult(true, "Closed report #$id.")
    }
    override fun audit(name: String?, limit: Int): List<AuditEntry> = coordinator.moderation.recentAudit(name, limit)
    override fun reloadContent(actor: String) = coordinator.adminReload(actor)
    override fun broadcast(message: String, actor: String) = coordinator.adminBroadcast(message, actor)
    override fun accounts() = coordinator.adminAccounts()
    override fun createAccount(username: String, password: String, actor: String) = coordinator.adminCreateAccount(username, password, actor)
    override fun deleteAccount(username: String, actor: String) = coordinator.adminDeleteAccount(username, actor)
    override fun resetPassword(username: String, newPassword: String, actor: String) = coordinator.adminResetPassword(username, newPassword, actor)
    override fun setAccess(username: String, access: String, actor: String) = coordinator.adminSetAccess(username, access, actor)
    override fun characters(account: String?) = coordinator.adminCharacters(account)
    override fun createCharacter(account: String, name: String, classId: Int, spriteId: Int, actor: String) =
        coordinator.adminCreateCharacter(account, name, classId, spriteId, actor)
    override fun deleteCharacter(name: String, actor: String) = coordinator.adminDeleteCharacter(name, actor)
    override fun mintTicket(username: String, ttlSeconds: Long, actor: String) = coordinator.adminMintTicket(username, ttlSeconds, actor)
    override fun warp(name: String, mapId: Int, x: Int, y: Int, actor: String) = coordinator.adminWarp(name, mapId, x, y, actor)
    override fun give(name: String, itemId: Int, amount: Int, actor: String) = coordinator.adminGive(name, itemId, amount, actor)
    override fun contentList(collection: String?) = coordinator.adminContentList(collection)
    override fun contentGet(collection: String, id: Int) = coordinator.adminContentGet(collection, id)
    override fun contentPut(collection: String, id: Int, json: String, actor: String) = coordinator.adminContentPut(collection, id, json, actor)
    override fun contentDelete(collection: String, id: Int, actor: String) = coordinator.adminContentDelete(collection, id, actor)
    override fun modulesGet() = coordinator.adminModulesGet()
    override fun modulesPut(disabled: List<String>, actor: String) = coordinator.adminModulesPut(disabled, actor)
    override fun assetsList() = coordinator.adminAssetsList()
    override fun assetFile(path: String) = coordinator.adminAssetFile(path)
    override fun assetUploadPng(kind: String, assetId: Int, pngBase64: String, actor: String) = coordinator.adminAssetUploadPng(kind, assetId, pngBase64, actor)
    override fun inspectPlayer(name: String) = coordinator.adminInspectPlayer(name)
    override fun inspectMap(mapId: Int, summary: Boolean, ascii: Boolean) = coordinator.adminInspectMap(mapId, summary, ascii)
    override fun recentErrors(limit: Int) = coordinator.adminRecentErrors(limit)
    override fun gameJsonGet() = coordinator.adminGameJsonGet()
    override fun gameJsonPut(json: String, actor: String) = coordinator.adminGameJsonPut(json, actor)
    override fun profile() = coordinator.adminProfile()

    override fun schemaList(): List<String> =
        listOf("game") + ContentCollection.entries.map { it.directoryName }

    override fun worldState() = coordinator.adminWorldState()
    override fun setWorldFlag(id: String, value: Boolean, actor: String) = coordinator.adminSetWorldFlag(id, value, actor)
    override fun worldText(prefix: String) = coordinator.adminWorldText(prefix)
    override fun setWorldText(key: String, value: String, actor: String) = coordinator.adminSetWorldText(key, value, actor)
    override fun advanceTicks(ticks: Int, actor: String) = coordinator.adminAdvanceTicks(ticks, actor)
    override fun listSnapshots() = coordinator.adminListSnapshots()
    override fun createSnapshot(name: String, actor: String) = coordinator.adminCreateSnapshot(name, actor)
    override fun restoreSnapshot(name: String, actor: String) = coordinator.adminRestoreSnapshot(name, actor)
    override fun setWeather(mapId: Int, weather: String, actor: String) = coordinator.adminSetWeather(mapId, weather, actor)
    override fun setClock(day: Long?, season: String?, timeOfDayPermille: Int?, actor: String) = coordinator.adminSetClock(day, season, timeOfDayPermille, actor)
    override fun evalLua(code: String, dryRun: Boolean, actor: String) = coordinator.adminEvalLua(code, dryRun, actor)
    override fun eventTrace(eventId: Int?, player: String?, limit: Int) = coordinator.adminEventTrace(eventId, player, limit)
    override fun playability() = coordinator.adminPlayability()
    override fun mapPatch(patchJson: String, dryRun: Boolean, actor: String) = coordinator.adminMapPatch(patchJson, dryRun, actor)
    override fun mapPatchUndo(undoId: String, dryRun: Boolean, actor: String) = coordinator.adminMapPatchUndo(undoId, dryRun, actor)

    override fun schemaGet(name: String): String? {
        val normalized = name.lowercase().removeSuffix(".schema.json").removeSuffix(".json")
        if (normalized == "game") {
            return Json.encodeToString(ContentSchemaExporter.gameDefinitionSchema())
        }
        val col = ContentCollection.entries.firstOrNull {
            it.directoryName == normalized || it.directoryName.removeSuffix("s") == normalized
        } ?: return null
        return Json.encodeToString(ContentSchemaExporter.schemaFor(col))
    }
}
