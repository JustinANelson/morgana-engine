package com.morgana.server.plugins

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.script.ScriptCommandDefinition
import com.morgana.domain.script.ScriptCommandResult
import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.script.ScriptWindow
import com.morgana.domain.script.ScriptWindowButton
import com.morgana.domain.script.ScriptWindowInput
import com.morgana.domain.script.ScriptWindowRow
import com.morgana.protocol.ChatChannel
import com.morgana.protocol.PluginWindowRow
import com.morgana.domain.sim.WorldSimulation
import com.morgana.persistence.MorganaDataStore
import com.morgana.protocol.ClientPacket
import com.morgana.protocol.PROTOCOL_VERSION
import com.morgana.protocol.PluginWindowButton
import com.morgana.protocol.PluginWindowDto
import com.morgana.protocol.PluginWindowInput
import com.morgana.protocol.ProtocolCapabilities
import com.morgana.protocol.ServerPacket
import com.morgana.server.ClientSession
import com.morgana.server.EventHookRegistry
import com.morgana.server.MorganaServerHook
import com.morgana.server.MorganaWorldCoordinator
import com.morgana.server.OwnerPolicy
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertThrows
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Path

class PluginUiTest {

    private class FakeSession(override val sessionId: String) : ClientSession {
        override var characterId: String? = null
        val sent = mutableListOf<ServerPacket>()
        override fun send(packet: ServerPacket) { sent += packet }
        override fun close(reason: String) {}
    }

    private class Recorder : MorganaServerHook {
        override val pluginId = "stocks"
        val actions = mutableListOf<Pair<String, String>>()
        val closed = mutableListOf<String>()
        val messages = mutableListOf<Pair<String, Map<String, String>>>()
        override fun onPluginAction(character: CharacterState, windowId: String, buttonId: String, values: Map<String, String>, sim: WorldSimulation) {
            actions += windowId to buttonId
            lastValues = values
        }
        var lastValues: Map<String, String> = emptyMap()
        override fun onPluginWindowClosed(character: CharacterState, windowId: String, sim: WorldSimulation) { closed += windowId }
        override fun onPluginMessage(character: CharacterState, channel: String, payload: Map<String, String>, sim: WorldSimulation) { messages += channel to payload }
    }

    private val window = PluginWindowDto(
        "stocks:board", "Board",
        buttons = listOf(PluginWindowButton("buy", "Buy"), PluginWindowButton("off", "Off", enabled = false)),
        inputs = listOf(PluginWindowInput("qty", "How many", maxLength = 5))
    )

    private fun coordinator(dir: Path) = MorganaWorldCoordinator(MorganaDataStore(dir), ownerPolicy = OwnerPolicy(dir) { null })

    private fun login(c: MorganaWorldCoordinator, name: String, capabilities: List<String>): FakeSession {
        val s = FakeSession("s-$name")
        c.onSessionConnected(s)
        c.handleClientPacket(s, ClientPacket.Authenticate(name, "pw", true, 3, protocolVersion = PROTOCOL_VERSION, capabilities = capabilities))
        return s
    }

    @Test
    fun `windows reach clients that advertise plugin ui and are tracked per player`(@TempDir dir: Path) {
        val c = coordinator(dir)
        val modern = login(c, "Modern", ProtocolCapabilities.DEFAULT_CLIENT_CAPABILITIES)
        val old = login(c, "Old", ProtocolCapabilities.DEFAULT_CLIENT_CAPABILITIES - ProtocolCapabilities.PLUGIN_UI)
        val modernId = c.simulation.players.values.first { it.name == "Modern" }.id
        val oldId = c.simulation.players.values.first { it.name == "Old" }.id

        assertTrue(c.openPluginWindow(modernId, window))
        assertFalse(c.openPluginWindow(oldId, window), "a client without plugin_ui is not sent the window")
        assertTrue(modern.sent.any { it is ServerPacket.PluginWindow && it.window.id == "stocks:board" })
        assertTrue(old.sent.none { it is ServerPacket.PluginWindow })
        assertEquals(setOf("stocks:board"), c.openPluginWindowIds(modernId))
        assertTrue(c.sendPluginMessage(modernId, "stocks:tick", mapOf("a" to "1")))
        assertFalse(c.sendPluginMessage(oldId, "stocks:tick", emptyMap()))
        assertTrue(c.closePluginWindow(modernId, "stocks:board"))
        assertTrue(modern.sent.any { it is ServerPacket.PluginWindowClose })
        assertTrue(c.openPluginWindowIds(modernId).isEmpty())
    }

    @Test
    fun `button presses only count for open windows and enabled buttons`(@TempDir dir: Path) {
        val c = coordinator(dir)
        val rec = Recorder()
        c.hookRegistry.register(rec)
        val s = login(c, "Modern", ProtocolCapabilities.DEFAULT_CLIENT_CAPABILITIES)
        val id = c.simulation.players.values.single().id

        c.handleClientPacket(s, ClientPacket.PluginAction("stocks:board", "buy"))
        assertTrue(rec.actions.isEmpty(), "no window is open yet")

        c.openPluginWindow(id, window)
        c.handleClientPacket(s, ClientPacket.PluginAction("stocks:board", "buy"))
        c.handleClientPacket(s, ClientPacket.PluginAction("stocks:board", "off"))
        c.handleClientPacket(s, ClientPacket.PluginAction("stocks:board", "invented"))
        c.handleClientPacket(s, ClientPacket.PluginAction("other:window", "buy"))
        assertEquals(listOf("stocks:board" to "buy"), rec.actions)

        c.handleClientPacket(s, ClientPacket.PluginWindowClosed("stocks:board"))
        c.handleClientPacket(s, ClientPacket.PluginWindowClosed("stocks:board"))
        assertEquals(listOf("stocks:board"), rec.closed, "closing reports once")
        c.handleClientPacket(s, ClientPacket.PluginAction("stocks:board", "buy"))
        assertEquals(1, rec.actions.size, "a closed window takes no more presses")
    }

    @Test
    fun `input text reaches the hook cut to its limit and only for the window's own inputs`(@TempDir dir: Path) {
        val c = coordinator(dir)
        val rec = Recorder()
        c.hookRegistry.register(rec)
        val s = login(c, "Modern", ProtocolCapabilities.DEFAULT_CLIENT_CAPABILITIES)
        c.openPluginWindow(c.simulation.players.values.single().id, window)
        c.handleClientPacket(s, ClientPacket.PluginAction("stocks:board", "buy", mapOf("qty" to "1234567", "evil" to "x")))
        assertEquals(mapOf("qty" to "12345"), rec.lastValues)
        c.handleClientPacket(s, ClientPacket.PluginAction("stocks:board", "buy"))
        assertEquals(emptyMap<String, String>(), rec.lastValues, "a missing input is simply absent")
    }

    @Test
    fun `disabling a plugin closes the windows it opened`() {
        val closed = mutableListOf<String>()
        val bridge = object : PluginUiBridge {
            override fun sendMessage(characterId: String, channel: String, payload: Map<String, String>) = true
            override fun openWindow(characterId: String, window: PluginWindowDto) = true
            override fun closeWindow(characterId: String, windowId: String) = closed.add("$characterId/$windowId")
        }
        val dir = java.nio.file.Files.createTempDirectory("plugin-ui2")
        java.util.jar.JarOutputStream(java.nio.file.Files.newOutputStream(dir.resolve("s.jar"))).use { out ->
            out.putNextEntry(java.util.jar.JarEntry(PluginManifest.FILE_NAME))
            out.write("""{"id":"stocks","apiVersion":$PLUGIN_API_VERSION,"main":"${RecordingPlugin::class.java.name}"}""".toByteArray())
            out.closeEntry()
        }
        val manager = PluginManager(dir, EventHookRegistry(), ui = bridge)
        manager.loadAll()
        val ctx = RecordingPlugin.lastContext!!
        ctx.openWindow("c1", window)
        ctx.openWindow("c2", window)
        ctx.closeWindow("c2", "stocks:board")
        closed.clear()
        manager.disable("stocks")
        assertEquals(listOf("c1/stocks:board"), closed, "only windows still open are closed")
    }

    @Test
    fun `plugin messages from a client reach hooks and oversize ones do not`(@TempDir dir: Path) {
        val c = coordinator(dir)
        val rec = Recorder()
        c.hookRegistry.register(rec)
        val s = login(c, "Modern", ProtocolCapabilities.DEFAULT_CLIENT_CAPABILITIES)
        c.handleClientPacket(s, ClientPacket.PluginMessage("stocks:order", mapOf("qty" to "3")))
        c.handleClientPacket(s, ClientPacket.PluginMessage("stocks:order", mapOf("qty" to "x".repeat(5000))))
        assertEquals(listOf("stocks:order" to mapOf("qty" to "3")), rec.messages)
    }

    @Test
    fun `a plugin can only use its own namespace and sane window sizes`() {
        val sent = mutableListOf<String>()
        val bridge = object : PluginUiBridge {
            override fun sendMessage(characterId: String, channel: String, payload: Map<String, String>) = sent.add("msg:$channel")
            override fun openWindow(characterId: String, window: PluginWindowDto) = sent.add("win:${window.id}")
            override fun closeWindow(characterId: String, windowId: String) = sent.add("close:$windowId")
        }
        val dir = java.nio.file.Files.createTempDirectory("plugin-ui")
        java.util.jar.JarOutputStream(java.nio.file.Files.newOutputStream(dir.resolve("s.jar"))).use { out ->
            out.putNextEntry(java.util.jar.JarEntry(PluginManifest.FILE_NAME))
            out.write("""{"id":"stocks","apiVersion":$PLUGIN_API_VERSION,"main":"${RecordingPlugin::class.java.name}"}""".toByteArray())
            out.closeEntry()
        }
        val manager = PluginManager(dir, EventHookRegistry(), ui = bridge)
        manager.loadAll()
        val ctx = RecordingPlugin.lastContext!!
        assertTrue(ctx.openWindow("c1", window))
        assertTrue(ctx.sendMessage("c1", "stocks:tick"))
        assertTrue(ctx.closeWindow("c1", "stocks:board"))
        assertEquals(listOf("win:stocks:board", "msg:stocks:tick", "close:stocks:board"), sent)
        assertThrows(IllegalArgumentException::class.java) { ctx.openWindow("c1", window.copy(id = "other:board")) }
        assertThrows(IllegalArgumentException::class.java) { ctx.sendMessage("c1", "other:tick") }
        assertThrows(IllegalArgumentException::class.java) { ctx.openWindow("c1", window.copy(title = "t".repeat(500))) }
        manager.close()
    }

    @Test
    fun `a script window is shown as a plugin window and its buttons and rows run the script's hook`(@TempDir dir: Path) {
        val c = coordinator(dir)
        val rec = Recorder()
        c.hookRegistry.register(rec)
        val presses = mutableListOf<Map<String, String>>()
        val reg = c.simulation.scripts.registry
        reg.registerCommand(ScriptCommandDefinition("board") { player, _, _ ->
            ScriptCommandResult(true, effects = listOf(ScriptEffect.OpenWindow(player.id, ScriptWindow("board", "The Board",
                rows = listOf(ScriptWindowRow("Thread one", "juno.dat", action = "open:1")),
                buttons = listOf(ScriptWindowButton("close", "Close")),
                inputs = listOf(ScriptWindowInput("text", maxLength = 4)),
                hook = "board_hook"))))
        })
        reg.registerEventCommand("board_hook") { player, _, params, _ ->
            presses += params
            if (params["button"] == "close") listOf(ScriptEffect.CloseWindow(player.id, "board")) else emptyList()
        }
        val s = login(c, "Modern", ProtocolCapabilities.DEFAULT_CLIENT_CAPABILITIES)
        c.handleClientPacket(s, ClientPacket.SendChat(ChatChannel.MAP, "/board"))
        val shown = s.sent.filterIsInstance<ServerPacket.PluginWindow>().single().window
        assertEquals("script:board", shown.id)
        assertEquals("open:1", shown.rows.single().action)

        c.handleClientPacket(s, ClientPacket.PluginAction("script:board", "open:1", mapOf("text" to "hello")))
        c.handleClientPacket(s, ClientPacket.PluginAction("script:board", "open:2"))
        assertEquals(listOf(mapOf("text" to "hell", "window" to "board", "button" to "open:1")), presses, "a row action counts; an invented one does not")
        assertTrue(rec.actions.isEmpty(), "script windows do not reach Kotlin plugins")

        c.handleClientPacket(s, ClientPacket.PluginAction("script:board", "close"))
        assertTrue(s.sent.any { it is ServerPacket.PluginWindowClose && it.windowId == "script:board" })
        assertTrue(c.openPluginWindowIds(c.simulation.players.values.single().id).isEmpty())
    }

    @Test
    fun `a plugin window row with an action is pressable like a button`(@TempDir dir: Path) {
        val c = coordinator(dir)
        val rec = Recorder()
        c.hookRegistry.register(rec)
        val s = login(c, "Modern", ProtocolCapabilities.DEFAULT_CLIENT_CAPABILITIES)
        c.openPluginWindow(c.simulation.players.values.single().id,
            window.copy(rows = listOf(PluginWindowRow("AAPL", "12", action = "pick:aapl"), PluginWindowRow("Info"))))
        c.handleClientPacket(s, ClientPacket.PluginAction("stocks:board", "pick:aapl"))
        c.handleClientPacket(s, ClientPacket.PluginAction("stocks:board", ""))
        assertEquals(listOf("stocks:board" to "pick:aapl"), rec.actions)
    }

    @Test
    fun `tabs and enabled cards are pressable and closable false ignores client close`(@TempDir dir: Path) {
        val c = coordinator(dir)
        val rec = Recorder()
        c.hookRegistry.register(rec)
        val s = login(c, "Modern", ProtocolCapabilities.DEFAULT_CLIENT_CAPABILITIES)
        val pid = c.simulation.players.values.single().id
        c.openPluginWindow(
            pid,
            window.copy(
                closable = false,
                tabs = listOf(com.morgana.protocol.PluginWindowTab("tab1", "Tab 1", active = true)),
                cards = listOf(
                    com.morgana.protocol.PluginWindowCard("c1", "Go", action = "pick:c1", enabled = true),
                    com.morgana.protocol.PluginWindowCard("c2", "Locked", action = "pick:c2", enabled = false)
                )
            )
        )
        c.handleClientPacket(s, ClientPacket.PluginAction("stocks:board", "tab1"))
        c.handleClientPacket(s, ClientPacket.PluginAction("stocks:board", "pick:c1"))
        c.handleClientPacket(s, ClientPacket.PluginAction("stocks:board", "pick:c2"))
        assertEquals(listOf("stocks:board" to "tab1", "stocks:board" to "pick:c1"), rec.actions)

        c.handleClientPacket(s, ClientPacket.PluginWindowClosed("stocks:board"))
        assertEquals(setOf("stocks:board"), c.openPluginWindowIds(pid), "closable=false ignores client close")
        assertTrue(rec.closed.isEmpty())
    }

    @Test
    fun `canvas node clicks and validated drag-and-drop actions forward safely`(@TempDir dir: Path) {
        val c = coordinator(dir)
        val received = mutableListOf<Triple<String, String, Map<String, String>>>()
        c.hookRegistry.register(object : com.morgana.server.MorganaServerHook {
            override val pluginId: String = "stocks"
            override fun onPluginAction(player: com.morgana.domain.entity.CharacterState, windowId: String, buttonId: String, values: Map<String, String>, sim: com.morgana.domain.sim.WorldSimulation) {
                received += Triple(windowId, buttonId, values)
            }
        })
        val s = login(c, "Modern", ProtocolCapabilities.DEFAULT_CLIENT_CAPABILITIES)
        val pid = c.simulation.players.values.single().id
        c.openPluginWindow(
            pid,
            window.copy(
                canvasNodes = listOf(
                    com.morgana.protocol.PluginWindowCanvasNode(id = "c1", kind = "card", action = "inspect:c1", draggable = true, dragGroup = "spell"),
                    com.morgana.protocol.PluginWindowCanvasNode(id = "c2", kind = "card", draggable = true, dragGroup = "item"),
                    com.morgana.protocol.PluginWindowCanvasNode(id = "z1", kind = "drop_zone", dropTarget = true, acceptGroup = "spell", dropAction = "cast_on_z1")
                )
            )
        )
        // Valid click action
        c.handleClientPacket(s, ClientPacket.PluginAction("stocks:board", "inspect:c1", mapOf("node_id" to "c1")))
        // Valid drop matching acceptGroup
        c.handleClientPacket(s, ClientPacket.PluginAction("stocks:board", "cast_on_z1", mapOf("drag_id" to "c1", "drop_id" to "z1")))
        // Rejected: mismatched dragGroup ("item" vs "spell")
        c.handleClientPacket(s, ClientPacket.PluginAction("stocks:board", "cast_on_z1", mapOf("drag_id" to "c2", "drop_id" to "z1")))
        // Rejected: missing drag_id / invented drop_id
        c.handleClientPacket(s, ClientPacket.PluginAction("stocks:board", "cast_on_z1", mapOf("drop_id" to "z1")))
        c.handleClientPacket(s, ClientPacket.PluginAction("stocks:board", "cast_on_z1", mapOf("drag_id" to "c1", "drop_id" to "nope")))

        assertEquals(
            listOf(
                Triple("stocks:board", "inspect:c1", mapOf("node_id" to "c1")),
                Triple("stocks:board", "cast_on_z1", mapOf("drag_id" to "c1", "drop_id" to "z1", "drag_group" to "spell"))
            ),
            received
        )
    }
}
