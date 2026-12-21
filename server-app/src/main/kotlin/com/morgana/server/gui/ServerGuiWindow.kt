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
    internal val lifecycle: ServerLifecycle,
    internal val logBuffer: ServerLogBuffer
) : AutoCloseable {

    internal enum class LifecycleUiState {
        RUNNING,
        STOPPING,
        STOPPED,
        STARTING
    }

    @Volatile
    internal var info: ServerGuiInfo = lifecycle.currentInfo()

    internal val closed = AtomicBoolean(false)
    internal val transitioning = AtomicBoolean(false)
    internal val executor: ScheduledExecutorService = Executors.newSingleThreadScheduledExecutor { r ->
        Thread(r, "ServerGui-Refresh").apply { isDaemon = true }
    }

    internal lateinit var frame: JFrame

    // Header & KPI labels
    internal lateinit var statusBadge: JLabel
    internal lateinit var portsLabel: JLabel
    internal lateinit var reloadButton: JButton
    internal lateinit var saveButton: JButton
    internal lateinit var restartButton: JButton
    internal var workbenchButton: JButton? = null
    internal lateinit var startStopButton: JButton
    internal lateinit var kpiPlayers: JLabel
    internal lateinit var kpiTick: JLabel
    internal lateinit var kpiUptime: JLabel
    internal lateinit var kpiHeap: JLabel
    internal lateinit var kpiWorld: JLabel
    internal lateinit var kpiModeration: JLabel
    internal lateinit var footerMessage: JLabel
    internal lateinit var footerTick: JLabel

    // Console controls
    internal lateinit var levelCombo: JComboBox<String>
    internal lateinit var searchField: JTextField
    internal lateinit var autoScrollCheck: JCheckBox
    internal lateinit var consolePane: JTextPane
    internal lateinit var commandField: JTextField
    internal val commandHistory = mutableListOf<String>()
    internal var historyIndex = -1
    internal var lastRenderedLogVersion = -1L
    internal var lastLevelFilter = "ALL"
    internal var lastSearchFilter = ""

    @Volatile
    internal var latestOnlineCount = 0

    internal fun initUi() {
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

    internal fun buildHeaderBar(): JPanel {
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

    internal fun buildKpiStrip(): JPanel {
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

    internal fun createKpiCard(parent: JPanel, label: String, initialValue: String): JLabel {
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

    internal fun buildConsolePanel(): JPanel {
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

    internal fun buildFooterBar(): JPanel {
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
        internal val LOG = LoggerFactory.getLogger(ServerGuiWindow::class.java)
        internal val TIME_FORMAT = DateTimeFormatter.ofPattern("HH:mm:ss").withZone(ZoneId.systemDefault())

        internal val BG_DARK = Color(0x14, 0x17, 0x1F)
        internal val BG_HEADER = Color(0x1B, 0x1F, 0x2A)
        internal val BG_PANEL = Color(0x1E, 0x23, 0x30)
        internal val BG_ELEVATED = Color(0x28, 0x2E, 0x3E)
        internal val BG_CONSOLE = Color(0x0E, 0x11, 0x17)
        internal val BORDER_COLOR = Color(0x32, 0x3A, 0x4E)
        internal val FG_BRIGHT = Color(0xF1, 0xF5, 0xF9)
        internal val FG_TEXT = Color(0xD8, 0xDE, 0xE9)
        internal val FG_MUTED = Color(0x94, 0xA3, 0xB8)
        internal val ACCENT_BLUE = Color(0x60, 0xA5, 0xFA)
        internal val ACCENT_AMBER = Color(0xFB, 0xBF, 0x24)
        internal val ACCENT_AMBER_BG = Color(0x3B, 0x2A, 0x14)
        internal val ACCENT_GREEN = Color(0x4A, 0xDE, 0x80)
        internal val ACCENT_GREEN_BG = Color(0x14, 0x38, 0x24)
        internal val ACCENT_RED = Color(0xF8, 0x71, 0x71)
        internal val ACCENT_RED_BG = Color(0x3F, 0x1A, 0x1E)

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

        internal fun applyDarkThemeDefaults() {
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

        internal fun actionButton(label: String, onClick: () -> Unit): JButton = JButton(label).apply {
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

        internal fun accentButton(label: String, onClick: () -> Unit): JButton = JButton(label).apply {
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

        internal fun dangerButton(label: String, onClick: () -> Unit): JButton = JButton(label).apply {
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

        internal fun styledTextField(columns: Int): JTextField = JTextField(columns).apply {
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
