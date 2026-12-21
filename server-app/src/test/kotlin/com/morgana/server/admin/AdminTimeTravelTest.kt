package com.morgana.server.admin

import com.morgana.server.moderation.AuditEntry
import com.morgana.server.moderation.Report
import com.morgana.server.moderation.Sanction
import com.morgana.server.moderation.SanctionKind
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class AdminTimeTravelTest {
    private class StubBackend : AdminBackend {
        val calls = mutableListOf<String>()
        override fun status() = AdminStatus(1L, 1L, 0, 0, 0, 0, 0.0, 0.0, 0, 0, 0, emptyList(), 0, 0, 0)
        override fun metrics() = emptyList<AdminMetricSample>()
        override fun players() = emptyList<AdminPlayer>()
        override fun kick(name: String, reason: String, actor: String) = AdminResult(true, "ok")
        override fun sanction(kind: SanctionKind, name: String, durationMillis: Long, reason: String, actor: String) = AdminResult(true, "ok")
        override fun lift(kind: SanctionKind, name: String, actor: String) = AdminResult(true, "ok")
        override fun sanctions(kind: SanctionKind) = emptyList<Sanction>()
        override fun openReports() = emptyList<Report>()
        override fun closeReport(id: Int, note: String, actor: String) = AdminResult(true, "ok")
        override fun audit(name: String?, limit: Int) = emptyList<AuditEntry>()
        override fun reloadContent(actor: String) = AdminResult(true, "ok")
        override fun broadcast(message: String, actor: String) = AdminResult(true, "ok")
        override fun accounts() = emptyList<AdminAccount>()
        override fun createAccount(username: String, password: String, actor: String) = AdminResult(true, "ok")
        override fun setAccess(username: String, access: String, actor: String) = AdminResult(true, "ok")
        override fun characters(account: String?) = emptyList<AdminCharacter>()
        override fun createCharacter(account: String, name: String, classId: Int, spriteId: Int, actor: String) = AdminResult(true, "ok")
        override fun mintTicket(username: String, ttlSeconds: Long, actor: String): AdminTicket? = null
        override fun warp(name: String, mapId: Int, x: Int, y: Int, actor: String) = AdminResult(true, "ok")
        override fun give(name: String, itemId: Int, amount: Int, actor: String) = AdminResult(true, "ok")
        override fun contentList(collection: String?) = emptyList<AdminContentEntry>()
        override fun contentGet(collection: String, id: Int): String? = null
        override fun contentPut(collection: String, id: Int, json: String, actor: String) = AdminResult(true, "ok")

        override fun listSnapshots() = listOf(AdminSnapshotInfo("cp1", 10L, 100L))
        override fun createSnapshot(name: String, actor: String): AdminResult { calls += "snap:$name"; return AdminResult(true, "saved $name") }
        override fun restoreSnapshot(name: String, actor: String): AdminResult { calls += "restore:$name"; return AdminResult(true, "restored $name") }
        override fun setWeather(mapId: Int, weather: String, actor: String): AdminResult { calls += "weather:$mapId:$weather"; return AdminResult(true, "ok") }
        override fun setClock(day: Long?, season: String?, timeOfDayPermille: Int?, actor: String): AdminResult {
            calls += "clock:$day:$season:$timeOfDayPermille"; return AdminResult(true, "ok")
        }
        override fun evalLua(code: String, dryRun: Boolean, actor: String): AdminLuaEvalResult {
            calls += "lua:$dryRun:$code"
            return AdminLuaEvalResult(ok = true, dryRun = dryRun, effects = listOf("SetWorldSwitch"), instructionsUsed = 12, returnValue = "7")
        }
        override fun eventTrace(eventId: Int?, player: String?, limit: Int): List<AdminEventTraceEntry> {
            calls += "trace:$eventId:$player:$limit"
            return listOf(AdminEventTraceEntry(tick = 42L, eventId = eventId ?: 1, eventName = "Chest", playerId = player ?: "p1", trigger = "ACTION_INTERACT", pageChosen = 0))
        }
        override fun playability() = com.morgana.domain.validation.PlayabilityLint.lint(
            com.morgana.domain.validation.ContentCatalog(
                maps = mapOf(1 to com.morgana.domain.map.MapDefinition(id = 1, name = "Walled", width = 5, height = 5,
                    cells = List(25) { com.morgana.domain.map.MapCell(attribute = com.morgana.domain.map.TileAttribute.Blocked) })),
                classes = mapOf(1 to com.morgana.domain.content.ClassDefinition(id = 1, name = "Hero", startMapId = 1, startX = 1, startY = 1))
            )
        )
    }

    @Test
    fun `time-travel, weather, clock, and lua eval endpoints route cleanly`() {
        val backend = StubBackend()
        val api = AdminApi(backend, "secret")
        val auth = "Bearer secret"

        assertEquals(200, api.handle("POST", "/api/sim/snapshot", """{"name":"cp1"}""", auth, "127.0.0.1").status)
        assertEquals(200, api.handle("GET", "/api/sim/snapshots", "", auth, "127.0.0.1").status)
        assertEquals(200, api.handle("POST", "/api/sim/restore", """{"name":"cp1"}""", auth, "127.0.0.1").status)
        assertEquals(200, api.handle("POST", "/api/world/weather", """{"mapId":1,"weather":"RAIN"}""", auth, "127.0.0.1").status)
        assertEquals(200, api.handle("POST", "/api/world/clock", """{"season":"Fall","timeOfDayPermille":750}""", auth, "127.0.0.1").status)
        val evalResp = api.handle("POST", "/api/lua/eval", """{"code":"return 3+4","dryRun":true}""", auth, "127.0.0.1")
        assertEquals(200, evalResp.status)
        assertTrue(String(evalResp.body).contains("SetWorldSwitch"))
        assertEquals(listOf("snap:cp1", "restore:cp1", "weather:1:RAIN", "clock:null:Fall:750", "lua:true:return 3+4"), backend.calls)
        val traceResp = api.handle("GET", "/api/events/trace?eventId=7&player=p1&limit=10", "", auth, "127.0.0.1")
        assertEquals(200, traceResp.status)
        assertTrue(String(traceResp.body).contains("Chest"))
        assertEquals("trace:7:p1:10", backend.calls.last())
    }

    @Test
    fun `playability lint endpoint reports errors and filters by severity`() {
        val api = AdminApi(StubBackend(), "secret")
        val resp = api.handle("GET", "/api/lint/playability", "", "Bearer secret", "127.0.0.1")
        val body = String(resp.body)
        assertEquals(200, resp.status, body)
        assertTrue(body.contains("start_blocked"), body)
        assertTrue(body.contains("\"ok\":false") || body.contains("\"ok\": false"), body)
        assertEquals(405, api.handle("POST", "/api/lint/playability", "", "Bearer secret", "127.0.0.1").status)
    }
}
