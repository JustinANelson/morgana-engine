package com.morgana.server

import com.morgana.domain.validation.ContentReport
import com.morgana.protocol.PacketCodec
import com.morgana.protocol.ProtocolCapabilities
import com.morgana.protocol.ServerPacket

/**
 * Abstraction for an active client connection managed by the server.
 */
interface ClientSession {
    val sessionId: String
    var characterId: String?

    /** True when the client connected from the machine running the server (used only for the first-Owner bootstrap). */
    val isLoopback: Boolean get() = false

    /** The peer's network address, or null for in-process sessions. */
    val remoteInetAddress: java.net.InetAddress? get() = null

    /** True when this connection runs over TLS. */
    val isEncrypted: Boolean get() = false

    fun send(packet: ServerPacket)

    /**
     * Sends [packet] when the caller already has (or will share) its wire form: a broadcast encodes the packet once and every
     * recipient reuses the text. [encoded] is only called by sessions that put text on a wire; in-process sessions ignore it.
     */
    fun sendEncoded(packet: ServerPacket, encoded: () -> String) = send(packet)

    /** Sends a broadcast's [frame], encoded at most once per wire format however many recipients share it. */
    fun sendFrame(frame: SharedFrame) = sendEncoded(frame.packet) { frame.json }

    /**
     * Switches this session to binary CBOR frames ([ProtocolCapabilities.CBOR_FRAMES]) or back to JSON text. Only a WebSocket
     * connection can carry them; other sessions ignore it.
     */
    fun useBinaryFrames(on: Boolean) {}

    fun close(reason: String = "")
}

/** One broadcast packet and its wire forms, each worked out only when a recipient first needs it. Used on the tick thread only. */
class SharedFrame(val packet: ServerPacket) {
    val json: String by lazy(LazyThreadSafetyMode.NONE) { PacketCodec.encodeServerJson(packet) }
    val cbor: ByteArray by lazy(LazyThreadSafetyMode.NONE) { PacketCodec.cborFrameOf(json) }
}

internal val MODERATION_COMMANDS = setOf("kick", "mute", "unmute", "mutes", "ban", "unban", "bans", "report", "reports", "modlog")

/** Population and tick-time samples kept for the admin panel: one a minute, so three hours. */
/** Id prefix of windows Lua scripts open (`world.open_window`), so they never clash with a Kotlin plugin's `<pluginId>:<name>`. */
internal const val SCRIPT_WINDOW_PREFIX = "script:"

internal const val MAX_METRIC_SAMPLES = 180
/** Applied map patches kept for undo, and the most steps one patch may have (admin API limits, not gameplay). */
internal const val MAX_MAP_PATCH_UNDO = 32
internal const val MAX_MAP_PATCH_OPS = 500
/** Map patches use the content files' `_type` tags for both steps and tile attributes. */
internal val MAP_PATCH_JSON = kotlinx.serialization.json.Json { classDiscriminator = "_type"; ignoreUnknownKeys = false }

/** Entity moves are sent to each viewer in one packet every this many ticks. */
internal const val MOVE_BATCH_TICKS = 2L

internal val MODERATION_USAGE = mapOf(
    "kick" to "/kick <player> [reason]",
    "mute" to "/mute <player> <30m|12h|7d|perm> [reason]",
    "unmute" to "/unmute <player>",
    "ban" to "/ban <player> [30m|12h|7d|perm] [reason]",
    "unban" to "/unban <player>",
    "mutes" to "/mutes", "bans" to "/bans", "report" to "/report <player> <what happened>",
    "reports" to "/reports", "modlog" to "/modlog [player]"
)

/** The server ticks every 50 ms. */
internal const val TICKS_PER_SECOND = 20

/** How often (in ticks; 20 is one second) the simulation is told the real-world time for the scheduler. */
internal const val WALL_CLOCK_INTERVAL_TICKS = 20L

/** How often (in ticks) the server runs a lightweight Lua heartbeat check. */
internal const val SCRIPT_HEARTBEAT_INTERVAL_TICKS = 100L

/** Failed logins allowed per connection before it is closed. */
internal const val MAX_AUTH_FAILURES = 5

/** Outcome of a content hot-reload attempt. */
data class ContentReloadResult(
    val applied: Boolean,
    val changed: List<String>,
    val report: ContentReport,
    val summary: String
)
