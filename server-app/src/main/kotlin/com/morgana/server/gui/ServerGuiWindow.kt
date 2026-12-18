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

/**
 * Lifecycle bridge for controlling the dedicated server from [ServerGuiWindow]
 * and the Admin Workbench without closing either operator interface.
 */
interface ServerLifecycle {
    fun isRunning(): Boolean
    fun currentInfo(): ServerGuiInfo
    fun currentBackend(): AdminBackend?
    fun saveWorld(): Boolean
    fun startServer(): ServerGuiInfo
    fun stopServer()
    fun exitApplication()
}

/**
 * Slim native Swing operator window for the dedicated server (`--gui`).
 * Provides live Console & Logs, status KPIs, lifecycle controls, and one-click
 * launch into the browser-based Morgana Admin Workbench for Players, Accounts,
 * Moderation, Content Studio, World Inspector, and Profiler.
 */
class ServerGuiWindow private constructor(
    private val lifecycle: ServerLifecycle,
    private val logBuffer: ServerLogBuffer
) : AutoCloseable {

    private enum class LifecycleUiState {
        RUNNING,
        STOPPING,
        STOPPED,
        STARTING
    }

    @Volatile
    private var info: ServerGuiInfo = lifecycle.currentInfo()

    private val closed = AtomicBoolean(false)
    private val transitioning = AtomicBoolean(false)
    private val executor: ScheduledExecutorService = Executors.newSingleThreadScheduledExecutor { r ->
        Thread(r, "ServerGui-Refresh").apply { isDaemon = true }
    }

    private lateinit var frame: JFrame

    // Header & KPI labels
    private lateinit var statusBadge: JLabel
    private lateinit var portsLabel: JLabel
    private lateinit var reloadButton: JButton
    private lateinit var saveButton: JButton
    private lateinit var restartButton: JButton
    private var workbenchButton: JButton? = null
    private lateinit var startStopButton: JButton
    private lateinit var kpiPlayers: JLabel
    private lateinit var kpiTick: JLabel
    private lateinit var kpiUptime: JLabel
    private lateinit var kpiHeap: JLabel
    private lateinit var kpiWorld: JLabel
    private lateinit var kpiModeration: JLabel
    private lateinit var footerMessage: JLabel
    private lateinit var footerTick: JLabel

    // Console controls
    private lateinit var levelCombo: JComboBox<String>
    private lateinit var searchField: JTextField
    private lateinit var autoScrollCheck: JCheckBox
    private lateinit var consolePane: JTextPane
    private lateinit var commandField: JTextField
    private val commandHistory = mutableListOf<String>()
    private var historyIndex = -1
    private var lastRenderedLogVersion = -1L
    private var lastLevelFilter = "ALL"
    private var lastSearchFilter = ""

    @Volatile
    private var latestOnlineCount = 0

    private fun initUi() {
        applyDarkThemeDefaults()

        frame = JFrame("${info.gameName} — Morgana Server (${formatPortsSummary(info)})").apply {
            defaultCloseOperation = WindowConstants.DO_NOTHING_ON_CLOSE
            minimumSize = Dimension(800, 500)
            preferredSize = Dimension(960, 620)
            layout = BorderLayout(0, 0)
            contentPane.background = BG_DARK
        }

        frame.addWindowListener(object : WindowAdapter() {
            override fun windowClosing(e: WindowEvent) {
                confirmAndExit()
            }
        })

        val topPanel = JPanel().apply {
            layout = BoxLayout(this, BoxLayout.Y_AXIS)
            background = BG_DARK
            add(buildHeaderBar())
            add(buildKpiStrip())
        }

        frame.add(topPanel, BorderLayout.NORTH)
        frame.add(buildConsolePanel(), BorderLayout.CENTER)
        frame.add(buildFooterBar(), BorderLayout.SOUTH)

        frame.pack()
        frame.setLocationRelativeTo(null)
        applyLifecycleUiState(if (lifecycle.isRunning()) LifecycleUiState.RUNNING else LifecycleUiState.STOPPED)
        frame.isVisible = true

        refreshLogsIfNeeded()
        scheduleRefresh()
    }

    private fun buildHeaderBar(): JPanel {
        val bar = JPanel(BorderLayout(12, 0)).apply {
            background = BG_HEADER
            border = BorderFactory.createCompoundBorder(
                BorderFactory.createMatteBorder(0, 0, 1, 0, BORDER_COLOR),
                EmptyBorder(10, 14, 10, 14)
            )
        }

        val left = JPanel(FlowLayout(FlowLayout.LEFT, 10, 0)).apply {
            isOpaque = false
            val title = JLabel(info.gameName).apply {
                font = font.deriveFont(Font.BOLD, 16f)
                foreground = FG_BRIGHT
            }
            statusBadge = JLabel("RUNNING").apply {
                isOpaque = true
                background = ACCENT_GREEN_BG
                foreground = ACCENT_GREEN
                font = font.deriveFont(Font.BOLD, 11f)
                border = EmptyBorder(3, 8, 3, 8)
            }
            portsLabel = JLabel(formatPortsSummary(info)).apply {
                isOpaque = true
                background = BG_ELEVATED
                foreground = FG_MUTED
                font = font.deriveFont(12f)
                border = EmptyBorder(3, 8, 3, 8)
            }
            add(title)
            add(statusBadge)
            add(portsLabel)
        }

        val right = JPanel(FlowLayout(FlowLayout.RIGHT, 6, 0)).apply {
            isOpaque = false
            saveButton = actionButton("Save World") {
                runAsync("Saving world...") {
                    if (!lifecycle.isRunning()) {
                        AdminResult(false, "Server is stopped.")
                    } else if (lifecycle.saveWorld()) {
                        AdminResult(true, "Saved server state.")
                    } else {
                        AdminResult(false, "Save failed.")
                    }
                }
            }
            reloadButton = actionButton("Reload Content") {
                runBackendAction("Reloading content...") { it.reloadContent(ServerConsoleCommands.ACTOR) }
            }
            restartButton = actionButton("Restart") { confirmAndRestartServer() }
            add(saveButton)
            add(reloadButton)
            add(restartButton)
            info.webSocketPort?.let { ws ->
                add(actionButton("Open Wiki") { openUrl("http://127.0.0.1:$ws/wiki/") })
            }
            info.adminPort?.let { admin ->
                workbenchButton = accentButton("Open Workbench") {
                    val port = lifecycle.currentInfo().adminPort ?: admin
                    openUrl("http://127.0.0.1:$port/")
                }.apply {
                    toolTipText = "Open Morgana Admin Workbench at http://127.0.0.1:$admin/ (token in admin-token.txt)"
                }
                add(workbenchButton)
            }
            startStopButton = dangerButton("Stop Server") { onStartStopClicked() }
            add(startStopButton)
        }

        bar.add(left, BorderLayout.WEST)
        bar.add(right, BorderLayout.EAST)
        return bar
    }

    private fun buildKpiStrip(): JPanel {
        val strip = JPanel(GridLayout(1, 6, 8, 0)).apply {
            background = BG_DARK
            border = EmptyBorder(10, 14, 10, 14)
        }
        kpiPlayers = createKpiCard(strip, "ONLINE PLAYERS", "0")
        kpiTick = createKpiCard(strip, "TICK AVG / MAX", "0.00 / 0.00 ms")
        kpiUptime = createKpiCard(strip, "UPTIME", "0s")
        kpiHeap = createKpiCard(strip, "HEAP MEMORY", "0 / 0 MB")
        kpiWorld = createKpiCard(strip, "WORLD", "0 maps | 0 accts")
        kpiModeration = createKpiCard(strip, "MODERATION", "0 rep | 0 ban | 0 mute")
        return strip
    }

    private fun createKpiCard(parent: JPanel, label: String, initialValue: String): JLabel {
        val card = JPanel().apply {
            layout = BoxLayout(this, BoxLayout.Y_AXIS)
            background = BG_PANEL
            border = BorderFactory.createCompoundBorder(
                BorderFactory.createLineBorder(BORDER_COLOR),
                EmptyBorder(8, 10, 8, 10)
            )
        }
        val title = JLabel(label).apply {
            font = font.deriveFont(Font.BOLD, 10f)
            foreground = FG_MUTED
        }
        val value = JLabel(initialValue).apply {
            font = font.deriveFont(Font.BOLD, 14f)
            foreground = FG_BRIGHT
            border = EmptyBorder(4, 0, 0, 0)
        }
        card.add(title)
        card.add(value)
        parent.add(card)
        return value
    }

    private fun buildConsolePanel(): JPanel {
        val panel = JPanel(BorderLayout(0, 8)).apply {
            background = BG_DARK
            border = EmptyBorder(0, 14, 10, 14)
        }

        val toolbar = JPanel(FlowLayout(FlowLayout.LEFT, 8, 0)).apply {
            isOpaque = false
            add(JLabel("Level:").apply { foreground = FG_MUTED })
            levelCombo = JComboBox(arrayOf("ALL", "INFO", "WARN", "ERROR")).apply {
                background = BG_ELEVATED
                foreground = FG_BRIGHT
                addActionListener { refreshLogsIfNeeded(force = true) }
            }
            add(levelCombo)

            add(JLabel("Filter:").apply { foreground = FG_MUTED })
            searchField = styledTextField(22).apply {
                document.addDocumentListener(object : DocumentListener {
                    override fun insertUpdate(e: DocumentEvent) = refreshLogsIfNeeded(force = true)
                    override fun removeUpdate(e: DocumentEvent) = refreshLogsIfNeeded(force = true)
                    override fun changedUpdate(e: DocumentEvent) = refreshLogsIfNeeded(force = true)
                })
            }
            add(searchField)

            autoScrollCheck = JCheckBox("Auto-scroll", true).apply {
                isOpaque = false
                foreground = FG_TEXT
            }
            add(autoScrollCheck)

            add(actionButton("Clear") {
                logBuffer.clear()
                refreshLogsIfNeeded(force = true)
            })
        }

        consolePane = JTextPane().apply {
            isEditable = false
            background = BG_CONSOLE
            foreground = FG_TEXT
            font = Font(Font.MONOSPACED, Font.PLAIN, 12)
            border = EmptyBorder(8, 8, 8, 8)
        }
        val scroll = JScrollPane(consolePane).apply {
            border = BorderFactory.createLineBorder(BORDER_COLOR)
        }

        val cmdBar = JPanel(BorderLayout(8, 0)).apply {
            isOpaque = false
            add(JLabel(">").apply {
                foreground = ACCENT_BLUE
                font = Font(Font.MONOSPACED, Font.BOLD, 14)
            }, BorderLayout.WEST)
            commandField = styledTextField(40).apply {
                font = Font(Font.MONOSPACED, Font.PLAIN, 13)
                addActionListener { submitCommand() }
                addKeyListener(object : KeyAdapter() {
                    override fun keyPressed(e: KeyEvent) {
                        when (e.keyCode) {
                            KeyEvent.VK_UP -> navigateHistory(-1)
                            KeyEvent.VK_DOWN -> navigateHistory(1)
                        }
                    }
                })
            }
            add(commandField, BorderLayout.CENTER)
            add(actionButton("Run") { submitCommand() }, BorderLayout.EAST)
        }

        panel.add(toolbar, BorderLayout.NORTH)
        panel.add(scroll, BorderLayout.CENTER)
        panel.add(cmdBar, BorderLayout.SOUTH)
        return panel
    }

    private fun buildFooterBar(): JPanel {
        val footer = JPanel(BorderLayout(12, 0)).apply {
            background = BG_HEADER
            border = BorderFactory.createCompoundBorder(
                BorderFactory.createMatteBorder(1, 0, 0, 0, BORDER_COLOR),
                EmptyBorder(6, 14, 6, 14)
            )
        }
        footerMessage = JLabel("Ready.").apply {
            foreground = FG_MUTED
            font = font.deriveFont(12f)
        }
        val right = JPanel(FlowLayout(FlowLayout.RIGHT, 14, 0)).apply {
            isOpaque = false
            add(JLabel("Full Players, Moderation, Content Studio & Profiler \u2192 Open Workbench").apply {
                foreground = FG_MUTED
                font = font.deriveFont(11f)
            })
            footerTick = JLabel("Tick 0").apply {
                foreground = FG_MUTED
                font = font.deriveFont(12f)
            }
            add(footerTick)
        }
        footer.add(footerMessage, BorderLayout.WEST)
        footer.add(right, BorderLayout.EAST)
        return footer
    }

    private fun scheduleRefresh() {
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
                        applyLifecycleUiState(if (running) LifecycleUiState.RUNNING else LifecycleUiState.STOPPED)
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
                LOG.debug("GUI refresh failed", t)
            }
        }, 0, 1, TimeUnit.SECONDS)
    }

    private fun updateStoppedDashboard() {
        kpiPlayers.text = "0"
        kpiTick.text = "\u2014"
        kpiTick.foreground = FG_MUTED
        kpiUptime.text = "Stopped"
        footerTick.text = "Server stopped"
    }

    private fun updateDashboard(status: AdminStatus) {
        kpiPlayers.text = status.playersOnline.toString()
        kpiTick.text = "${"%.2f".format(status.tickAvgMs)} / ${"%.2f".format(status.tickMaxMs)} ms"
        kpiTick.foreground = if (status.tickAvgMs > 40.0) ACCENT_RED else FG_BRIGHT
        kpiUptime.text = formatUptime(status.uptimeSeconds)
        kpiHeap.text = "${status.heapUsedMb} / ${status.heapMaxMb} MB"
        kpiWorld.text = "${status.maps} maps | ${status.accounts} accts | ${status.characters} chars"
        kpiModeration.text = "${status.openReports} rep | ${status.activeBans} ban | ${status.activeMutes} mute"
        footerTick.text = "Tick ${status.serverTick} | Protocol v${status.protocolVersion}"
    }

    private fun refreshLogsIfNeeded(force: Boolean = false) {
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
            val time = TIME_FORMAT.format(Instant.ofEpochMilli(entry.timestampMillis))
            val color = when (entry.level) {
                "ERROR" -> ACCENT_RED
                "WARN" -> ACCENT_AMBER
                "DEBUG", "TRACE" -> FG_MUTED
                else -> FG_TEXT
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

    private fun submitCommand() {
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

    private fun navigateHistory(delta: Int) {
        if (commandHistory.isEmpty()) return
        historyIndex = (historyIndex + delta).coerceIn(0, commandHistory.size)
        commandField.text = if (historyIndex == commandHistory.size) "" else commandHistory[historyIndex]
    }

    private fun runBackendAction(pendingMessage: String, block: (AdminBackend) -> AdminResult) {
        runAsync(pendingMessage) {
            val activeBackend = lifecycle.currentBackend() ?: return@runAsync AdminResult(false, "Server is stopped.")
            block(activeBackend)
        }
    }

    private fun runAsync(pendingMessage: String, block: () -> AdminResult) {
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

    private fun setStatus(message: String, ok: Boolean) {
        footerMessage.text = message
        footerMessage.foreground = if (ok) FG_MUTED else ACCENT_RED
    }

    private fun openUrl(url: String) {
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

    private fun onStartStopClicked() {
        if (transitioning.get()) return
        if (lifecycle.isRunning()) {
            confirmAndStopServer()
        } else {
            startServerAsync()
        }
    }

    private fun confirmAndStopServer() {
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

    private fun confirmAndRestartServer() {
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

    private fun stopServerAsync() {
        if (!transitioning.compareAndSet(false, true)) return
        SwingUtilities.invokeLater {
            if (!closed.get()) {
                applyLifecycleUiState(LifecycleUiState.STOPPING)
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
                        applyLifecycleUiState(LifecycleUiState.STOPPED)
                        setStatus("Server stopped.", ok = true)
                    }
                }
            } catch (t: Throwable) {
                logBuffer.append("ERROR", "ServerGui", "Failed to stop server: ${t.message ?: t::class.simpleName}")
                SwingUtilities.invokeLater {
                    if (!closed.get()) {
                        refreshLogsIfNeeded(force = true)
                        applyLifecycleUiState(if (lifecycle.isRunning()) LifecycleUiState.RUNNING else LifecycleUiState.STOPPED)
                        setStatus("Stop failed: ${t.message ?: t::class.simpleName}", ok = false)
                    }
                }
            } finally {
                transitioning.set(false)
            }
        }, executor)
    }

    private fun startServerAsync() {
        if (!transitioning.compareAndSet(false, true)) return
        SwingUtilities.invokeLater {
            if (!closed.get()) {
                applyLifecycleUiState(LifecycleUiState.STARTING)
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
                        applyLifecycleUiState(LifecycleUiState.RUNNING)
                        refreshLogsIfNeeded(force = true)
                        setStatus("Server started.", ok = true)
                    }
                }
            } catch (t: Throwable) {
                logBuffer.append("ERROR", "ServerGui", "Failed to start server: ${t.message ?: t::class.simpleName}")
                SwingUtilities.invokeLater {
                    if (!closed.get()) {
                        refreshLogsIfNeeded(force = true)
                        applyLifecycleUiState(if (lifecycle.isRunning()) LifecycleUiState.RUNNING else LifecycleUiState.STOPPED)
                        setStatus("Start failed: ${t.message ?: t::class.simpleName}", ok = false)
                    }
                }
            } finally {
                transitioning.set(false)
            }
        }, executor)
    }

    private fun restartServerAsync() {
        if (!transitioning.compareAndSet(false, true)) return
        SwingUtilities.invokeLater {
            if (!closed.get()) {
                applyLifecycleUiState(LifecycleUiState.STOPPING)
                setStatus("Restarting server...", ok = true)
            }
        }
        CompletableFuture.runAsync({
            try {
                if (lifecycle.isRunning()) lifecycle.stopServer()
                SwingUtilities.invokeLater {
                    if (!closed.get()) applyLifecycleUiState(LifecycleUiState.STARTING)
                }
                val startedInfo = lifecycle.startServer()
                info = startedInfo
                logBuffer.append("INFO", "ServerGui", "Server restarted (${formatPortsSummary(startedInfo)}).")
                SwingUtilities.invokeLater {
                    if (!closed.get()) {
                        frame.title = "${info.gameName} — Morgana Server (${formatPortsSummary(info)})"
                        portsLabel.text = formatPortsSummary(info)
                        applyLifecycleUiState(LifecycleUiState.RUNNING)
                        refreshLogsIfNeeded(force = true)
                        setStatus("Server restarted.", ok = true)
                    }
                }
            } catch (t: Throwable) {
                logBuffer.append("ERROR", "ServerGui", "Failed to restart server: ${t.message ?: t::class.simpleName}")
                SwingUtilities.invokeLater {
                    if (!closed.get()) {
                        refreshLogsIfNeeded(force = true)
                        applyLifecycleUiState(if (lifecycle.isRunning()) LifecycleUiState.RUNNING else LifecycleUiState.STOPPED)
                        setStatus("Restart failed: ${t.message ?: t::class.simpleName}", ok = false)
                    }
                }
            } finally {
                transitioning.set(false)
            }
        }, executor)
    }

    private fun confirmAndExit() {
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
            applyLifecycleUiState(LifecycleUiState.STOPPING)
            setStatus("Shutting down...", ok = true)
            CompletableFuture.runAsync({ lifecycle.exitApplication() }, executor)
        }
    }

    private fun applyLifecycleUiState(state: LifecycleUiState) {
        val running = state == LifecycleUiState.RUNNING
        val idle = state == LifecycleUiState.RUNNING || state == LifecycleUiState.STOPPED
        reloadButton.isEnabled = running
        saveButton.isEnabled = running
        restartButton.isEnabled = idle
        workbenchButton?.isEnabled = true
        when (state) {
            LifecycleUiState.RUNNING -> {
                statusBadge.text = "RUNNING"
                statusBadge.background = ACCENT_GREEN_BG
                statusBadge.foreground = ACCENT_GREEN
                startStopButton.text = "Stop Server"
                startStopButton.background = ACCENT_RED_BG
                startStopButton.foreground = ACCENT_RED
                startStopButton.border = BorderFactory.createCompoundBorder(
                    BorderFactory.createLineBorder(Color(0x7F, 0x1D, 0x1D)),
                    EmptyBorder(5, 10, 5, 10)
                )
                startStopButton.isEnabled = true
            }
            LifecycleUiState.STOPPING -> {
                statusBadge.text = "STOPPING"
                statusBadge.background = BG_ELEVATED
                statusBadge.foreground = ACCENT_AMBER
                startStopButton.text = "Stopping..."
                startStopButton.isEnabled = false
            }
            LifecycleUiState.STOPPED -> {
                statusBadge.text = "STOPPED"
                statusBadge.background = ACCENT_RED_BG
                statusBadge.foreground = ACCENT_RED
                startStopButton.text = "Start Server"
                startStopButton.background = ACCENT_GREEN_BG
                startStopButton.foreground = ACCENT_GREEN
                startStopButton.border = BorderFactory.createCompoundBorder(
                    BorderFactory.createLineBorder(Color(0x16, 0x65, 0x34)),
                    EmptyBorder(5, 10, 5, 10)
                )
                startStopButton.isEnabled = true
            }
            LifecycleUiState.STARTING -> {
                statusBadge.text = "STARTING"
                statusBadge.background = BG_ELEVATED
                statusBadge.foreground = ACCENT_AMBER
                startStopButton.text = "Starting..."
                startStopButton.isEnabled = false
            }
        }
    }

    override fun close() {
        if (!closed.compareAndSet(false, true)) return
        executor.shutdownNow()
        if (::frame.isInitialized) {
            if (SwingUtilities.isEventDispatchThread()) {
                frame.dispose()
            } else {
                try {
                    SwingUtilities.invokeAndWait { frame.dispose() }
                } catch (_: Throwable) {
                    SwingUtilities.invokeLater { frame.dispose() }
                }
            }
        }
    }

    companion object {
        private val LOG = LoggerFactory.getLogger(ServerGuiWindow::class.java)
        private val TIME_FORMAT = DateTimeFormatter.ofPattern("HH:mm:ss").withZone(ZoneId.systemDefault())

        private val BG_DARK = Color(0x14, 0x17, 0x1F)
        private val BG_HEADER = Color(0x1B, 0x1F, 0x2A)
        private val BG_PANEL = Color(0x1E, 0x23, 0x30)
        private val BG_ELEVATED = Color(0x28, 0x2E, 0x3E)
        private val BG_CONSOLE = Color(0x0E, 0x11, 0x17)
        private val BORDER_COLOR = Color(0x32, 0x3A, 0x4E)
        private val FG_BRIGHT = Color(0xF1, 0xF5, 0xF9)
        private val FG_TEXT = Color(0xD8, 0xDE, 0xE9)
        private val FG_MUTED = Color(0x94, 0xA3, 0xB8)
        private val ACCENT_BLUE = Color(0x60, 0xA5, 0xFA)
        private val ACCENT_AMBER = Color(0xFB, 0xBF, 0x24)
        private val ACCENT_AMBER_BG = Color(0x3B, 0x2A, 0x14)
        private val ACCENT_GREEN = Color(0x4A, 0xDE, 0x80)
        private val ACCENT_GREEN_BG = Color(0x14, 0x38, 0x24)
        private val ACCENT_RED = Color(0xF8, 0x71, 0x71)
        private val ACCENT_RED_BG = Color(0x3F, 0x1A, 0x1E)

        /**
         * Launches the Swing server GUI window for [lifecycle], or returns `null` when running headless.
         */
        fun launch(
            lifecycle: ServerLifecycle,
            logBuffer: ServerLogBuffer
        ): ServerGuiWindow? {
            if (GraphicsEnvironment.isHeadless()) {
                LOG.warn("--gui was requested, but GraphicsEnvironment is headless; continuing without GUI window.")
                return null
            }
            val window = ServerGuiWindow(lifecycle = lifecycle, logBuffer = logBuffer)
            SwingUtilities.invokeAndWait { window.initUi() }
            return window
        }

        /**
         * Launches the Swing server GUI window for a single [runtime], or returns `null` when running headless.
         */
        fun launch(
            runtime: MorganaServerRuntime,
            logBuffer: ServerLogBuffer,
            onShutdown: () -> Unit
        ): ServerGuiWindow? {
            val coordinator = runtime.coordinator
            val initialInfo = infoFromRuntime(runtime)
            val backend = CoordinatorAdminBackend(coordinator)
            val running = AtomicBoolean(true)
            val singleLifecycle = object : ServerLifecycle {
                override fun isRunning(): Boolean = running.get()
                override fun currentInfo(): ServerGuiInfo = initialInfo
                override fun currentBackend(): AdminBackend? = if (running.get()) backend else null
                override fun saveWorld(): Boolean = runCatching { coordinator.saveServerState() }.isSuccess
                override fun startServer(): ServerGuiInfo = throw UnsupportedOperationException("Restart not configured.")
                override fun stopServer() {
                    if (running.compareAndSet(true, false)) {
                        onShutdown()
                    }
                }
                override fun exitApplication() = stopServer()
            }
            return launch(singleLifecycle, logBuffer)
        }

        internal fun infoFromRuntime(runtime: MorganaServerRuntime, adminPortOverride: Int? = null): ServerGuiInfo {
            val coordinator = runtime.coordinator
            return ServerGuiInfo(
                gameName = coordinator.simulation.game.definition.name,
                tcpPort = runtime.port,
                webSocketPort = runtime.webSocketPort,
                adminPort = adminPortOverride ?: runtime.adminPort,
                tlsMode = runtime.tlsMode,
                gameDir = coordinator.dataStore.gameDir,
                dataDir = coordinator.dataStore.rootDir,
                devLogin = coordinator.devTickets != null
            )
        }

        private fun applyDarkThemeDefaults() {
            UIManager.put("swing.boldMetal", java.lang.Boolean.FALSE)
            try {
                UIManager.setLookAndFeel(UIManager.getCrossPlatformLookAndFeelClassName())
            } catch (_: Throwable) {
            }
            val selBg = Color(0x2B, 0x45, 0x70)
            UIManager.put("Panel.background", BG_DARK)
            UIManager.put("Panel.foreground", FG_TEXT)
            UIManager.put("Label.foreground", FG_TEXT)
            UIManager.put("Button.background", BG_ELEVATED)
            UIManager.put("Button.foreground", FG_BRIGHT)
            UIManager.put("Button.select", Color(0x36, 0x3F, 0x54))
            UIManager.put("Button.focus", BORDER_COLOR)
            UIManager.put("ComboBox.background", BG_ELEVATED)
            UIManager.put("ComboBox.foreground", FG_BRIGHT)
            UIManager.put("ComboBox.selectionBackground", selBg)
            UIManager.put("ComboBox.selectionForeground", FG_BRIGHT)
            UIManager.put("List.background", BG_ELEVATED)
            UIManager.put("List.foreground", FG_BRIGHT)
            UIManager.put("List.selectionBackground", selBg)
            UIManager.put("List.selectionForeground", FG_BRIGHT)
            UIManager.put("TextField.background", BG_ELEVATED)
            UIManager.put("TextField.foreground", FG_BRIGHT)
            UIManager.put("TextField.caretForeground", FG_BRIGHT)
            UIManager.put("TextField.selectionBackground", selBg)
            UIManager.put("TextField.selectionForeground", FG_BRIGHT)
            UIManager.put("TextPane.background", BG_CONSOLE)
            UIManager.put("TextPane.foreground", FG_TEXT)
            UIManager.put("TextPane.selectionBackground", selBg)
            UIManager.put("TextPane.selectionForeground", FG_BRIGHT)
            UIManager.put("CheckBox.background", BG_DARK)
            UIManager.put("CheckBox.foreground", FG_TEXT)
            UIManager.put("ScrollPane.background", BG_PANEL)
            UIManager.put("Viewport.background", BG_PANEL)
            UIManager.put("ScrollBar.background", BG_HEADER)
            UIManager.put("ScrollBar.track", BG_DARK)
            UIManager.put("ScrollBar.thumb", BORDER_COLOR)
            UIManager.put("ScrollBar.thumbHighlight", BG_ELEVATED)
            UIManager.put("ScrollBar.thumbShadow", BG_PANEL)
            UIManager.put("ScrollBar.thumbDarkShadow", BG_DARK)
            UIManager.put("OptionPane.background", BG_DARK)
            UIManager.put("OptionPane.foreground", FG_TEXT)
            UIManager.put("OptionPane.messageForeground", FG_TEXT)
        }

        private fun actionButton(label: String, onClick: () -> Unit): JButton = JButton(label).apply {
            isOpaque = true
            isContentAreaFilled = true
            background = BG_ELEVATED
            foreground = FG_BRIGHT
            isFocusPainted = false
            border = BorderFactory.createCompoundBorder(
                BorderFactory.createLineBorder(BORDER_COLOR),
                EmptyBorder(5, 10, 5, 10)
            )
            addActionListener { onClick() }
        }

        private fun accentButton(label: String, onClick: () -> Unit): JButton = JButton(label).apply {
            isOpaque = true
            isContentAreaFilled = true
            background = ACCENT_AMBER_BG
            foreground = ACCENT_AMBER
            font = font.deriveFont(Font.BOLD)
            isFocusPainted = false
            border = BorderFactory.createCompoundBorder(
                BorderFactory.createLineBorder(Color(0x92, 0x40, 0x0E)),
                EmptyBorder(5, 10, 5, 10)
            )
            addActionListener { onClick() }
        }

        private fun dangerButton(label: String, onClick: () -> Unit): JButton = JButton(label).apply {
            isOpaque = true
            isContentAreaFilled = true
            background = ACCENT_RED_BG
            foreground = ACCENT_RED
            isFocusPainted = false
            border = BorderFactory.createCompoundBorder(
                BorderFactory.createLineBorder(Color(0x7F, 0x1D, 0x1D)),
                EmptyBorder(5, 10, 5, 10)
            )
            addActionListener { onClick() }
        }

        private fun styledTextField(columns: Int): JTextField = JTextField(columns).apply {
            background = BG_ELEVATED
            foreground = FG_BRIGHT
            caretColor = FG_BRIGHT
            border = BorderFactory.createCompoundBorder(
                BorderFactory.createLineBorder(BORDER_COLOR),
                EmptyBorder(4, 7, 4, 7)
            )
        }
    }
}
