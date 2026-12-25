package com.morgana.server.gui

import com.morgana.persistence.TlsMode
import com.morgana.server.admin.AdminAccount
import com.morgana.server.admin.AdminBackend
import com.morgana.server.admin.AdminCharacter
import com.morgana.server.admin.AdminContentEntry
import com.morgana.server.admin.AdminMetricSample
import com.morgana.server.admin.AdminPlayer
import com.morgana.server.admin.AdminResult
import com.morgana.server.admin.AdminStatus
import com.morgana.server.admin.AdminTicket
import com.morgana.server.moderation.AuditEntry
import com.morgana.server.moderation.Report
import com.morgana.server.moderation.Sanction
import com.morgana.server.moderation.SanctionKind
import com.morgana.server.parseServerArgs
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.slf4j.LoggerFactory
import java.nio.file.Paths

class ServerGuiLogicTest {

    private class FakeBackend : AdminBackend {
        val calls = mutableListOf<String>()
        var playersList: List<AdminPlayer> = listOf(
            AdminPlayer("c1", "Sir Lancelot", "a1", 12, 27, 10, 14, "Player")
        )

        override fun status() = AdminStatus(
            serverTick = 1234L,
            uptimeSeconds = 3661L,
            playersOnline = playersList.size,
            accounts = 5,
            characters = 7,
            maps = 4,
            tickAvgMs = 1.25,
            tickMaxMs = 4.5,
            heapUsedMb = 64,
            heapMaxMb = 512,
            protocolVersion = 10,
            disabledModules = emptyList(),
            openReports = 1,
            activeBans = 2,
            activeMutes = 1
        )

        override fun metrics() = listOf(AdminMetricSample(1000L, 1, 1.25))
        override fun players() = playersList
        override fun kick(name: String, reason: String, actor: String): AdminResult {
            calls += "kick|$name|$reason|$actor"
            return AdminResult(true, "Kicked $name.")
        }

        override fun sanction(kind: SanctionKind, name: String, durationMillis: Long, reason: String, actor: String): AdminResult {
            calls += "sanction|$kind|$name|$durationMillis|$reason|$actor"
            return AdminResult(true, "$kind $name")
        }

        override fun lift(kind: SanctionKind, name: String, actor: String): AdminResult {
            calls += "lift|$kind|$name|$actor"
            return AdminResult(true, "Lifted $kind for $name.")
        }

        override fun sanctions(kind: SanctionKind): List<Sanction> = emptyList()
        override fun openReports(): List<Report> = emptyList()
        override fun closeReport(id: Int, note: String, actor: String) = AdminResult(true, "Closed #$id")
        override fun audit(name: String?, limit: Int): List<AuditEntry> = emptyList()
        override fun reloadContent(actor: String): AdminResult {
            calls += "reload|$actor"
            return AdminResult(true, "Reloaded content.")
        }

        override fun broadcast(message: String, actor: String): AdminResult {
            calls += "broadcast|$message|$actor"
            return AdminResult(true, "Broadcast sent.")
        }

        override fun accounts(): List<AdminAccount> = listOf(
            AdminAccount("a1", "Alice", "Player", 1, false)
        )
        override fun createAccount(username: String, password: String, actor: String) = AdminResult(true, "ok")
        override fun deleteAccount(username: String, actor: String): AdminResult {
            calls += "delaccount|$username|$actor"
            return AdminResult(true, "Deleted $username.")
        }
        override fun resetPassword(username: String, newPassword: String, actor: String): AdminResult {
            calls += "passwd|$username|$newPassword|$actor"
            return AdminResult(true, "Reset password for $username.")
        }
        override fun setAccess(username: String, access: String, actor: String): AdminResult {
            calls += "setaccess|$username|$access|$actor"
            return AdminResult(true, "$username is now $access.")
        }
        override fun characters(account: String?): List<AdminCharacter> = listOf(
            AdminCharacter("c1", "Sir Lancelot", "a1", 1, 12, 27, 10, 14, true)
        )
        override fun createCharacter(account: String, name: String, classId: Int, spriteId: Int, actor: String) = AdminResult(true, "ok")
        override fun deleteCharacter(name: String, actor: String): AdminResult {
            calls += "delchar|$name|$actor"
            return AdminResult(true, "Deleted $name.")
        }
        override fun mintTicket(username: String, ttlSeconds: Long, actor: String): AdminTicket? = null
        override fun warp(name: String, mapId: Int, x: Int, y: Int, actor: String): AdminResult {
            calls += "warp|$name|$mapId|$x|$y|$actor"
            return AdminResult(true, "Warped $name.")
        }

        override fun give(name: String, itemId: Int, amount: Int, actor: String): AdminResult {
            calls += "give|$name|$itemId|$amount|$actor"
            return AdminResult(true, "Gave $itemId x$amount to $name.")
        }

        override fun contentList(collection: String?): List<AdminContentEntry> = emptyList()
        override fun contentGet(collection: String, id: Int): String? = null
        override fun contentPut(collection: String, id: Int, json: String, actor: String) = AdminResult(true, "ok")
    }

    @Test
    fun `log buffer enforces capacity, filters by level and text, and clears cleanly`() {
        val buf = ServerLogBuffer(maxEntries = 3)
        val v0 = buf.latestVersion()
        buf.append("INFO", "Net", "first", 1L)
        buf.append("WARN", "Combat", "second warning", 2L)
        buf.append("ERROR", "World", "third boom", 3L)
        buf.append("DEBUG", "Tick", "fourth debug", 4L)

        assertEquals(3, buf.size())
        assertTrue(buf.latestVersion() > v0)
        assertEquals(listOf("second warning", "third boom", "fourth debug"), buf.snapshot().map { it.message })
        assertEquals(listOf("second warning", "third boom"), buf.snapshot(minLevel = "WARN").map { it.message })
        assertEquals(listOf("third boom"), buf.snapshot(minLevel = "ERROR").map { it.message })
        assertEquals(listOf("second warning"), buf.snapshot(filter = "Combat").map { it.message })

        buf.clear()
        assertEquals(0, buf.size())
        assertTrue(buf.snapshot().isEmpty())
    }

    @Test
    fun `log buffer attaches to logback and captures logger messages until closed`() {
        val buf = ServerLogBuffer(maxEntries = 100)
        val marker = "gui-logback-test-${System.nanoTime()}"
        val logger = LoggerFactory.getLogger("ServerGuiLogicTest")
        buf.attachToLogback().use {
            logger.info(marker)
        }
        logger.info("$marker-after-close")

        val messages = buf.snapshot().map { it.message }
        assertTrue(messages.any { it.contains(marker) && !it.contains("after-close") })
        assertFalse(messages.any { it.contains("after-close") })
    }

    @Test
    fun `console commands handle quoted arguments, sanctions, lifecycle, and errors`() {
        val backend = FakeBackend()
        var saved = 0
        var stopped = 0
        var restarted = 0
        val cmds = ServerConsoleCommands(backend, onSave = { saved++ }, onStop = { stopped++ }, onRestart = { restarted++ })

        assertTrue(cmds.execute("help").ok)
        assertTrue(cmds.execute("status").lines.any { it.contains("Tick 1234") })
        assertTrue(cmds.execute("players").lines.any { it.contains("Sir Lancelot") })

        assertTrue(cmds.execute("say Hello realm").ok)
        assertTrue(cmds.execute("reload").ok)
        assertTrue(cmds.execute("save").ok)
        assertEquals(1, saved)

        assertTrue(cmds.execute("""kick "Sir Lancelot" AFK in doorway""").ok)
        assertTrue(cmds.execute("""mute "Sir Lancelot" 30m spamming""").ok)
        assertTrue(cmds.execute("unmute \"Sir Lancelot\"").ok)
        assertTrue(cmds.execute("ban \"Sir Lancelot\" 7d griefing").ok)
        assertTrue(cmds.execute("ban \"Sir Lancelot\" perm stealing").ok)
        assertTrue(cmds.execute("ban \"Sir Lancelot\" griefing").ok)
        assertTrue(cmds.execute("unban \"Sir Lancelot\"").ok)
        assertTrue(cmds.execute("warp \"Sir Lancelot\" 27 12 18").ok)
        assertTrue(cmds.execute("give \"Sir Lancelot\" 42 5").ok)
        assertTrue(cmds.execute("accounts").lines.any { it.contains("Alice") })
        assertTrue(cmds.execute("delaccount Alice").ok)
        assertTrue(cmds.execute("passwd Alice newsecret").ok)
        assertTrue(cmds.execute("setaccess Alice Moderator").ok)
        assertTrue(cmds.execute("characters").lines.any { it.contains("Sir Lancelot") })
        assertTrue(cmds.execute("delchar \"Sir Lancelot\"").ok)
        assertTrue(cmds.execute("kickall maintenance").ok)
        assertTrue(cmds.execute("restart").ok)
        assertEquals(1, restarted)
        assertTrue(cmds.execute("stop").ok)
        assertEquals(1, stopped)

        assertTrue(backend.calls.contains("broadcast|Hello realm|server-gui"))
        assertTrue(backend.calls.contains("reload|server-gui"))
        assertTrue(backend.calls.contains("kick|Sir Lancelot|AFK in doorway|server-gui"))
        assertTrue(backend.calls.contains("sanction|MUTE|Sir Lancelot|1800000|spamming|server-gui"))
        assertTrue(backend.calls.contains("lift|MUTE|Sir Lancelot|server-gui"))
        assertTrue(backend.calls.contains("sanction|BAN|Sir Lancelot|604800000|griefing|server-gui"))
        assertTrue(backend.calls.contains("sanction|BAN|Sir Lancelot|0|stealing|server-gui"))
        assertTrue(backend.calls.contains("sanction|BAN|Sir Lancelot|0|griefing|server-gui"))
        assertTrue(backend.calls.contains("lift|BAN|Sir Lancelot|server-gui"))
        assertTrue(backend.calls.contains("warp|Sir Lancelot|27|12|18|server-gui"))
        assertTrue(backend.calls.contains("give|Sir Lancelot|42|5|server-gui"))
        assertTrue(backend.calls.contains("delaccount|Alice|server-gui"))
        assertTrue(backend.calls.contains("passwd|Alice|newsecret|server-gui"))
        assertTrue(backend.calls.contains("setaccess|Alice|Moderator|server-gui"))
        assertTrue(backend.calls.contains("delchar|Sir Lancelot|server-gui"))
        assertTrue(backend.calls.contains("kick|Sir Lancelot|maintenance|server-gui"))

        assertFalse(cmds.execute("mute Alice bad_duration").ok)
        assertFalse(cmds.execute("warp Alice notanint 1 2").ok)
        assertFalse(cmds.execute("unknowncmd").ok)
    }

    @Test
    fun `formatting helpers and cli argument parser handle gui flag`() {
        assertEquals("0s", formatUptime(0))
        assertEquals("1h 1m 1s", formatUptime(3661))
        assertEquals("1d 0h 0m 5s", formatUptime(86405))

        val info = ServerGuiInfo(
            gameName = "Demo World",
            tcpPort = 7001,
            webSocketPort = 7002,
            adminPort = 7003,
            tlsMode = TlsMode.OFF,
            gameDir = Paths.get("games/blank"),
            dataDir = Paths.get("server-data"),
            devLogin = false
        )
        assertEquals("TCP 7001 | WS 7002 | Admin 7003", formatPortsSummary(info))

        val defaultOpts = parseServerArgs(emptyArray(), envWsPort = null, envDevLogin = false)
        assertFalse(defaultOpts.gui)
        assertFalse(defaultOpts.exitOnStdinEof)
        assertEquals(7001, defaultOpts.port)
        assertNull(defaultOpts.wsPort)

        val guiOpts = parseServerArgs(
            arrayOf("--game", "games/demo", "--ws-port", "7002", "--data", "custom-data", "--gui", "--dev-login"),
            envWsPort = null,
            envDevLogin = false
        )
        assertTrue(guiOpts.gui)
        assertTrue(guiOpts.devLogin)
        assertFalse(guiOpts.exitOnStdinEof)
        assertEquals(7002, guiOpts.wsPort)
        assertEquals(Paths.get("games/demo"), guiOpts.gameDir)
        assertEquals(Paths.get("custom-data"), guiOpts.dataDir)

        val hostOpts = parseServerArgs(
            arrayOf("--ws-port", "7002", "--exit-on-stdin-eof"),
            envWsPort = null,
            envDevLogin = false
        )
        assertEquals(7002, hostOpts.wsPort)
        assertTrue(hostOpts.exitOnStdinEof)
    }

    @Test
    fun `server lifecycle transitions cleanly between running and stopped`() {
        val info = ServerGuiInfo(
            gameName = "Demo World",
            tcpPort = 7001,
            webSocketPort = 7002,
            adminPort = null,
            tlsMode = TlsMode.OFF,
            gameDir = Paths.get("games/blank"),
            dataDir = Paths.get("server-data"),
            devLogin = false
        )
        val backend = FakeBackend()
        var running = true
        var exits = 0
        val lifecycle = object : ServerLifecycle {
            override fun isRunning(): Boolean = running
            override fun currentInfo(): ServerGuiInfo = info
            override fun currentBackend(): AdminBackend? = if (running) backend else null
            override fun saveWorld(): Boolean = running
            override fun startServer(): ServerGuiInfo {
                running = true
                return info
            }
            override fun stopServer() {
                running = false
            }
            override fun exitApplication() {
                running = false
                exits++
            }
        }

        assertTrue(lifecycle.isRunning())
        assertTrue(lifecycle.saveWorld())
        assertEquals(backend, lifecycle.currentBackend())

        lifecycle.stopServer()
        assertFalse(lifecycle.isRunning())
        assertFalse(lifecycle.saveWorld())
        assertNull(lifecycle.currentBackend())

        lifecycle.startServer()
        assertTrue(lifecycle.isRunning())
        assertEquals(backend, lifecycle.currentBackend())

        lifecycle.exitApplication()
        assertFalse(lifecycle.isRunning())
        assertEquals(1, exits)
    }
}
