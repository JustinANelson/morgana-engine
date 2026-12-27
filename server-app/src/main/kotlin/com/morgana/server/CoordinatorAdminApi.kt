package com.morgana.server

import com.morgana.domain.validation.PlayabilityReport
import com.morgana.server.admin.AdminAccount
import com.morgana.server.admin.AdminAssetListResponse
import com.morgana.server.admin.AdminBinaryResponse
import com.morgana.server.admin.AdminCharacter
import com.morgana.server.admin.AdminContentEntry
import com.morgana.server.admin.AdminErrorEntry
import com.morgana.server.admin.AdminEventTraceEntry
import com.morgana.server.admin.AdminLuaEvalResult
import com.morgana.server.admin.AdminMapDetail
import com.morgana.server.admin.AdminMapPatchResult
import com.morgana.server.admin.AdminMetricSample
import com.morgana.server.admin.AdminModulesResponse
import com.morgana.server.admin.AdminPlayer
import com.morgana.server.admin.AdminPlayerDetail
import com.morgana.server.admin.AdminProfileReport
import com.morgana.server.admin.AdminResult
import com.morgana.server.admin.AdminSnapshotInfo
import com.morgana.server.admin.AdminStatus
import com.morgana.server.admin.AdminTicket
import com.morgana.server.admin.AdminWorldState
import com.morgana.server.moderation.SanctionKind

// Synchronized public admin entry points extracted from MorganaWorldCoordinator to keep that file under size limits.
// Note: adminReload intentionally runs outside synchronized(this), matching the original method contract.

fun MorganaWorldCoordinator.adminStatus(): AdminStatus = synchronized(this) { adminStatusImpl() }
fun MorganaWorldCoordinator.recordAdminError(source: String, message: String) = synchronized(this) { recordAdminErrorImpl(source, message) }
fun MorganaWorldCoordinator.adminRecentErrors(limit: Int): List<AdminErrorEntry> = synchronized(this) { adminRecentErrorsImpl(limit) }
fun MorganaWorldCoordinator.adminWorldState(): AdminWorldState = synchronized(this) { adminWorldStateImpl() }
fun MorganaWorldCoordinator.adminSetWorldFlag(id: String, value: Boolean, actor: String): AdminResult = synchronized(this) { adminSetWorldFlagImpl(id, value, actor) }
fun MorganaWorldCoordinator.adminWorldText(prefix: String = ""): Map<String, String> = synchronized(this) { adminWorldTextImpl(prefix) }
fun MorganaWorldCoordinator.adminSetWorldText(key: String, value: String, actor: String): AdminResult = synchronized(this) { adminSetWorldTextImpl(key, value, actor) }
fun MorganaWorldCoordinator.adminAdvanceTicks(ticks: Int, actor: String): AdminResult = synchronized(this) { adminAdvanceTicksImpl(ticks, actor) }
fun MorganaWorldCoordinator.adminListSnapshots(): List<AdminSnapshotInfo> = synchronized(this) { adminListSnapshotsImpl() }
fun MorganaWorldCoordinator.adminCreateSnapshot(name: String, actor: String): AdminResult = synchronized(this) { adminCreateSnapshotImpl(name, actor) }
fun MorganaWorldCoordinator.adminRestoreSnapshot(name: String, actor: String): AdminResult = synchronized(this) { adminRestoreSnapshotImpl(name, actor) }
fun MorganaWorldCoordinator.adminSetWeather(mapId: Int, weather: String, actor: String): AdminResult = synchronized(this) { adminSetWeatherImpl(mapId, weather, actor) }
fun MorganaWorldCoordinator.adminSetClock(day: Long?, season: String?, timeOfDayPermille: Int?, actor: String): AdminResult = synchronized(this) { adminSetClockImpl(day, season, timeOfDayPermille, actor) }
fun MorganaWorldCoordinator.adminEvalLua(code: String, dryRun: Boolean, actor: String): AdminLuaEvalResult = synchronized(this) { adminEvalLuaImpl(code, dryRun, actor) }
fun MorganaWorldCoordinator.adminGameJsonGet(): String? = synchronized(this) { adminGameJsonGetImpl() }
fun MorganaWorldCoordinator.adminGameJsonPut(json: String, actor: String): AdminResult = synchronized(this) { adminGameJsonPutImpl(json, actor) }
fun MorganaWorldCoordinator.adminInspectPlayer(name: String): AdminPlayerDetail? = synchronized(this) { adminInspectPlayerImpl(name) }
fun MorganaWorldCoordinator.adminInspectMap(mapId: Int, summary: Boolean = false, ascii: Boolean = false): AdminMapDetail? = synchronized(this) { adminInspectMapImpl(mapId, summary, ascii) }
fun MorganaWorldCoordinator.adminMapPatch(patchJson: String, dryRun: Boolean, actor: String): AdminMapPatchResult = synchronized(this) { adminMapPatchImpl(patchJson, dryRun, actor) }
fun MorganaWorldCoordinator.adminMapPatchUndo(undoId: String, dryRun: Boolean, actor: String): AdminMapPatchResult = synchronized(this) { adminMapPatchUndoImpl(undoId, dryRun, actor) }
fun MorganaWorldCoordinator.adminPlayability(): PlayabilityReport = synchronized(this) { adminPlayabilityImpl() }
fun MorganaWorldCoordinator.adminEventTrace(eventId: Int?, player: String?, limit: Int): List<AdminEventTraceEntry> = synchronized(this) { adminEventTraceImpl(eventId, player, limit) }
fun MorganaWorldCoordinator.adminMetrics(): List<AdminMetricSample> = synchronized(this) { adminMetricsImpl() }
fun MorganaWorldCoordinator.adminProfile(): AdminProfileReport = synchronized(this) { adminProfileImpl() }
fun MorganaWorldCoordinator.adminKick(name: String, reason: String, actor: String): AdminResult = synchronized(this) { adminKickImpl(name, reason, actor) }
fun MorganaWorldCoordinator.adminSanction(kind: SanctionKind, name: String, durationMillis: Long, reason: String, actor: String): AdminResult = synchronized(this) { adminSanctionImpl(kind, name, durationMillis, reason, actor) }
fun MorganaWorldCoordinator.adminLift(kind: SanctionKind, name: String, actor: String): AdminResult = synchronized(this) { adminLiftImpl(kind, name, actor) }
fun MorganaWorldCoordinator.adminBroadcast(message: String, actor: String): AdminResult = synchronized(this) { adminBroadcastImpl(message, actor) }
fun MorganaWorldCoordinator.adminReload(actor: String): AdminResult = adminReloadImpl(actor)
fun MorganaWorldCoordinator.adminCreateAccount(username: String, password: String, actor: String): AdminResult = synchronized(this) { adminCreateAccountImpl(username, password, actor) }
fun MorganaWorldCoordinator.adminSetAccess(username: String, access: String, actor: String): AdminResult = synchronized(this) { adminSetAccessImpl(username, access, actor) }
fun MorganaWorldCoordinator.adminCharacters(account: String?): List<AdminCharacter> = synchronized(this) { adminCharactersImpl(account) }
fun MorganaWorldCoordinator.adminCreateCharacter(account: String, name: String, classId: Int, spriteId: Int, actor: String): AdminResult = synchronized(this) { adminCreateCharacterImpl(account, name, classId, spriteId, actor) }
fun MorganaWorldCoordinator.adminDeleteAccount(username: String, actor: String): AdminResult = synchronized(this) { adminDeleteAccountImpl(username, actor) }
fun MorganaWorldCoordinator.adminResetPassword(username: String, newPassword: String, actor: String): AdminResult = synchronized(this) { adminResetPasswordImpl(username, newPassword, actor) }
fun MorganaWorldCoordinator.adminDeleteCharacter(name: String, actor: String): AdminResult = synchronized(this) { adminDeleteCharacterImpl(name, actor) }
fun MorganaWorldCoordinator.adminMintTicket(username: String, ttlSeconds: Long, actor: String): AdminTicket? = synchronized(this) { adminMintTicketImpl(username, ttlSeconds, actor) }
fun MorganaWorldCoordinator.adminWarp(name: String, mapId: Int, x: Int, y: Int, actor: String): AdminResult = synchronized(this) { adminWarpImpl(name, mapId, x, y, actor) }
fun MorganaWorldCoordinator.adminGive(name: String, itemId: Int, amount: Int, actor: String): AdminResult = synchronized(this) { adminGiveImpl(name, itemId, amount, actor) }
fun MorganaWorldCoordinator.adminContentList(collection: String?): List<AdminContentEntry> = synchronized(this) { adminContentListImpl(collection) }
fun MorganaWorldCoordinator.adminContentGet(collection: String, id: Int): String? = synchronized(this) { adminContentGetImpl(collection, id) }
fun MorganaWorldCoordinator.adminContentPut(collection: String, id: Int, json: String, actor: String): AdminResult = synchronized(this) { adminContentPutImpl(collection, id, json, actor) }
fun MorganaWorldCoordinator.adminContentDelete(collection: String, id: Int, actor: String): AdminResult = synchronized(this) { adminContentDeleteImpl(collection, id, actor) }
fun MorganaWorldCoordinator.adminModulesGet(): AdminModulesResponse = synchronized(this) { adminModulesGetImpl() }
fun MorganaWorldCoordinator.adminModulesPut(disabled: List<String>, actor: String): AdminResult = synchronized(this) { adminModulesPutImpl(disabled, actor) }
fun MorganaWorldCoordinator.adminAssetsList(): AdminAssetListResponse = synchronized(this) { adminAssetsListImpl() }
fun MorganaWorldCoordinator.adminAssetFile(path: String): AdminBinaryResponse? = synchronized(this) { adminAssetFileImpl(path) }
fun MorganaWorldCoordinator.adminAssetUploadPng(kind: String, assetId: Int, pngBase64: String, actor: String): AdminResult = synchronized(this) { adminAssetUploadPngImpl(kind, assetId, pngBase64, actor) }
fun MorganaWorldCoordinator.adminPlayers(): List<AdminPlayer> = synchronized(this) { adminPlayersImpl() }
fun MorganaWorldCoordinator.adminAccounts(): List<AdminAccount> = synchronized(this) { adminAccountsImpl() }
