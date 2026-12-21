package com.morgana.server.gui

import com.morgana.server.MorganaServerRuntime
import com.morgana.server.admin.AdminBackend
import com.morgana.server.admin.AdminResult
import com.morgana.server.admin.AdminStatus
import com.morgana.server.admin.CoordinatorAdminBackend
import org.slf4j.LoggerFactory
import java.awt.BorderLayout
import java.awt.Color
import java.awt.Desktop
import java.awt.Dimension
import java.awt.FlowLayout
import java.awt.Font
import java.awt.GraphicsEnvironment
import java.awt.GridLayout
import java.awt.event.KeyAdapter
import java.awt.event.KeyEvent
import java.awt.event.WindowAdapter
import java.awt.event.WindowEvent
import java.net.URI
import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import java.util.concurrent.CompletableFuture
import java.util.concurrent.Executors
import java.util.concurrent.ScheduledExecutorService
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicBoolean
import javax.swing.BorderFactory
import javax.swing.BoxLayout
import javax.swing.JButton
import javax.swing.JCheckBox
import javax.swing.JComboBox
import javax.swing.JFrame
import javax.swing.JLabel
import javax.swing.JOptionPane
import javax.swing.JPanel
import javax.swing.JScrollPane
import javax.swing.JTextField
import javax.swing.JTextPane
import javax.swing.SwingUtilities
import javax.swing.UIManager
import javax.swing.WindowConstants
import javax.swing.border.EmptyBorder
import javax.swing.event.DocumentEvent
import javax.swing.event.DocumentListener
import javax.swing.text.SimpleAttributeSet
import javax.swing.text.StyleConstants


internal fun ServerGuiWindow.scheduleRefresh() {
    executor.scheduleWithFixedDelay({
        if (closed.get()) return@scheduleWithFixedDelay
        try {
            val running = lifecycle.isRunning()
            val latestInfo = lifecycle.currentInfo()
            val activeBackend = if (running) lifecycle.currentBackend() else null
            val status = activeBackend?.status()

            SwingUtilities.invokeLater {
                if (closed.get()) return@invokeLater
                if (latestInfo != info) {
                    info = latestInfo
                    frame.title = "${info.gameName} — Morgana Server (${formatPortsSummary(info)})"
                    portsLabel.text = formatPortsSummary(info)
                }
                if (!transitioning.get()) {
                    applyLifecycleUiState(if (running) ServerGuiWindow.LifecycleUiState.RUNNING else ServerGuiWindow.LifecycleUiState.STOPPED)
                }
                if (status == null) {
                    latestOnlineCount = 0
                    updateStoppedDashboard()
                } else {
                    latestOnlineCount = status.playersOnline
                    updateDashboard(status)
                }
                refreshLogsIfNeeded()
            }
        } catch (t: Throwable) {
            ServerGuiWindow.LOG.debug("GUI refresh failed", t)
        }
    }, 0, 1, TimeUnit.SECONDS)
}

internal fun ServerGuiWindow.updateStoppedDashboard() {
    kpiPlayers.text = "0"
    kpiTick.text = "\u2014"
    kpiTick.foreground = ServerGuiWindow.FG_MUTED
    kpiUptime.text = "Stopped"
    footerTick.text = "Server stopped"
}

internal fun ServerGuiWindow.updateDashboard(status: AdminStatus) {
    kpiPlayers.text = status.playersOnline.toString()
    kpiTick.text = "${"%.2f".format(status.tickAvgMs)} / ${"%.2f".format(status.tickMaxMs)} ms"
    kpiTick.foreground = if (status.tickAvgMs > 40.0) ServerGuiWindow.ACCENT_RED else ServerGuiWindow.FG_BRIGHT
    kpiUptime.text = formatUptime(status.uptimeSeconds)
    kpiHeap.text = "${status.heapUsedMb} / ${status.heapMaxMb} MB"
    kpiWorld.text = "${status.maps} maps | ${status.accounts} accts | ${status.characters} chars"
    kpiModeration.text = "${status.openReports} rep | ${status.activeBans} ban | ${status.activeMutes} mute"
    footerTick.text = "Tick ${status.serverTick} | Protocol v${status.protocolVersion}"
}

internal fun ServerGuiWindow.refreshLogsIfNeeded(force: Boolean = false) {
    val currentVersion = logBuffer.latestVersion()
    val level = levelCombo.selectedItem?.toString() ?: "ALL"
    val filter = searchField.text ?: ""
    if (!force && currentVersion == lastRenderedLogVersion && level == lastLevelFilter && filter == lastSearchFilter) {
        return
    }
    lastRenderedLogVersion = currentVersion
    lastLevelFilter = level
    lastSearchFilter = filter

    val entries = logBuffer.snapshot(level, filter)
    val doc = consolePane.styledDocument
    doc.remove(0, doc.length)

    for (entry in entries) {
        val time = ServerGuiWindow.TIME_FORMAT.format(Instant.ofEpochMilli(entry.timestampMillis))
        val color = when (entry.level) {
            "ERROR" -> ServerGuiWindow.ACCENT_RED
            "WARN" -> ServerGuiWindow.ACCENT_AMBER
            "DEBUG", "TRACE" -> ServerGuiWindow.FG_MUTED
            else -> ServerGuiWindow.FG_TEXT
        }
        val attrs = SimpleAttributeSet().apply {
            StyleConstants.setForeground(this, color)
        }
        doc.insertString(doc.length, "$time [${entry.level}] ${entry.logger}: ${entry.message}\n", attrs)
    }

    if (autoScrollCheck.isSelected) {
        consolePane.caretPosition = doc.length
    }
}

internal fun ServerGuiWindow.submitCommand() {
    val raw = commandField.text.trim()
    if (raw.isEmpty()) return
    commandField.text = ""
    if (commandHistory.lastOrNull() != raw) {
        commandHistory.add(raw)
    }
    historyIndex = commandHistory.size
    logBuffer.append("INFO", "Console", "> $raw")
    refreshLogsIfNeeded(force = true)

    if (raw.equals("start", ignoreCase = true) && !lifecycle.isRunning()) {
        startServerAsync()
        return
    }
    if (raw.equals("restart", ignoreCase = true)) {
        restartServerAsync()
        return
    }

    val activeBackend = lifecycle.currentBackend()
    if (activeBackend == null) {
        logBuffer.append("WARN", "Console", "Server is stopped. Click Start Server or type 'start'.")
        refreshLogsIfNeeded(force = true)
        setStatus("Server is stopped.", ok = false)
        return
    }

    val cmds = ServerConsoleCommands(
        backend = activeBackend,
        onSave = { lifecycle.saveWorld() },
        onStop = { stopServerAsync() },
        onRestart = { restartServerAsync() }
    )
    CompletableFuture.runAsync({
        val out = try {
            cmds.execute(raw)
        } catch (t: Throwable) {
            CommandOutput(false, listOf("Command failed: ${t.message ?: t::class.simpleName}"))
        }
        val level = if (out.ok) "INFO" else "WARN"
        out.lines.forEach { line -> logBuffer.append(level, "Console", line) }
        SwingUtilities.invokeLater {
            if (!closed.get()) {
                refreshLogsIfNeeded(force = true)
                setStatus(out.lines.lastOrNull() ?: "Done.", out.ok)
            }
        }
    }, executor)
}

internal fun ServerGuiWindow.navigateHistory(delta: Int) {
    if (commandHistory.isEmpty()) return
    historyIndex = (historyIndex + delta).coerceIn(0, commandHistory.size)
    commandField.text = if (historyIndex == commandHistory.size) "" else commandHistory[historyIndex]
}

internal fun ServerGuiWindow.runBackendAction(pendingMessage: String, block: (AdminBackend) -> AdminResult) {
    runAsync(pendingMessage) {
        val activeBackend = lifecycle.currentBackend() ?: return@runAsync AdminResult(false, "Server is stopped.")
        block(activeBackend)
    }
}

internal fun ServerGuiWindow.runAsync(pendingMessage: String, block: () -> AdminResult) {
    setStatus(pendingMessage, ok = true)
    CompletableFuture.runAsync({
        val res = try {
            block()
        } catch (t: Throwable) {
            AdminResult(false, t.message ?: t::class.simpleName ?: "Action failed.")
        }
        SwingUtilities.invokeLater {
            if (!closed.get()) {
                setStatus(res.message, res.ok)
            }
        }
    }, executor)
}

internal fun ServerGuiWindow.setStatus(message: String, ok: Boolean) {
    footerMessage.text = message
    footerMessage.foreground = if (ok) ServerGuiWindow.FG_MUTED else ServerGuiWindow.ACCENT_RED
}

internal fun ServerGuiWindow.openUrl(url: String) {
    try {
        if (Desktop.isDesktopSupported()) {
            Desktop.getDesktop().browse(URI(url))
        } else {
            setStatus("Open in browser: $url", ok = true)
        }
    } catch (t: Throwable) {
        setStatus("Could not open browser: ${t.message}", ok = false)
    }
}

internal fun ServerGuiWindow.onStartStopClicked() {
    if (transitioning.get()) return
    if (lifecycle.isRunning()) {
        confirmAndStopServer()
    } else {
        startServerAsync()
    }
}

internal fun ServerGuiWindow.confirmAndStopServer() {
    val msg = if (latestOnlineCount > 0) {
        "There are currently $latestOnlineCount player(s) online.\nSave world state and stop the server?"
    } else {
        "Save world state and stop the server?"
    }
    val choice = JOptionPane.showConfirmDialog(
        frame,
        msg,
        "Stop Server",
        JOptionPane.YES_NO_OPTION,
        JOptionPane.WARNING_MESSAGE
    )
    if (choice == JOptionPane.YES_OPTION) {
        stopServerAsync()
    }
}

internal fun ServerGuiWindow.confirmAndRestartServer() {
    if (transitioning.get()) return
    val msg = if (latestOnlineCount > 0) {
        "There are currently $latestOnlineCount player(s) online.\nSave world state and restart the server?"
    } else {
        "Save world state and restart the server?"
    }
    val choice = JOptionPane.showConfirmDialog(
        frame,
        msg,
        "Restart Server",
        JOptionPane.YES_NO_OPTION,
        JOptionPane.QUESTION_MESSAGE
    )
    if (choice == JOptionPane.YES_OPTION) {
        restartServerAsync()
    }
}

internal fun ServerGuiWindow.stopServerAsync() {
    if (!transitioning.compareAndSet(false, true)) return
    SwingUtilities.invokeLater {
        if (!closed.get()) {
            applyLifecycleUiState(ServerGuiWindow.LifecycleUiState.STOPPING)
            setStatus("Stopping server...", ok = true)
        }
    }
    CompletableFuture.runAsync({
        try {
            lifecycle.stopServer()
            logBuffer.append("INFO", "ServerGui", "Server stopped.")
            SwingUtilities.invokeLater {
                if (!closed.get()) {
                    latestOnlineCount = 0
                    updateStoppedDashboard()
                    refreshLogsIfNeeded(force = true)
                    applyLifecycleUiState(ServerGuiWindow.LifecycleUiState.STOPPED)
                    setStatus("Server stopped.", ok = true)
                }
            }
        } catch (t: Throwable) {
            logBuffer.append("ERROR", "ServerGui", "Failed to stop server: ${t.message ?: t::class.simpleName}")
            SwingUtilities.invokeLater {
                if (!closed.get()) {
                    refreshLogsIfNeeded(force = true)
                    applyLifecycleUiState(if (lifecycle.isRunning()) ServerGuiWindow.LifecycleUiState.RUNNING else ServerGuiWindow.LifecycleUiState.STOPPED)
                    setStatus("Stop failed: ${t.message ?: t::class.simpleName}", ok = false)
                }
            }
        } finally {
            transitioning.set(false)
        }
    }, executor)
}

internal fun ServerGuiWindow.startServerAsync() {
    if (!transitioning.compareAndSet(false, true)) return
    SwingUtilities.invokeLater {
        if (!closed.get()) {
            applyLifecycleUiState(ServerGuiWindow.LifecycleUiState.STARTING)
            setStatus("Starting server...", ok = true)
        }
    }
    CompletableFuture.runAsync({
        try {
            val startedInfo = lifecycle.startServer()
            info = startedInfo
            logBuffer.append("INFO", "ServerGui", "Server started (${formatPortsSummary(startedInfo)}).")
            SwingUtilities.invokeLater {
                if (!closed.get()) {
                    frame.title = "${info.gameName} — Morgana Server (${formatPortsSummary(info)})"
                    portsLabel.text = formatPortsSummary(info)
                    applyLifecycleUiState(ServerGuiWindow.LifecycleUiState.RUNNING)
                    refreshLogsIfNeeded(force = true)
                    setStatus("Server started.", ok = true)
                }
            }
        } catch (t: Throwable) {
            logBuffer.append("ERROR", "ServerGui", "Failed to start server: ${t.message ?: t::class.simpleName}")
            SwingUtilities.invokeLater {
                if (!closed.get()) {
                    refreshLogsIfNeeded(force = true)
                    applyLifecycleUiState(if (lifecycle.isRunning()) ServerGuiWindow.LifecycleUiState.RUNNING else ServerGuiWindow.LifecycleUiState.STOPPED)
                    setStatus("Start failed: ${t.message ?: t::class.simpleName}", ok = false)
                }
            }
        } finally {
            transitioning.set(false)
        }
    }, executor)
}

internal fun ServerGuiWindow.restartServerAsync() {
    if (!transitioning.compareAndSet(false, true)) return
    SwingUtilities.invokeLater {
        if (!closed.get()) {
            applyLifecycleUiState(ServerGuiWindow.LifecycleUiState.STOPPING)
            setStatus("Restarting server...", ok = true)
        }
    }
    CompletableFuture.runAsync({
        try {
            if (lifecycle.isRunning()) lifecycle.stopServer()
            SwingUtilities.invokeLater {
                if (!closed.get()) applyLifecycleUiState(ServerGuiWindow.LifecycleUiState.STARTING)
            }
            val startedInfo = lifecycle.startServer()
            info = startedInfo
            logBuffer.append("INFO", "ServerGui", "Server restarted (${formatPortsSummary(startedInfo)}).")
            SwingUtilities.invokeLater {
                if (!closed.get()) {
                    frame.title = "${info.gameName} — Morgana Server (${formatPortsSummary(info)})"
                    portsLabel.text = formatPortsSummary(info)
                    applyLifecycleUiState(ServerGuiWindow.LifecycleUiState.RUNNING)
                    refreshLogsIfNeeded(force = true)
                    setStatus("Server restarted.", ok = true)
                }
            }
        } catch (t: Throwable) {
            logBuffer.append("ERROR", "ServerGui", "Failed to restart server: ${t.message ?: t::class.simpleName}")
            SwingUtilities.invokeLater {
                if (!closed.get()) {
                    refreshLogsIfNeeded(force = true)
                    applyLifecycleUiState(if (lifecycle.isRunning()) ServerGuiWindow.LifecycleUiState.RUNNING else ServerGuiWindow.LifecycleUiState.STOPPED)
                    setStatus("Restart failed: ${t.message ?: t::class.simpleName}", ok = false)
                }
            }
        } finally {
            transitioning.set(false)
        }
    }, executor)
}

internal fun ServerGuiWindow.confirmAndExit() {
    if (!lifecycle.isRunning()) {
        CompletableFuture.runAsync({ lifecycle.exitApplication() }, executor)
        return
    }
    val msg = if (latestOnlineCount > 0) {
        "There are currently $latestOnlineCount player(s) online.\nSave world state, stop the server, and close the control panel?"
    } else {
        "Save world state, stop the server, and close the control panel?"
    }
    val choice = JOptionPane.showConfirmDialog(
        frame,
        msg,
        "Close Server Control Panel",
        JOptionPane.YES_NO_OPTION,
        JOptionPane.WARNING_MESSAGE
    )
    if (choice == JOptionPane.YES_OPTION) {
        applyLifecycleUiState(ServerGuiWindow.LifecycleUiState.STOPPING)
        setStatus("Shutting down...", ok = true)
        CompletableFuture.runAsync({ lifecycle.exitApplication() }, executor)
    }
}

internal fun ServerGuiWindow.applyLifecycleUiState(state: ServerGuiWindow.LifecycleUiState) {
    val running = state == ServerGuiWindow.LifecycleUiState.RUNNING
    val idle = state == ServerGuiWindow.LifecycleUiState.RUNNING || state == ServerGuiWindow.LifecycleUiState.STOPPED
    reloadButton.isEnabled = running
    saveButton.isEnabled = running
    restartButton.isEnabled = idle
    workbenchButton?.isEnabled = true
    when (state) {
        ServerGuiWindow.LifecycleUiState.RUNNING -> {
            statusBadge.text = "RUNNING"
            statusBadge.background = ServerGuiWindow.ACCENT_GREEN_BG
            statusBadge.foreground = ServerGuiWindow.ACCENT_GREEN
            startStopButton.text = "Stop Server"
            startStopButton.background = ServerGuiWindow.ACCENT_RED_BG
            startStopButton.foreground = ServerGuiWindow.ACCENT_RED
            startStopButton.border = BorderFactory.createCompoundBorder(
                BorderFactory.createLineBorder(Color(0x7F, 0x1D, 0x1D)),
                EmptyBorder(5, 10, 5, 10)
            )
            startStopButton.isEnabled = true
        }
        ServerGuiWindow.LifecycleUiState.STOPPING -> {
            statusBadge.text = "STOPPING"
            statusBadge.background = ServerGuiWindow.BG_ELEVATED
            statusBadge.foreground = ServerGuiWindow.ACCENT_AMBER
            startStopButton.text = "Stopping..."
            startStopButton.isEnabled = false
        }
        ServerGuiWindow.LifecycleUiState.STOPPED -> {
            statusBadge.text = "STOPPED"
            statusBadge.background = ServerGuiWindow.ACCENT_RED_BG
            statusBadge.foreground = ServerGuiWindow.ACCENT_RED
            startStopButton.text = "Start Server"
            startStopButton.background = ServerGuiWindow.ACCENT_GREEN_BG
            startStopButton.foreground = ServerGuiWindow.ACCENT_GREEN
            startStopButton.border = BorderFactory.createCompoundBorder(
                BorderFactory.createLineBorder(Color(0x16, 0x65, 0x34)),
                EmptyBorder(5, 10, 5, 10)
            )
            startStopButton.isEnabled = true
        }
        ServerGuiWindow.LifecycleUiState.STARTING -> {
            statusBadge.text = "STARTING"
            statusBadge.background = ServerGuiWindow.BG_ELEVATED
            statusBadge.foreground = ServerGuiWindow.ACCENT_AMBER
            startStopButton.text = "Starting..."
            startStopButton.isEnabled = false
        }
    }
}
