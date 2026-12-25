package com.morgana.protocol

import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNotNull
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class PluginUiPacketsTest {
    private val window = PluginWindowDto(
        id = "stocks:board",
        title = "Stock board",
        lines = listOf("Prices change every minute."),
        rows = listOf(PluginWindowRow("ACME", "12 gold"), PluginWindowRow("Globex", "40 gold")),
        buttons = listOf(PluginWindowButton("buy-acme", "Buy ACME"), PluginWindowButton("sell-acme", "Sell ACME", enabled = false))
    )

    @Test
    fun `plugin packets round-trip through JSON and CBOR`() {
        val server = listOf<ServerPacket>(
            ServerPacket.PluginWindow(window),
            ServerPacket.PluginWindowClose("stocks:board"),
            ServerPacket.PluginMessage("stocks:tick", mapOf("acme" to "12"))
        )
        for (p in server) {
            assertEquals(p, PacketCodec.decodeServerJson(PacketCodec.encodeServerJson(p)))
            assertEquals(p, PacketCodec.decodeServerCbor(PacketCodec.encodeServerCbor(p)))
        }
        val client = listOf<ClientPacket>(
            ClientPacket.PluginAction("stocks:board", "buy-acme", mapOf("qty" to "3")),
            ClientPacket.PluginWindowClosed("stocks:board"),
            ClientPacket.PluginMessage("stocks:order", mapOf("qty" to "3"))
        )
        for (p in client) {
            assertEquals(p, PacketCodec.decodeClientJson(PacketCodec.encodeClientJson(p)))
            assertEquals(p, PacketCodec.decodeClientCbor(PacketCodec.encodeClientCbor(p)))
        }
    }

    @Test
    fun `an older client decodes the new server packets as Unknown instead of failing`() {
        // A client that does not know "s_plugin_window" sees an unrecognised discriminator.
        val json = PacketCodec.encodeServerJson(ServerPacket.PluginWindow(window)).replace("s_plugin_window", "s_from_the_future")
        assertTrue(PacketCodec.decodeServerJson(json) is ServerPacket.Unknown)
    }

    @Test
    fun `window limits are checked in plain words`() {
        assertNull(window.problem())
        assertNotNull(window.copy(id = "").problem())
        assertNotNull(window.copy(inputs = List(PluginWindowDto.MAX_INPUTS + 1) { PluginWindowInput("i$it") }).problem())
        assertNotNull(window.copy(inputs = listOf(PluginWindowInput("a", maxLength = 0))).problem())
        assertTrue(window.copy(inputs = listOf(PluginWindowInput("a"), PluginWindowInput("a"))).problem()!!.contains("unique"))
        assertNotNull(window.copy(title = "t".repeat(PluginWindowDto.MAX_TITLE + 1)).problem())
        assertNotNull(window.copy(lines = List(PluginWindowDto.MAX_LINES + 1) { "x" }).problem())
        assertNotNull(window.copy(rows = List(PluginWindowDto.MAX_ROWS + 1) { PluginWindowRow("a") }).problem())
        assertNotNull(window.copy(buttons = List(PluginWindowDto.MAX_BUTTONS + 1) { PluginWindowButton("b$it", "x") }).problem())
        assertTrue(window.copy(buttons = listOf(PluginWindowButton("a", "x"), PluginWindowButton("a", "y"))).problem()!!.contains("unique"))
    }

    @Test
    fun `standard clients advertise plugin ui`() {
        assertTrue(ProtocolCapabilities.PLUGIN_UI in ProtocolCapabilities.DEFAULT_CLIENT_CAPABILITIES)
    }

    @Test
    fun `rich plugin window fields round-trip and are validated`() {
        val rich = window.copy(
            layout = "wide",
            closable = false,
            cardColumns = 3,
            tabs = listOf(PluginWindowTab("overview", "Overview", active = true), PluginWindowTab("log", "Log")),
            bars = listOf(PluginWindowBar("Hull", 40, 100, "#38bdf8", "40/100")),
            cards = listOf(PluginWindowCard("c1", "Card", "Sub", badge = "NEW", badgeColor = "#22c55e", iconId = 4, barValue = 5, barMax = 10, barColor = "#f59e0b", color = "#6366f1", action = "pick:1", selected = true)),
            rows = listOf(PluginWindowRow("Item", "x2", action = "use:1", iconId = 2, spriteId = 3, barValue = 1, barMax = 4, barColor = "#38bdf8", badge = "RARE", badgeColor = "#eab308", color = "#94a3b8")),
            buttons = listOf(PluginWindowButton("ok", "OK", color = "#22c55e", iconId = 7))
        )
        assertNull(rich.problem())
        val pkt: ServerPacket = ServerPacket.PluginWindow(rich)
        assertEquals(pkt, PacketCodec.decodeServerJson(PacketCodec.encodeServerJson(pkt)))
        assertEquals(pkt, PacketCodec.decodeServerCbor(PacketCodec.encodeServerCbor(pkt)))
        assertNotNull(rich.copy(layout = "huge").problem())
        assertNotNull(rich.copy(cardColumns = 7).problem())
        assertTrue(rich.copy(tabs = listOf(PluginWindowTab("a", "A"), PluginWindowTab("a", "B"))).problem()!!.contains("unique"))
        assertTrue(rich.copy(cards = listOf(PluginWindowCard("a", "A"), PluginWindowCard("a", "B"))).problem()!!.contains("unique"))
        assertNotNull(rich.copy(bars = listOf(PluginWindowBar("HP", 1, -1))).problem())
        assertNotNull(rich.copy(bars = listOf(PluginWindowBar("HP", 1, 10, color = "nothex"))).problem())
    }

    @Test
    fun `retained canvas fields round-trip and are validated`() {
        val node = PluginWindowCanvasNode(
            id = "card_1",
            kind = "card",
            x = 120f,
            y = 420f,
            w = 140f,
            h = 180f,
            zIndex = 2,
            alpha = 0.9f,
            rotationDeg = -5f,
            text = "Fireball",
            subtitle = "Deal 8",
            color = "#ef4444",
            bgColor = "#1e293b",
            picture = "pictures/fire.png",
            draggable = true,
            dragGroup = "spell",
            tweenMs = 250,
            easing = "ease_in_out",
            hoverScale = 1.15f
        )
        val zone = PluginWindowCanvasNode(
            id = "enemy_slot",
            kind = "drop_zone",
            x = 400f,
            y = 120f,
            w = 180f,
            h = 200f,
            dropTarget = true,
            acceptGroup = "spell",
            dropAction = "play_card"
        )
        val canvasWin = window.copy(
            layout = "fullscreen",
            backdrop = "transparent",
            canvasWidth = 1280,
            canvasHeight = 720,
            canvasNodes = listOf(node, zone)
        )
        assertNull(canvasWin.problem())
        val pkt: ServerPacket = ServerPacket.PluginWindow(canvasWin)
        assertEquals(pkt, PacketCodec.decodeServerJson(PacketCodec.encodeServerJson(pkt)))
        assertEquals(pkt, PacketCodec.decodeServerCbor(PacketCodec.encodeServerCbor(pkt)))

        assertNotNull(canvasWin.copy(backdrop = "blur").problem())
        assertNotNull(canvasWin.copy(canvasWidth = 50).problem())
        assertNotNull(canvasWin.copy(canvasNodes = listOf(node.copy(kind = "unknown"))).problem())
        assertNotNull(canvasWin.copy(canvasNodes = listOf(node.copy(picture = "../escape.png"))).problem())
        assertNotNull(canvasWin.copy(canvasNodes = listOf(node.copy(easing = "spring"))).problem())
        assertNotNull(canvasWin.copy(canvasNodes = listOf(node.copy(alpha = 1.5f))).problem())
        assertTrue(canvasWin.copy(canvasNodes = listOf(node, node)).problem()!!.contains("unique"))
    }
}
