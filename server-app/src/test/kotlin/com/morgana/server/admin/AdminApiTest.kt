package com.morgana.server.admin

import com.morgana.persistence.TlsMode
import com.morgana.server.gui.ServerGuiInfo
import com.morgana.server.gui.ServerLifecycle
import com.morgana.server.gui.ServerLogBuffer
import com.morgana.server.moderation.AuditEntry
import com.morgana.server.moderation.Report
import com.morgana.server.moderation.Sanction
import com.morgana.server.moderation.SanctionKind
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertNotNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import java.nio.file.Paths

class AdminApiTest {
    private class FakeBackend : AdminBackend {
        val calls = mutableListOf<String>()
        override fun status() = AdminStatus(5L, 100L, 2, 3, 4, 1, 0.5, 1.5, 10, 100, 4, listOf("mail"), 1, 0, 0)
        override fun metrics() = listOf(AdminMetricSample(1L, 2, 0.4))
        override fun players() = listOf(AdminPlayer("c1", "Alpha", "a1", 3, 1, 4, 5, "Player"))
        override fun kick(name: String, reason: String, actor: String): AdminResult { calls += "kick $name|$reason|$actor"; return AdminResult(true, "Kicked $name.") }
        override fun sanction(kind: SanctionKind, name: String, durationMillis: Long, reason: String, actor: String): AdminResult {
            calls += "sanction $kind $name|$durationMillis|$reason|$actor"
            return if (name == "Ghost") AdminResult(false, "No player named Ghost.") else AdminResult(true, "done")
        }
        override fun lift(kind: SanctionKind, name: String, actor: String): AdminResult { calls += "lift $kind $name|$actor"; return AdminResult(true, "lifted") }
        override fun sanctions(kind: SanctionKind) = listOf(Sanction("a1", "Alpha", kind, "spam", "web-admin", 10L))
        override fun openReports() = listOf(Report(7, "a2", "Bravo", "Alpha", "rude", 5L))
        override fun closeReport(id: Int, note: String, actor: String): AdminResult { calls += "close $id|$note|$actor"; return AdminResult(true, "Closed report #$id.") }
        override fun audit(name: String?, limit: Int): List<AuditEntry> { calls += "audit $name|$limit"; return listOf(AuditEntry(1L, "x", "kick", "y")) }
        override fun reloadContent(actor: String): AdminResult { calls += "reload $actor"; return AdminResult(true, "Reloaded") }
        override fun broadcast(message: String, actor: String): AdminResult { calls += "broadcast $message|$actor"; return AdminResult(true, "sent") }
        override fun accounts() = listOf(AdminAccount("a1", "Alpha", "PLAYER", 1, false))
        override fun createAccount(username: String, password: String, actor: String): AdminResult { calls += "createAccount $username|${password.length}|$actor"; return AdminResult(true, "Created $username") }
        override fun setAccess(username: String, access: String, actor: String): AdminResult { calls += "setAccess $username|$access"; return AdminResult(true, "ok") }
        override fun characters(account: String?): List<AdminCharacter> { calls += "characters $account"; return listOf(AdminCharacter("c1", "Alpha", "a1", 1, 3, 1, 4, 5, true)) }
        override fun createCharacter(account: String, name: String, classId: Int, spriteId: Int, actor: String): AdminResult { calls += "createCharacter $account|$name|$classId|$spriteId"; return AdminResult(true, "made") }
        override fun mintTicket(username: String, ttlSeconds: Long, actor: String): AdminTicket? { calls += "ticket $username|$ttlSeconds"; return if (username == "Ghost") null else AdminTicket("dev_abc", username, ttlSeconds) }
        override fun warp(name: String, mapId: Int, x: Int, y: Int, actor: String): AdminResult { calls += "warp $name|$mapId|$x|$y"; return AdminResult(true, "warped") }
        override fun give(name: String, itemId: Int, amount: Int, actor: String): AdminResult { calls += "give $name|$itemId|$amount"; return AdminResult(true, "given") }
        override fun contentList(collection: String?) = listOf(AdminContentEntry("items", 1, "items/item_001.json"))
        override fun contentGet(collection: String, id: Int): String? = if (id == 1) "{\"id\":1}" else null
        override fun contentPut(collection: String, id: Int, json: String, actor: String): AdminResult { calls += "put $collection/$id ${json.length}"; return AdminResult(true, "saved") }
        override fun contentDelete(collection: String, id: Int, actor: String): AdminResult { calls += "delete $collection/$id|$actor"; return AdminResult(true, "deleted") }
        override fun modulesGet() = AdminModulesResponse(
            modules = listOf(AdminModuleDescriptor("guilds", "Guilds", "Player guilds", enabled = true, tags = listOf("rpg"))),
            genreTitles = mapOf("rpg" to "Online RPG")
        )
        override fun modulesPut(disabled: List<String>, actor: String): AdminResult { calls += "modulesPut ${disabled.joinToString(",")}|$actor"; return AdminResult(true, "saved modules") }
        override fun assetsList() = AdminAssetListResponse(
            assets = listOf(AdminAssetEntry("icons/1.png", "ICON", 128L, "abc123")),
            errors = emptyList()
        )
        override fun assetFile(path: String): AdminBinaryResponse? =
            if (path == "icons/1.png") AdminBinaryResponse("image/png", byteArrayOf(1, 2, 3, 4)) else null
        override fun assetUploadPng(kind: String, assetId: Int, pngBase64: String, actor: String): AdminResult {
            calls += "assetUpload $kind/$assetId|${pngBase64.length}|$actor"
            return AdminResult(true, "uploaded")
        }
        override fun profile() = AdminProfileReport(
            tickCount = 42L,
            sections = listOf(AdminProfileSection("system:combat", 42L, 12.5, 18.0, 25.0, 11.0)),
            maps = listOf(AdminMapPopulation(1, "Town", 2, 3, 4, 1))
        )
        override fun schemaList() = listOf("game", "items")
        override fun schemaGet(name: String): String? = when (name) {
            "game" -> "{\"title\":\"game\"}"
            "items" -> "{\"title\":\"items\"}"
            else -> null
        }
        override fun worldState() = AdminWorldState(
            worldTick = 120L,
            clockText = "Day 1 08:00",
            day = 1L,
            dayOfSeason = 1,
            season = "Spring",
            year = 1L,
            timeOfDayPermille = 333,
            phase = "morning",
            flags = mapOf("bridge" to false),
            worldTextCount = 3
        )
        override fun setWorldFlag(id: String, value: Boolean, actor: String): AdminResult {
            calls += "worldFlag $id|$value|$actor"
            return if (id == "bridge") AdminResult(true, "Set world flag '$id' to ${if (value) "ON" else "OFF"}.")
            else AdminResult(false, "Unknown world flag '$id'.")
        }
        override fun worldText(prefix: String) = mapOf("ship:paid_day" to "3")
        override fun setWorldText(key: String, value: String, actor: String): AdminResult {
            calls += "worldText $key|$value|$actor"
            return AdminResult(true, "Updated world_text '$key'.")
        }
        override fun advanceTicks(ticks: Int, actor: String): AdminResult {
            calls += "advanceTicks $ticks|$actor"
            return if (ticks in 1..5000) AdminResult(true, "Advanced $ticks ticks.")
            else AdminResult(false, "ticks must be between 1 and 5000.")
        }
    }

    private val token = "secret-token-1234567890"
    private val backend = FakeBackend()
    private var now = 1_000L
    private val api = AdminApi(backend, token, clock = { now }, resource = { name -> if (name == "missing.js") null else "content of $name".toByteArray() })

    private fun call(method: String, uri: String, body: String = "", auth: String? = "Bearer $token", remote: String = "127.0.0.1") =
        api.handle(method, uri, body, auth, remote)

    private fun AdminResponse.text() = String(body, Charsets.UTF_8)

    @Test
    fun `the panel files are served without a token, with a locked-down policy`() {
        val page = call("GET", "/", auth = null)
        assertEquals(200, page.status)
        assertTrue(page.contentType.startsWith("text/html"))
        assertTrue(page.headers.getValue("Content-Security-Policy").contains("default-src 'none'"))
        assertFalse(page.headers.getValue("Content-Security-Policy").contains("unsafe-inline"))
        assertEquals("nosniff", page.headers["X-Content-Type-Options"])
        assertEquals("no-store", page.headers["Cache-Control"])
        assertEquals("content of app.js", call("GET", "/app.js", auth = null).text())
        assertTrue(call("GET", "/admin.css", auth = null).contentType.startsWith("text/css"))
        assertEquals(405, call("POST", "/", auth = null).status)
        assertEquals(404, call("GET", "/secrets.txt", auth = null).status)
        assertEquals(404, call("GET", "/../server.json", auth = null).status)
    }

    @Test
    fun `the API needs the exact token`() {
        assertEquals(401, call("GET", "/api/status", auth = null).status)
        assertEquals(401, call("GET", "/api/status", auth = "Bearer wrong").status)
        assertEquals(401, call("GET", "/api/status", auth = token).status, "the Bearer word is required")
        assertEquals(401, call("GET", "/api/status", auth = "Bearer ${token}x").status)
        assertEquals(200, call("GET", "/api/status").status)
        assertEquals(200, call("GET", "/api/status", auth = "bearer $token").status)
    }

    @Test
    fun `too many wrong tokens from one address are refused for a minute, other addresses are not affected`() {
        repeat(AdminApi.MAX_AUTH_FAILURES) { assertEquals(401, call("GET", "/api/status", auth = "Bearer no", remote = "9.9.9.9").status) }
        assertEquals(429, call("GET", "/api/status", auth = "Bearer no", remote = "9.9.9.9").status)
        assertEquals(429, call("GET", "/api/status", remote = "9.9.9.9").status, "even the right token waits")
        assertEquals(200, call("GET", "/api/status", remote = "8.8.8.8").status)
        now += 61_000
        assertEquals(200, call("GET", "/api/status", remote = "9.9.9.9").status)
    }

    @Test
    fun `read endpoints return JSON`() {
        assertTrue(call("GET", "/api/status").text().contains("\"playersOnline\":2"))
        assertTrue(call("GET", "/api/metrics").text().contains("\"tickAvgMs\":0.4"))
        assertTrue(call("GET", "/api/profile").text().contains("\"system:combat\""))
        assertTrue(call("GET", "/api/schemas").text().contains("\"items\""))
        assertTrue(call("GET", "/api/schemas/items").text().contains("\"title\":\"items\""))
        assertEquals(404, call("GET", "/api/schemas/missing").status)
        assertTrue(call("GET", "/api/players").text().contains("\"name\":\"Alpha\""))
        assertTrue(call("GET", "/api/reports").text().contains("\"reporterName\":\"Bravo\""))
        assertTrue(call("GET", "/api/sanctions?kind=ban").text().contains("\"kind\":\"BAN\""))
        assertTrue(call("GET", "/api/sanctions?kind=mute").text().contains("\"kind\":\"MUTE\""))
        assertEquals(400, call("GET", "/api/sanctions").status)
        assertEquals(400, call("GET", "/api/sanctions?kind=other").status)
        assertTrue(call("GET", "/api/audit").status == 200)
        assertEquals("application/json; charset=utf-8", call("GET", "/api/status").contentType)
    }

    @Test
    fun `audit takes a name and a clamped limit`() {
        call("GET", "/api/audit?name=Al%20pha&limit=9999")
        call("GET", "/api/audit?limit=abc")
        call("GET", "/api/audit?name=")
        assertEquals(listOf("audit Al pha|${AdminApi.MAX_AUDIT}", "audit null|${AdminApi.DEFAULT_AUDIT}", "audit null|${AdminApi.DEFAULT_AUDIT}"), backend.calls)
    }

    @Test
    fun `actions reach the backend named as the web panel`() {
        assertEquals(200, call("POST", "/api/players/kick", """{"name":"Alpha","reason":"afk"}""").status)
        assertEquals(200, call("POST", "/api/players/mute", """{"name":"Alpha","duration":"30m","reason":"spam"}""").status)
        assertEquals(200, call("POST", "/api/players/unmute", """{"name":"Alpha"}""").status)
        assertEquals(200, call("POST", "/api/players/ban", """{"name":"Alpha","duration":"2h","reason":"cheat"}""").status)
        assertEquals(200, call("POST", "/api/players/ban", """{"name":"Alpha","reason":"forever"}""").status)
        assertEquals(200, call("POST", "/api/players/unban", """{"name":"Alpha"}""").status)
        assertEquals(200, call("POST", "/api/reports/close", """{"id":7,"note":"handled"}""").status)
        assertEquals(200, call("POST", "/api/reload").status)
        assertEquals(200, call("POST", "/api/broadcast", """{"message":" Hello all "}""").status)
        assertEquals(
            listOf(
                "kick Alpha|afk|web-admin",
                "sanction MUTE Alpha|1800000|spam|web-admin",
                "lift MUTE Alpha|web-admin",
                "sanction BAN Alpha|7200000|cheat|web-admin",
                "sanction BAN Alpha|0|forever|web-admin",
                "lift BAN Alpha|web-admin",
                "close 7|handled|web-admin",
                "reload web-admin",
                "broadcast Hello all|web-admin"
            ),
            backend.calls
        )
    }

    @Test
    fun `a refused action is a 400 with the reason`() {
        val r = call("POST", "/api/players/ban", """{"name":"Ghost","reason":"x"}""")
        assertEquals(400, r.status)
        assertEquals("""{"error":"No player named Ghost."}""", r.text())
    }

    @Test
    fun `bad requests are refused before they reach the backend`() {
        assertEquals(400, call("POST", "/api/players/kick", """{"reason":"no name"}""").status)
        assertEquals(400, call("POST", "/api/players/kick", """{"name":"${"x".repeat(AdminApi.MAX_NAME + 1)}"}""").status)
        assertEquals(400, call("POST", "/api/players/mute", """{"name":"A","duration":"soon"}""").status)
        assertEquals(400, call("POST", "/api/players/mute", """{"name":"A"}""").status, "a mute needs a duration")
        assertEquals(400, call("POST", "/api/players/ban", """{"name":"A","duration":"99999d"}""").status)
        assertEquals(400, call("POST", "/api/reports/close", """{"note":"no id"}""").status)
        assertEquals(400, call("POST", "/api/broadcast", """{"message":"   "}""").status)
        assertEquals(400, call("POST", "/api/broadcast", """{"message":"${"m".repeat(AdminApi.MAX_MESSAGE + 1)}"}""").status)
        assertEquals(400, call("POST", "/api/players/kick", "not json").status)
        assertEquals(413, call("POST", "/api/broadcast", "x".repeat(AdminApi.MAX_BODY + 1)).status)
        assertTrue(backend.calls.isEmpty(), backend.calls.toString())
    }

    @Test
    fun `wrong methods and unknown paths are refused`() {
        assertEquals(405, call("GET", "/api/players/kick").status)
        assertEquals(405, call("POST", "/api/status").status)
        assertEquals(404, call("GET", "/api/nothing").status)
        assertEquals(404, call("GET", "/other").status)
    }

    @Test
    fun `long reasons are trimmed and unknown JSON fields are ignored`() {
        call("POST", "/api/players/kick", """{"name":"Alpha","reason":"${"r".repeat(500)}","extra":1}""")
        assertEquals(200, backend.calls.single().substringAfter('|').substringBefore('|').length)
    }

    @Test
    fun `tokens are generated long and different, and short ones are rejected`(@org.junit.jupiter.api.io.TempDir dir: java.nio.file.Path) {
        val a = AdminToken.generate()
        val b = AdminToken.generate()
        assertEquals(64, a.length)
        assertTrue(a != b)
        val first = AdminToken.loadOrCreate(dir, env = null)
        assertEquals(first, AdminToken.loadOrCreate(dir, env = null), "kept between runs")
        assertEquals("an-environment-secret-123", AdminToken.loadOrCreate(dir, env = "an-environment-secret-123"))
        assertNotNull(runCatching { AdminToken.loadOrCreate(dir, env = "short") }.exceptionOrNull())
    }

    @Test
    fun `accounts, characters and tickets are reached through the api with their requests validated`() {
        assertEquals(200, call("GET", "/api/accounts").status)
        assertEquals(200, call("POST", "/api/accounts", """{"username":"Bot","password":""}""").status)
        assertTrue("createAccount Bot|0|web-admin" in backend.calls)
        assertEquals(400, call("POST", "/api/accounts", "{}").status, "a name is required")
        assertEquals(400, call("POST", "/api/accounts", """{"username":"Bot","password":"${"x".repeat(200)}"}""").status)
        assertEquals(405, call("DELETE", "/api/accounts").status)
        assertEquals(200, call("POST", "/api/accounts/access", """{"username":"Bot","access":"moderator"}""").status)
        assertEquals(200, call("GET", "/api/characters?account=Bot").status)
        assertTrue("characters Bot" in backend.calls)
        assertEquals(200, call("POST", "/api/characters", """{"account":"Bot","name":"Hero","classId":1}""").status)
        val ticket = call("POST", "/api/tickets", """{"username":"Bot","ttlSeconds":999999}""")
        assertEquals(200, ticket.status)
        assertTrue(ticket.text().contains("dev_abc"))
        assertTrue("ticket Bot|86400" in backend.calls, "the lifetime is capped at a day")
        assertEquals(400, call("POST", "/api/tickets", """{"username":"Ghost"}""").status, "no ticket: dev login off or no such account")
    }

    @Test
    fun `warp and give validate before reaching the world`() {
        assertEquals(200, call("POST", "/api/players/warp", """{"name":"Alpha","mapId":2,"x":3,"y":4}""").status)
        assertTrue("warp Alpha|2|3|4" in backend.calls)
        assertEquals(200, call("POST", "/api/players/give", """{"name":"Alpha","itemId":5,"amount":3}""").status)
        assertEquals(400, call("POST", "/api/players/give", """{"name":"Alpha","itemId":5,"amount":0}""").status)
        assertEquals(400, call("POST", "/api/players/give", """{"name":"Alpha","itemId":5,"amount":100000}""").status)
    }

    @Test
    fun `content is read and written only at collection and id addresses`() {
        assertEquals(200, call("GET", "/api/content").status)
        assertEquals(200, call("GET", "/app-studio-schema.js", auth = null).status)
        val fullResp = call("GET", "/api/content?collection=items&full=true")
        assertEquals(200, fullResp.status)
        assertTrue(fullResp.text().startsWith("[") && fullResp.text().endsWith("]"))
        assertEquals("{\"id\":1}", call("GET", "/api/content/items/1").text())
        assertEquals(404, call("GET", "/api/content/items/2").status)
        assertEquals(200, call("PUT", "/api/content/items/1", """{"id":1}""").status)
        assertTrue("put items/1 8" in backend.calls)
        for (bad in listOf("/api/content/items", "/api/content/items/x", "/api/content/items/0", "/api/content/../x/1", "/api/content/Items/1", "/api/content/items/1/2")) {
            assertEquals(400, call("GET", bad).status, bad)
        }
        assertEquals(400, call("PUT", "/api/content/items/1", " ").status)
        assertEquals(405, call("POST", "/api/content/items/1").status)
    }

    @Test
    fun `only content documents may be large and every route still needs the token`() {
        assertEquals(413, call("POST", "/api/broadcast", "x".repeat(AdminApi.MAX_BODY + 1)).status)
        assertEquals(200, call("PUT", "/api/content/maps/1", """{"id":1,"pad":"${"x".repeat(100_000)}"}""").status)
        for ((m, u) in listOf("GET" to "/api/accounts", "POST" to "/api/tickets", "PUT" to "/api/content/items/1", "POST" to "/api/players/warp", "GET" to "/api/inspect/player?name=Alpha", "GET" to "/api/inspect/map?mapId=1", "GET" to "/api/errors", "GET" to "/api/game-json", "PUT" to "/api/game-json")) {
            assertEquals(401, call(m, u, "{}", auth = null).status, u)
        }
    }

    @Test
    fun `game-json route validates and serves game definition`() {
        assertEquals(404, call("GET", "/api/game-json").status)
        assertEquals(400, call("PUT", "/api/game-json", " ").status)
        assertEquals(400, call("PUT", "/api/game-json", """{"id":"x"}""").status)
        assertEquals(405, call("DELETE", "/api/game-json").status)
    }

    @Test
    fun `inspect routes validate parameters and handle missing targets`() {
        assertEquals(400, call("GET", "/api/inspect/player").status)
        assertEquals(404, call("GET", "/api/inspect/player?name=Ghost").status)
        assertEquals(400, call("GET", "/api/inspect/map").status)
        assertEquals(400, call("GET", "/api/inspect/map?mapId=abc").status)
        assertEquals(404, call("GET", "/api/inspect/map?mapId=99").status)
        val errs = call("GET", "/api/errors?limit=10")
        assertEquals(200, errs.status)
        assertEquals("[]", errs.text())
    }

    @Test
    fun `world state and flag routes read and toggle declared flags`() {
        assertEquals(401, call("GET", "/api/world/state", auth = null).status)
        val stateResp = call("GET", "/api/world/state")
        assertEquals(200, stateResp.status)
        assertTrue(stateResp.text().contains("\"bridge\":false"))

        val okFlag = call("POST", "/api/world/flag", """{"id":"bridge","value":true}""")
        assertEquals(200, okFlag.status)
        assertTrue("worldFlag bridge|true|web-admin" in backend.calls)

        val badFlag = call("POST", "/api/world/flag", """{"id":"nope","value":true}""")
        assertEquals(400, badFlag.status)

        assertEquals(200, call("GET", "/api/world/text").status)
        assertTrue(call("GET", "/api/world/text").text().contains("ship:paid_day"))
        assertEquals(200, call("PUT", "/api/world/text", """{"key":"k1","value":"v1"}""").status)
        assertTrue("worldText k1|v1|web-admin" in backend.calls)

        assertEquals(200, call("POST", "/api/world/advance-ticks", """{"ticks":100}""").status)
        assertTrue("advanceTicks 100|web-admin" in backend.calls)
        assertEquals(400, call("POST", "/api/world/advance-ticks", """{"ticks":0}""").status)
    }

    @Test
    fun `logs, console, and lifecycle routes stay available when runtime is stopped`() {
        val logBuffer = ServerLogBuffer(maxEntries = 20)
        logBuffer.append("INFO", "Boot", "Supervisor started", 10L)
        logBuffer.append("WARN", "Net", "Retrying socket", 20L)
        logBuffer.append("ERROR", "Script", "Boom error", 30L)

        var running = true
        var saves = 0
        var starts = 0
        var stops = 0
        val info = ServerGuiInfo(
            gameName = "Demo Realm",
            tcpPort = 7001,
            webSocketPort = 7002,
            adminPort = 7003,
            tlsMode = TlsMode.OFF,
            gameDir = Paths.get("games/blank"),
            dataDir = Paths.get("server-data"),
            devLogin = true
        )
        val lifecycle = object : ServerLifecycle {
            override fun isRunning(): Boolean = running
            override fun currentInfo(): ServerGuiInfo = info
            override fun currentBackend(): AdminBackend? = if (running) backend else null
            override fun saveWorld(): Boolean {
                if (!running) return false
                saves++
                return true
            }
            override fun startServer(): ServerGuiInfo {
                running = true
                starts++
                return info
            }
            override fun stopServer() {
                running = false
                stops++
            }
            override fun exitApplication() {
                running = false
            }
        }
        val supApi = AdminApi(
            backendProvider = { lifecycle.currentBackend() },
            token = token,
            clock = { now },
            resource = { "ok".toByteArray() },
            logBuffer = logBuffer,
            lifecycle = lifecycle
        )
        fun sup(method: String, uri: String, body: String = "", auth: String? = "Bearer $token") =
            supApi.handle(method, uri, body, auth, "127.0.0.1")

        // Auth is still required for new routes.
        assertEquals(401, sup("GET", "/api/lifecycle", auth = null).status)
        assertEquals(401, sup("GET", "/api/logs", auth = null).status)
        assertEquals(401, sup("POST", "/api/console", """{"command":"status"}""", auth = null).status)

        // Logs filtering + limit.
        val warnLogs = sup("GET", "/api/logs?level=WARN&filter=socket&limit=5")
        assertEquals(200, warnLogs.status)
        assertTrue(warnLogs.text().contains("Retrying socket"))
        assertFalse(warnLogs.text().contains("Supervisor started"))
        assertFalse(warnLogs.text().contains("Boom error"))

        // Console executes under web-admin actor and writes output to logs.
        assertEquals(200, sup("POST", "/api/console", """{"command":"broadcast Hello"}""").status)
        assertTrue("broadcast Hello|web-admin" in backend.calls)
        assertTrue(sup("GET", "/api/logs?filter=Hello").text().contains("> broadcast Hello"))
        assertEquals(400, sup("POST", "/api/console", """{"command":"   "}""").status)

        // Save, stop, then verify stopped-state behavior.
        assertEquals(200, sup("POST", "/api/lifecycle/save").status)
        assertEquals(1, saves)
        assertEquals(200, sup("POST", "/api/lifecycle/stop").status)
        assertEquals(1, stops)
        assertTrue(sup("GET", "/api/lifecycle").text().contains("\"running\":false"))
        assertEquals(503, sup("GET", "/api/status").status)
        assertEquals(503, sup("GET", "/api/players").status)
        assertEquals(400, sup("POST", "/api/lifecycle/save").status)
        assertEquals(200, sup("GET", "/api/logs").status)

        // Help & rejected command while stopped still respond cleanly.
        assertTrue(sup("POST", "/api/console", """{"command":"help"}""").text().contains("start"))
        assertTrue(sup("POST", "/api/console", """{"command":"players"}""").text().contains("\"ok\":false"))

        // Start via console brings world endpoints back online.
        assertTrue(sup("POST", "/api/console", """{"command":"start"}""").text().contains("\"ok\":true"))
        assertEquals(1, starts)
        assertEquals(200, sup("GET", "/api/status").status)

        // Restart calls stop then start.
        assertEquals(200, sup("POST", "/api/lifecycle/restart").status)
        assertEquals(2, stops)
        assertEquals(2, starts)

        // Clear logs.
        assertEquals(200, sup("POST", "/api/logs/clear").status)
        assertTrue(sup("GET", "/api/logs").text().contains("\"entries\":[]"))

        // Without logBuffer attached, GET /api/logs reports available:false.
        assertTrue(call("GET", "/api/logs").text().contains("\"available\":false"))
    }

    @Test
    fun `content delete, modules endpoints, and workbench tools script work`() {
        assertEquals("content of app-workbench-tools.js", call("GET", "/app-workbench-tools.js", auth = null).text())
        assertEquals(200, call("DELETE", "/api/content/items/1").status)
        assertTrue("delete items/1|web-admin" in backend.calls)
        assertEquals(405, call("POST", "/api/content/items/1").status)

        val mods = call("GET", "/api/modules")
        assertEquals(200, mods.status)
        assertTrue(mods.text().contains("\"guilds\""))
        assertTrue(mods.text().contains("\"Online RPG\""))
        assertEquals(200, call("PUT", "/api/modules", """{"disabled":["guilds","mail"]}""").status)
        assertTrue("modulesPut guilds,mail|web-admin" in backend.calls)
        assertEquals(405, call("POST", "/api/modules").status)
    }

    @Test
    fun `assets endpoints serve list, binary files, reject traversal, and allow large uploads`() {
        assertEquals("content of app-studio-visuals.js", call("GET", "/app-studio-visuals.js", auth = null).text())
        assertEquals("content of app-world-atlas.js", call("GET", "/app-world-atlas.js", auth = null).text())
        assertEquals(401, call("GET", "/api/assets", auth = null).status)
        assertTrue(call("GET", "/api/assets").text().contains("\"icons/1.png\""))

        val fileResp = call("GET", "/api/assets/icons/1.png")
        assertEquals(200, fileResp.status)
        assertEquals("image/png", fileResp.contentType)
        assertEquals(4, fileResp.body.size)
        assertEquals(404, call("GET", "/api/assets/icons/999.png").status)
        assertEquals(400, call("GET", "/api/assets/../secret.txt").status)
        assertEquals(405, call("POST", "/api/assets/icons/1.png").status)

        val bigB64 = "A".repeat(20_000)
        assertEquals(200, call("POST", "/api/assets/upload", """{"kind":"ICON","assetId":2,"pngBase64":"$bigB64"}""").status)
        assertTrue("assetUpload ICON/2|20000|web-admin" in backend.calls)
    }
}
