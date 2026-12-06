package com.morgana.server.gui

import com.morgana.persistence.TlsMode
import java.nio.file.Path

/**
 * Static runtime metadata displayed by the optional server GUI.
 */
data class ServerGuiInfo(
    val gameName: String,
    val tcpPort: Int,
    val webSocketPort: Int?,
    val adminPort: Int?,
    val tlsMode: TlsMode,
    val gameDir: Path,
    val dataDir: Path,
    val devLogin: Boolean
)

/** Formats [seconds] as `Xd Xh Xm Xs` (omitting leading zero units). */
fun formatUptime(seconds: Long): String {
    val safe = seconds.coerceAtLeast(0L)
    val days = safe / 86400
    val hours = (safe % 86400) / 3600
    val mins = (safe % 3600) / 60
    val secs = safe % 60
    return buildString {
        if (days > 0) append("${days}d ")
        if (days > 0 || hours > 0) append("${hours}h ")
        if (days > 0 || hours > 0 || mins > 0) append("${mins}m ")
        append("${secs}s")
    }
}

/** Formats active transport ports into a concise badge string. */
fun formatPortsSummary(info: ServerGuiInfo): String {
    val parts = mutableListOf("TCP ${info.tcpPort}")
    info.webSocketPort?.let { parts += "WS $it" }
    info.adminPort?.let { parts += "Admin $it" }
    return parts.joinToString(" | ")
}
