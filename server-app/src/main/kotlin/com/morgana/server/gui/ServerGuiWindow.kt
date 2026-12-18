package com.morgana.server.gui

import com.morgana.server.MorganaServerRuntime
import com.morgana.server.admin.AdminAccount
import com.morgana.server.admin.AdminBackend
import com.morgana.server.admin.AdminCharacter
import com.morgana.server.admin.AdminMetricSample
import com.morgana.server.admin.AdminPlayer
import com.morgana.server.admin.AdminResult
import com.morgana.server.admin.AdminStatus
import com.morgana.server.admin.CoordinatorAdminBackend
import com.morgana.server.moderation.AuditEntry
import com.morgana.server.moderation.ModerationService
import com.morgana.server.moderation.Report
import com.morgana.server.moderation.Sanction
import com.morgana.server.moderation.SanctionKind
import org.slf4j.LoggerFactory
import java.awt.BasicStroke
import java.awt.BorderLayout
import java.awt.Color
import java.awt.Component
import java.awt.Desktop
import java.awt.Dimension
import java.awt.FlowLayout
import java.awt.Font
import java.awt.Graphics
import java.awt.Graphics2D
import java.awt.GraphicsEnvironment
import java.awt.GridLayout
import java.awt.RenderingHints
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
import javax.swing.Box
import javax.swing.BoxLayout
import javax.swing.JButton
import javax.swing.JCheckBox
import javax.swing.JComboBox
import javax.swing.JComponent
import javax.swing.JFrame
import javax.swing.JLabel
import javax.swing.JOptionPane
import javax.swing.JPanel
import javax.swing.JPasswordField
import javax.swing.JProgressBar
import javax.swing.JScrollPane
import javax.swing.JTabbedPane
import javax.swing.JTable
import javax.swing.JTextArea
import javax.swing.JTextField
import javax.swing.JTextPane
import javax.swing.ListSelectionModel
import javax.swing.SwingUtilities
import javax.swing.UIManager
import javax.swing.WindowConstants
import javax.swing.border.EmptyBorder
import javax.swing.event.DocumentEvent
import javax.swing.event.DocumentListener
import javax.swing.table.AbstractTableModel
import javax.swing.table.DefaultTableCellRenderer
import javax.swing.text.SimpleAttributeSet
import javax.swing.text.StyleConstants

/**
 * Lifecycle bridge for controlling the dedicated server from [ServerGuiWindow]
 * without closing the desktop control panel.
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
 * Optional native Swing desktop control panel for the dedicated server (`--gui`).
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
    private lateinit var broadcastButton: JButton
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

    // Tables & models
    private val playersModel = PlayersTableModel()
    private lateinit var playersTable: JTable
    private val accountsModel = AccountsTableModel()
    private lateinit var accountsTable: JTable
    private val charactersModel = CharactersTableModel()
    private lateinit var charactersTable: JTable
    private val sanctionsModel = SanctionsTableModel()
    private lateinit var sanctionsTable: JTable
    private val reportsModel = ReportsTableModel()
    private lateinit var reportsTable: JTable
    private val auditModel = AuditTableModel()
    private lateinit var auditFilterField: JTextField
    @Volatile
    private var auditFilterText = ""

    // Performance tab
    private lateinit var tickChartPanel: TickChartPanel
    private lateinit var heapBar: JProgressBar
    private lateinit var infoTextArea: JTextArea

    @Volatile
    private var latestOnlineCount = 0

    private fun initUi() {
        applyDarkThemeDefaults()

        frame = JFrame("${info.gameName} — Morgana Server (${formatPortsSummary(info)})").apply {
            defaultCloseOperation = WindowConstants.DO_NOTHING_ON_CLOSE
            minimumSize = Dimension(980, 660)
            preferredSize = Dimension(1180, 760)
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

        val tabs = JTabbedPane().apply {
            background = BG_PANEL
            foreground = FG_TEXT
            addTab("Console", buildConsoleTab())
            addTab("Players", buildPlayersTab())
            addTab("Moderation & Accounts", buildModerationTab())
            addTab("Performance & Info", buildPerformanceTab())
        }

        frame.add(topPanel, BorderLayout.NORTH)
        frame.add(tabs, BorderLayout.CENTER)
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
            reloadButton = actionButton("Reload Content") {
                runBackendAction("Reloading content...") { it.reloadContent(ServerConsoleCommands.ACTOR) }
            }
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
            broadcastButton = actionButton("Broadcast") { promptBroadcast() }
            add(reloadButton)
            add(saveButton)
            add(broadcastButton)
            info.webSocketPort?.let { ws ->
                add(actionButton("Open Wiki") { openUrl("http://127.0.0.1:$ws/wiki/") })
            }
            info.adminPort?.let { admin ->
                add(actionButton("Open Workbench") { openUrl("http://127.0.0.1:$admin/") }.apply {
                    toolTipText = "Opens Morgana Workbench at http://127.0.0.1:$admin/ (token in admin-token.txt)"
                })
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

    private fun buildConsoleTab(): JPanel {
        val panel = JPanel(BorderLayout(0, 8)).apply {
            background = BG_DARK
            border = EmptyBorder(8, 12, 10, 12)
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
            searchField = styledTextField(20).apply {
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

    private fun buildPlayersTab(): JPanel {
        val panel = JPanel(BorderLayout(0, 8)).apply {
            background = BG_DARK
            border = EmptyBorder(8, 12, 10, 12)
        }

        playersTable = styledTable(playersModel)
        val actions = JPanel(FlowLayout(FlowLayout.LEFT, 8, 0)).apply {
            isOpaque = false
            add(actionButton("Inspect") { selectedPlayer()?.let { promptInspectPlayer(it.name) } })
            add(actionButton("Kick") { selectedPlayer()?.let { promptKick(it) } })
            add(actionButton("Mute") { selectedPlayer()?.let { promptSanction(SanctionKind.MUTE, it.name) } })
            add(actionButton("Ban") { selectedPlayer()?.let { promptSanction(SanctionKind.BAN, it.name) } })
            add(actionButton("Warp") { selectedPlayer()?.let { promptWarp(it.name, it.mapId, it.tileX, it.tileY) } })
            add(actionButton("Give Item") { selectedPlayer()?.let { promptGive(it.name) } })
            add(dangerButton("Kick All") { promptKickAll() })
        }

        panel.add(actions, BorderLayout.NORTH)
        panel.add(styledScrollPane(playersTable), BorderLayout.CENTER)
        return panel
    }

    private fun buildModerationTab(): JPanel {
        val subTabs = JTabbedPane().apply {
            background = BG_PANEL
            foreground = FG_TEXT
        }

        // Accounts
        accountsTable = styledTable(accountsModel)
        val accountsPanel = JPanel(BorderLayout(0, 8)).apply {
            background = BG_DARK
            border = EmptyBorder(8, 12, 10, 12)
            val bar = JPanel(FlowLayout(FlowLayout.LEFT, 8, 0)).apply {
                isOpaque = false
                add(actionButton("Create Account") { promptCreateAccount() })
                add(actionButton("Set Access") { selectedAccount()?.let { promptSetAccess(it) } })
                add(actionButton("Reset Password") { selectedAccount()?.let { promptResetPassword(it) } })
                add(actionButton("Ban") { selectedAccount()?.let { promptSanction(SanctionKind.BAN, it.username) } })
                add(actionButton("Mute") { selectedAccount()?.let { promptSanction(SanctionKind.MUTE, it.username) } })
                add(actionButton("Unban") {
                    selectedAccount()?.let { a ->
                        runBackendAction("Unbanning ${a.username}...") {
                            it.lift(SanctionKind.BAN, a.username, ServerConsoleCommands.ACTOR)
                        }
                    }
                })
                add(dangerButton("Delete Account") { selectedAccount()?.let { promptDeleteAccount(it) } })
            }
            add(bar, BorderLayout.NORTH)
            add(styledScrollPane(accountsTable), BorderLayout.CENTER)
        }
        subTabs.addTab("Accounts", accountsPanel)

        // Characters
        charactersTable = styledTable(charactersModel)
        val charactersPanel = JPanel(BorderLayout(0, 8)).apply {
            background = BG_DARK
            border = EmptyBorder(8, 12, 10, 12)
            val bar = JPanel(FlowLayout(FlowLayout.LEFT, 8, 0)).apply {
                isOpaque = false
                add(actionButton("Create Character") { promptCreateCharacter() })
                add(actionButton("Inspect") { selectedCharacter()?.let { promptInspectPlayer(it.name) } })
                add(actionButton("Warp") { selectedCharacter()?.let { promptWarp(it.name, it.mapId, it.tileX, it.tileY) } })
                add(actionButton("Give Item") { selectedCharacter()?.let { promptGive(it.name) } })
                add(dangerButton("Delete Character") { selectedCharacter()?.let { promptDeleteCharacter(it) } })
            }
            add(bar, BorderLayout.NORTH)
            add(styledScrollPane(charactersTable), BorderLayout.CENTER)
        }
        subTabs.addTab("Characters", charactersPanel)

        // Bans & Mutes
        sanctionsTable = styledTable(sanctionsModel)
        val sanctionsPanel = JPanel(BorderLayout(0, 8)).apply {
            background = BG_DARK
            border = EmptyBorder(8, 12, 10, 12)
            val bar = JPanel(FlowLayout(FlowLayout.LEFT, 8, 0)).apply {
                isOpaque = false
                add(actionButton("Ban Account...") { promptSanctionByName(SanctionKind.BAN) })
                add(actionButton("Mute Account...") { promptSanctionByName(SanctionKind.MUTE) })
                add(actionButton("Lift Selected") {
                    selectedSanction()?.let { s ->
                        runBackendAction("Lifting ${s.kind.name.lowercase()}...") {
                            it.lift(s.kind, s.accountName, ServerConsoleCommands.ACTOR)
                        }
                    }
                })
            }
            add(bar, BorderLayout.NORTH)
            add(styledScrollPane(sanctionsTable), BorderLayout.CENTER)
        }
        subTabs.addTab("Bans & Mutes", sanctionsPanel)

        // Open Reports
        reportsTable = styledTable(reportsModel)
        val reportsPanel = JPanel(BorderLayout(0, 8)).apply {
            background = BG_DARK
            border = EmptyBorder(8, 12, 10, 12)
            val bar = JPanel(FlowLayout(FlowLayout.LEFT, 8, 0)).apply {
                isOpaque = false
                add(actionButton("Mute Target") { selectedReport()?.let { promptSanction(SanctionKind.MUTE, it.targetName) } })
                add(actionButton("Ban Target") { selectedReport()?.let { promptSanction(SanctionKind.BAN, it.targetName) } })
                add(actionButton("Close Report") {
                    selectedReport()?.let { r ->
                        val note = JOptionPane.showInputDialog(frame, "Resolution note for report #${r.id}:", "Close Report", JOptionPane.PLAIN_MESSAGE)
                            ?: return@let
                        runBackendAction("Closing report #${r.id}...") {
                            it.closeReport(r.id, note, ServerConsoleCommands.ACTOR)
                        }
                    }
                })
            }
            add(bar, BorderLayout.NORTH)
            add(styledScrollPane(reportsTable), BorderLayout.CENTER)
        }
        subTabs.addTab("Open Reports", reportsPanel)

        // Audit Log
        val auditTable = styledTable(auditModel)
        val auditPanel = JPanel(BorderLayout(0, 8)).apply {
            background = BG_DARK
            border = EmptyBorder(8, 12, 10, 12)
            val bar = JPanel(FlowLayout(FlowLayout.LEFT, 8, 0)).apply {
                isOpaque = false
                add(JLabel("Filter (target/name):").apply { foreground = FG_MUTED })
                auditFilterField = styledTextField(20).apply {
                    document.addDocumentListener(object : DocumentListener {
                        override fun insertUpdate(e: DocumentEvent) { auditFilterText = text.trim() }
                        override fun removeUpdate(e: DocumentEvent) { auditFilterText = text.trim() }
                        override fun changedUpdate(e: DocumentEvent) { auditFilterText = text.trim() }
                    })
                }
                add(auditFilterField)
                add(actionButton("Clear") { auditFilterField.text = "" })
            }
            add(bar, BorderLayout.NORTH)
            add(styledScrollPane(auditTable), BorderLayout.CENTER)
        }
        subTabs.addTab("Audit Log", auditPanel)

        return JPanel(BorderLayout()).apply {
            background = BG_DARK
            add(subTabs, BorderLayout.CENTER)
        }
    }

    private fun buildPerformanceTab(): JPanel {
        val panel = JPanel(BorderLayout(0, 10)).apply {
            background = BG_DARK
            border = EmptyBorder(10, 12, 10, 12)
        }

        tickChartPanel = TickChartPanel().apply {
            preferredSize = Dimension(600, 260)
            border = BorderFactory.createLineBorder(BORDER_COLOR)
        }

        val bottom = JPanel(BorderLayout(0, 8)).apply {
            isOpaque = false
            heapBar = JProgressBar(0, 100).apply {
                isStringPainted = true
                string = "Heap: 0 / 0 MB"
                preferredSize = Dimension(300, 24)
            }
            infoTextArea = JTextArea().apply {
                isEditable = false
                background = BG_PANEL
                foreground = FG_TEXT
                font = Font(Font.MONOSPACED, Font.PLAIN, 12)
                border = EmptyBorder(10, 10, 10, 10)
            }
            add(heapBar, BorderLayout.NORTH)
            add(styledScrollPane(infoTextArea).apply { preferredSize = Dimension(600, 220) }, BorderLayout.CENTER)
        }

        panel.add(tickChartPanel, BorderLayout.CENTER)
        panel.add(bottom, BorderLayout.SOUTH)
        return panel
    }

    private fun buildFooterBar(): JPanel {
        val footer = JPanel(BorderLayout()).apply {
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
        footerTick = JLabel("Tick 0").apply {
            foreground = FG_MUTED
            font = font.deriveFont(12f)
        }
        footer.add(footerMessage, BorderLayout.WEST)
        footer.add(footerTick, BorderLayout.EAST)
        return footer
    }

    private fun scheduleRefresh() {
        executor.scheduleWithFixedDelay({
            if (closed.get()) return@scheduleWithFixedDelay
            try {
                val activeBackend = lifecycle.currentBackend()
                if (activeBackend == null) {
                    SwingUtilities.invokeLater {
                        if (closed.get()) return@invokeLater
                        latestOnlineCount = 0
                        updateStoppedDashboard()
                        refreshLogsIfNeeded()
                    }
                    return@scheduleWithFixedDelay
                }
                val status = activeBackend.status()
                val metrics = activeBackend.metrics()
                val players = activeBackend.players()
                val accounts = activeBackend.accounts()
                val characters = activeBackend.characters(null)
                val bans = activeBackend.sanctions(SanctionKind.BAN)
                val mutes = activeBackend.sanctions(SanctionKind.MUTE)
                val reports = activeBackend.openReports()
                val audit = activeBackend.audit(auditFilterText.ifBlank { null }, 100)

                SwingUtilities.invokeLater {
                    if (closed.get()) return@invokeLater
                    latestOnlineCount = status.playersOnline
                    updateDashboard(status, metrics, players, accounts, characters, bans + mutes, reports, audit)
                    refreshLogsIfNeeded()
                }
            } catch (t: Throwable) {
                LOG.debug("GUI refresh failed", t)
            }
        }, 0, 1, TimeUnit.SECONDS)
    }

    private fun updateStoppedDashboard() {
        kpiPlayers.text = "0"
        kpiTick.text = "—"
        kpiTick.foreground = FG_MUTED
        kpiUptime.text = "Stopped"
        footerTick.text = "Server stopped"
        playersModel.update(emptyList())
        charactersModel.update(emptyList())
    }

    private fun updateDashboard(
        status: AdminStatus,
        metrics: List<AdminMetricSample>,
        players: List<AdminPlayer>,
        accounts: List<AdminAccount>,
        characters: List<AdminCharacter>,
        sanctions: List<Sanction>,
        reports: List<Report>,
        audit: List<AuditEntry>
    ) {
        kpiPlayers.text = status.playersOnline.toString()
        kpiTick.text = "${"%.2f".format(status.tickAvgMs)} / ${"%.2f".format(status.tickMaxMs)} ms"
        kpiTick.foreground = if (status.tickAvgMs > 40.0) ACCENT_RED else FG_BRIGHT
        kpiUptime.text = formatUptime(status.uptimeSeconds)
        kpiHeap.text = "${status.heapUsedMb} / ${status.heapMaxMb} MB"
        kpiWorld.text = "${status.maps} maps | ${status.accounts} accts | ${status.characters} chars"
        kpiModeration.text = "${status.openReports} rep | ${status.activeBans} ban | ${status.activeMutes} mute"
        footerTick.text = "Tick ${status.serverTick} | Protocol v${status.protocolVersion}"

        updateTablePreservingSelection(playersTable) { playersModel.update(players) }
        updateTablePreservingSelection(accountsTable) { accountsModel.update(accounts) }
        updateTablePreservingSelection(charactersTable) { charactersModel.update(characters) }
        updateTablePreservingSelection(sanctionsTable) { sanctionsModel.update(sanctions) }
        updateTablePreservingSelection(reportsTable) { reportsModel.update(reports) }
        auditModel.update(audit)

        tickChartPanel.updateSamples(metrics)
        val pct = if (status.heapMaxMb > 0) ((status.heapUsedMb * 100) / status.heapMaxMb).toInt().coerceIn(0, 100) else 0
        heapBar.value = pct
        heapBar.string = "Heap: ${status.heapUsedMb} / ${status.heapMaxMb} MB ($pct%)"

        val disabled = if (status.disabledModules.isEmpty()) "none" else status.disabledModules.joinToString(", ")
        infoTextArea.text = buildString {
            appendLine("Game Name        : ${info.gameName}")
            appendLine("Game Directory   : ${info.gameDir.toAbsolutePath().normalize()}")
            appendLine("Data Directory   : ${info.dataDir.toAbsolutePath().normalize()}")
            appendLine("TCP Port         : ${info.tcpPort}")
            appendLine("WebSocket Port   : ${info.webSocketPort?.toString() ?: "disabled"}")
            appendLine("Admin API Port   : ${info.adminPort?.toString() ?: "disabled"}")
            appendLine("TLS Mode         : ${info.tlsMode}")
            appendLine("Dev Login        : ${if (info.devLogin) "enabled" else "disabled"}")
            appendLine("Protocol Version : ${status.protocolVersion}")
            appendLine("Disabled Modules : $disabled")
        }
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
            onStop = { stopServerAsync() }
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

    private fun promptBroadcast() {
        val msg = JOptionPane.showInputDialog(frame, "Announcement message to all online players:", "Broadcast", JOptionPane.PLAIN_MESSAGE)
            ?.trim()
            ?: return
        if (msg.isNotEmpty()) {
            runBackendAction("Broadcasting...") { it.broadcast(msg, ServerConsoleCommands.ACTOR) }
        }
    }

    private fun promptKick(player: AdminPlayer) {
        val reason = JOptionPane.showInputDialog(frame, "Kick reason for ${player.name}:", "Kick Player", JOptionPane.PLAIN_MESSAGE)
            ?: return
        runBackendAction("Kicking ${player.name}...") { it.kick(player.name, reason, ServerConsoleCommands.ACTOR) }
    }

    private fun promptSanction(kind: SanctionKind, playerName: String) {
        val label = if (kind == SanctionKind.MUTE) "Mute" else "Ban"
        val durationField = JTextField(if (kind == SanctionKind.MUTE) "30m" else "perm", 14)
        val reasonField = JTextField("", 22)
        val form = JPanel(GridLayout(2, 2, 6, 6)).apply {
            add(JLabel("Duration (30m, 12h, 7d, perm):"))
            add(durationField)
            add(JLabel("Reason:"))
            add(reasonField)
        }
        val ok = JOptionPane.showConfirmDialog(frame, form, "$label $playerName", JOptionPane.OK_CANCEL_OPTION, JOptionPane.PLAIN_MESSAGE)
        if (ok != JOptionPane.OK_OPTION) return
        val durText = durationField.text.trim()
        val millis = if (kind == SanctionKind.BAN && durText.isEmpty()) 0L else ModerationService.parseDuration(durText)
        if (millis == null) {
            setStatus("Invalid duration '$durText'. Use e.g. 30m, 12h, 7d, or perm.", ok = false)
            return
        }
        runBackendAction("Applying ${label.lowercase()} to $playerName...") {
            it.sanction(kind, playerName, millis, reasonField.text.trim(), ServerConsoleCommands.ACTOR)
        }
    }

    private fun promptWarp(playerName: String, curMapId: Int, curX: Int, curY: Int) {
        val mapField = JTextField(curMapId.toString(), 6)
        val xField = JTextField(curX.toString(), 6)
        val yField = JTextField(curY.toString(), 6)
        val form = JPanel(GridLayout(3, 2, 6, 6)).apply {
            add(JLabel("Map ID:"))
            add(mapField)
            add(JLabel("Tile X:"))
            add(xField)
            add(JLabel("Tile Y:"))
            add(yField)
        }
        val ok = JOptionPane.showConfirmDialog(frame, form, "Warp $playerName", JOptionPane.OK_CANCEL_OPTION, JOptionPane.PLAIN_MESSAGE)
        if (ok != JOptionPane.OK_OPTION) return
        val mapId = mapField.text.trim().toIntOrNull()
        val x = xField.text.trim().toIntOrNull()
        val y = yField.text.trim().toIntOrNull()
        if (mapId == null || x == null || y == null) {
            setStatus("Map ID, X, and Y must be integers.", ok = false)
            return
        }
        runBackendAction("Warping $playerName...") { it.warp(playerName, mapId, x, y, ServerConsoleCommands.ACTOR) }
    }

    private fun promptGive(playerName: String) {
        val itemField = JTextField("", 8)
        val amountField = JTextField("1", 8)
        val form = JPanel(GridLayout(2, 2, 6, 6)).apply {
            add(JLabel("Item ID:"))
            add(itemField)
            add(JLabel("Amount:"))
            add(amountField)
        }
        val ok = JOptionPane.showConfirmDialog(frame, form, "Give Item to $playerName", JOptionPane.OK_CANCEL_OPTION, JOptionPane.PLAIN_MESSAGE)
        if (ok != JOptionPane.OK_OPTION) return
        val itemId = itemField.text.trim().toIntOrNull()
        val amount = amountField.text.trim().toIntOrNull()
        if (itemId == null || amount == null) {
            setStatus("Item ID and amount must be integers.", ok = false)
            return
        }
        runBackendAction("Giving item $itemId x$amount to $playerName...") {
            it.give(playerName, itemId, amount, ServerConsoleCommands.ACTOR)
        }
    }

    private fun promptInspectPlayer(playerName: String) {
        val activeBackend = lifecycle.currentBackend() ?: run {
            setStatus("Server is stopped.", ok = false)
            return
        }
        setStatus("Inspecting $playerName...", ok = true)
        CompletableFuture.runAsync({
            val detail = activeBackend.inspectPlayer(playerName)
            SwingUtilities.invokeLater {
                if (closed.get()) return@invokeLater
                if (detail == null) {
                    setStatus("No character named $playerName.", ok = false)
                    return@invokeLater
                }
                setStatus("Inspected ${detail.name}.", ok = true)
                val summary = buildString {
                    appendLine("Name      : ${detail.name} (${if (detail.online) "ONLINE" else "offline"})")
                    appendLine("Account   : ${detail.account}")
                    appendLine("Level     : ${detail.level}")
                    appendLine("Location  : Map ${detail.mapId} (${detail.x}, ${detail.y})")
                    if (detail.vitals.isNotEmpty()) {
                        appendLine("Vitals    : ${detail.vitals.entries.joinToString(", ") { (k, v) -> "$k=$v/${detail.maxVitals[k] ?: v}" }}")
                    }
                    if (detail.equipment.isNotEmpty()) {
                        appendLine("Equipment : ${detail.equipment.entries.joinToString(", ") { "${it.key}=#${it.value}" }}")
                    }
                    if (detail.bag.isNotEmpty()) {
                        appendLine("Bag       : ${detail.bag.joinToString(", ") { "[${it.slot}] #${it.itemId} x${it.amount}" }}")
                    }
                    if (detail.quests.isNotEmpty()) {
                        appendLine("Quests    : ${detail.quests.entries.joinToString(", ") { "#${it.key}:${it.value}" }}")
                    }
                    if (detail.variables.isNotEmpty()) {
                        appendLine("Variables : ${detail.variables.entries.sortedBy { it.key }.joinToString(", ") { "${it.key}=${it.value}" }}")
                    }
                }
                val area = JTextArea(summary, 18, 62).apply {
                    isEditable = false
                    background = BG_CONSOLE
                    foreground = FG_TEXT
                    font = Font(Font.MONOSPACED, Font.PLAIN, 12)
                    border = EmptyBorder(8, 8, 8, 8)
                }
                JOptionPane.showMessageDialog(frame, styledScrollPane(area), "Inspect: ${detail.name}", JOptionPane.PLAIN_MESSAGE)
            }
        }, executor)
    }

    private fun promptKickAll() {
        val online = latestOnlineCount
        if (online <= 0) {
            setStatus("No players online.", ok = true)
            return
        }
        val reason = JOptionPane.showInputDialog(frame, "Kick all $online online player(s)? Reason:", "Kick All Players", JOptionPane.WARNING_MESSAGE)
            ?: return
        runBackendAction("Kicking all players...") { backend ->
            var kicked = 0
            for (p in backend.players()) {
                if (backend.kick(p.name, reason.ifBlank { "Server kick all." }, ServerConsoleCommands.ACTOR).ok) kicked++
            }
            AdminResult(true, "Kicked $kicked player(s).")
        }
    }

    private fun promptCreateAccount() {
        val userField = JTextField("", 16)
        val passField = JPasswordField("", 16)
        val form = JPanel(GridLayout(2, 2, 6, 6)).apply {
            add(JLabel("Username:"))
            add(userField)
            add(JLabel("Password:"))
            add(passField)
        }
        val ok = JOptionPane.showConfirmDialog(frame, form, "Create Account", JOptionPane.OK_CANCEL_OPTION, JOptionPane.PLAIN_MESSAGE)
        if (ok != JOptionPane.OK_OPTION) return
        val user = userField.text.trim()
        val pass = String(passField.password)
        runBackendAction("Creating account $user...") {
            it.createAccount(user, pass, ServerConsoleCommands.ACTOR)
        }
    }

    private fun promptResetPassword(account: AdminAccount) {
        val passField = JPasswordField("", 16)
        val form = JPanel(GridLayout(1, 2, 6, 6)).apply {
            add(JLabel("New Password (min 4 chars):"))
            add(passField)
        }
        val ok = JOptionPane.showConfirmDialog(frame, form, "Reset Password for ${account.username}", JOptionPane.OK_CANCEL_OPTION, JOptionPane.PLAIN_MESSAGE)
        if (ok != JOptionPane.OK_OPTION) return
        val pass = String(passField.password)
        runBackendAction("Resetting password for ${account.username}...") {
            it.resetPassword(account.username, pass, ServerConsoleCommands.ACTOR)
        }
    }

    private fun promptDeleteAccount(account: AdminAccount) {
        val choice = JOptionPane.showConfirmDialog(
            frame,
            "Permanently delete account '${account.username}' and its ${account.characters} character(s)?\nThis cannot be undone.",
            "Delete Account",
            JOptionPane.YES_NO_OPTION,
            JOptionPane.WARNING_MESSAGE
        )
        if (choice != JOptionPane.YES_OPTION) return
        runBackendAction("Deleting account ${account.username}...") {
            it.deleteAccount(account.username, ServerConsoleCommands.ACTOR)
        }
    }

    private fun promptCreateCharacter() {
        val accountField = JTextField(selectedAccount()?.username ?: "", 16)
        val nameField = JTextField("", 16)
        val classField = JTextField("1", 6)
        val spriteField = JTextField("0", 6)
        val form = JPanel(GridLayout(4, 2, 6, 6)).apply {
            add(JLabel("Account Username:"))
            add(accountField)
            add(JLabel("Character Name:"))
            add(nameField)
            add(JLabel("Class ID:"))
            add(classField)
            add(JLabel("Sprite ID (0=class default):"))
            add(spriteField)
        }
        val ok = JOptionPane.showConfirmDialog(frame, form, "Create Character", JOptionPane.OK_CANCEL_OPTION, JOptionPane.PLAIN_MESSAGE)
        if (ok != JOptionPane.OK_OPTION) return
        val acc = accountField.text.trim()
        val name = nameField.text.trim()
        val classId = classField.text.trim().toIntOrNull() ?: 0
        val spriteId = spriteField.text.trim().toIntOrNull() ?: 0
        runBackendAction("Creating character $name...") {
            it.createCharacter(acc, name, classId, spriteId, ServerConsoleCommands.ACTOR)
        }
    }

    private fun promptDeleteCharacter(character: AdminCharacter) {
        val choice = JOptionPane.showConfirmDialog(
            frame,
            "Permanently delete character '${character.name}' (Lv ${character.level})?\nThis cannot be undone.",
            "Delete Character",
            JOptionPane.YES_NO_OPTION,
            JOptionPane.WARNING_MESSAGE
        )
        if (choice != JOptionPane.YES_OPTION) return
        runBackendAction("Deleting character ${character.name}...") {
            it.deleteCharacter(character.name, ServerConsoleCommands.ACTOR)
        }
    }

    private fun promptSanctionByName(kind: SanctionKind) {
        val label = if (kind == SanctionKind.MUTE) "Mute" else "Ban"
        val target = JOptionPane.showInputDialog(frame, "Account or character name to ${label.lowercase()}:", "$label Account", JOptionPane.PLAIN_MESSAGE)
            ?.trim()
            ?.takeIf { it.isNotEmpty() }
            ?: return
        promptSanction(kind, target)
    }

    private fun updateTablePreservingSelection(table: JTable, update: () -> Unit) {
        val sel = table.selectedRow
        update()
        if (sel in 0 until table.rowCount) {
            table.setRowSelectionInterval(sel, sel)
        }
    }

    private fun promptSetAccess(account: AdminAccount) {
        val levels = arrayOf("Player", "Moderator", "Developer", "Admin", "Owner")
        val combo = JComboBox(levels).apply { selectedItem = account.access }
        val ok = JOptionPane.showConfirmDialog(frame, combo, "Set Access for ${account.username}", JOptionPane.OK_CANCEL_OPTION, JOptionPane.PLAIN_MESSAGE)
        if (ok != JOptionPane.OK_OPTION) return
        val access = combo.selectedItem?.toString() ?: return
        runBackendAction("Setting access for ${account.username}...") {
            it.setAccess(account.username, access, ServerConsoleCommands.ACTOR)
        }
    }

    private fun selectedPlayer(): AdminPlayer? {
        val row = playersTable.selectedRow
        if (row < 0) {
            setStatus("Select an online player first.", ok = false)
            return null
        }
        return playersModel.getAt(row)
    }

    private fun selectedAccount(): AdminAccount? {
        val row = accountsTable.selectedRow
        if (row < 0) {
            setStatus("Select an account first.", ok = false)
            return null
        }
        return accountsModel.getAt(row)
    }

    private fun selectedCharacter(): AdminCharacter? {
        val row = charactersTable.selectedRow
        if (row < 0) {
            setStatus("Select a character first.", ok = false)
            return null
        }
        return charactersModel.getAt(row)
    }

    private fun selectedSanction(): Sanction? {
        val row = sanctionsTable.selectedRow
        if (row < 0) {
            setStatus("Select a ban or mute first.", ok = false)
            return null
        }
        return sanctionsModel.getAt(row)
    }

    private fun selectedReport(): Report? {
        val row = reportsTable.selectedRow
        if (row < 0) {
            setStatus("Select a report first.", ok = false)
            return null
        }
        return reportsModel.getAt(row)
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
        reloadButton.isEnabled = running
        saveButton.isEnabled = running
        broadcastButton.isEnabled = running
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
        private val ACCENT_GREEN = Color(0x4A, 0xDE, 0x80)
        private val ACCENT_GREEN_BG = Color(0x14, 0x38, 0x24)
        private val ACCENT_AMBER = Color(0xFB, 0xBF, 0x24)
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

        internal fun infoFromRuntime(runtime: MorganaServerRuntime): ServerGuiInfo {
            val coordinator = runtime.coordinator
            return ServerGuiInfo(
                gameName = coordinator.simulation.game.definition.name,
                tcpPort = runtime.port,
                webSocketPort = runtime.webSocketPort,
                adminPort = runtime.adminPort,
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
            UIManager.put("TabbedPane.background", BG_HEADER)
            UIManager.put("TabbedPane.foreground", FG_TEXT)
            UIManager.put("TabbedPane.selected", BG_ELEVATED)
            UIManager.put("TabbedPane.selectedForeground", FG_BRIGHT)
            UIManager.put("TabbedPane.contentAreaColor", BG_DARK)
            UIManager.put("TabbedPane.tabAreaBackground", BG_DARK)
            UIManager.put("TabbedPane.darkShadow", BORDER_COLOR)
            UIManager.put("TabbedPane.light", BORDER_COLOR)
            UIManager.put("TabbedPane.highlight", BORDER_COLOR)
            UIManager.put("TabbedPane.borderHightlightColor", BORDER_COLOR)
            UIManager.put("TabbedPane.focus", ACCENT_BLUE)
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
            UIManager.put("PasswordField.background", BG_ELEVATED)
            UIManager.put("PasswordField.foreground", FG_BRIGHT)
            UIManager.put("PasswordField.caretForeground", FG_BRIGHT)
            UIManager.put("TextArea.background", BG_PANEL)
            UIManager.put("TextArea.foreground", FG_TEXT)
            UIManager.put("TextArea.selectionBackground", selBg)
            UIManager.put("TextArea.selectionForeground", FG_BRIGHT)
            UIManager.put("TextPane.background", BG_CONSOLE)
            UIManager.put("TextPane.foreground", FG_TEXT)
            UIManager.put("TextPane.selectionBackground", selBg)
            UIManager.put("TextPane.selectionForeground", FG_BRIGHT)
            UIManager.put("CheckBox.background", BG_DARK)
            UIManager.put("CheckBox.foreground", FG_TEXT)
            UIManager.put("Table.background", BG_PANEL)
            UIManager.put("Table.foreground", FG_TEXT)
            UIManager.put("Table.gridColor", BORDER_COLOR)
            UIManager.put("Table.selectionBackground", selBg)
            UIManager.put("Table.selectionForeground", FG_BRIGHT)
            UIManager.put("TableHeader.background", BG_ELEVATED)
            UIManager.put("TableHeader.foreground", FG_BRIGHT)
            UIManager.put("ScrollPane.background", BG_PANEL)
            UIManager.put("Viewport.background", BG_PANEL)
            UIManager.put("ScrollBar.background", BG_HEADER)
            UIManager.put("ScrollBar.track", BG_DARK)
            UIManager.put("ScrollBar.thumb", BORDER_COLOR)
            UIManager.put("ScrollBar.thumbHighlight", BG_ELEVATED)
            UIManager.put("ScrollBar.thumbShadow", BG_PANEL)
            UIManager.put("ScrollBar.thumbDarkShadow", BG_DARK)
            UIManager.put("ProgressBar.background", BG_ELEVATED)
            UIManager.put("ProgressBar.foreground", ACCENT_BLUE)
            UIManager.put("ProgressBar.selectionBackground", FG_BRIGHT)
            UIManager.put("ProgressBar.selectionForeground", BG_DARK)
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

        private fun styledTable(model: AbstractTableModel): JTable = JTable(model).apply {
            background = BG_PANEL
            foreground = FG_TEXT
            gridColor = BORDER_COLOR
            rowHeight = 24
            setSelectionMode(ListSelectionModel.SINGLE_SELECTION)
            fillsViewportHeight = true
            tableHeader.background = BG_ELEVATED
            tableHeader.foreground = FG_BRIGHT
            tableHeader.defaultRenderer = object : DefaultTableCellRenderer() {
                override fun getTableCellRendererComponent(
                    table: JTable,
                    value: Any?,
                    isSelected: Boolean,
                    hasFocus: Boolean,
                    row: Int,
                    column: Int
                ): Component {
                    val c = super.getTableCellRendererComponent(table, value, isSelected, hasFocus, row, column)
                    c.background = BG_ELEVATED
                    c.foreground = FG_BRIGHT
                    c.font = c.font.deriveFont(Font.BOLD)
                    if (c is JComponent) {
                        c.isOpaque = true
                        c.border = BorderFactory.createCompoundBorder(
                            BorderFactory.createMatteBorder(0, 0, 1, 1, BORDER_COLOR),
                            EmptyBorder(4, 6, 4, 6)
                        )
                    }
                    return c
                }
            }
            setDefaultRenderer(Any::class.java, object : DefaultTableCellRenderer() {
                override fun getTableCellRendererComponent(
                    table: JTable,
                    value: Any?,
                    isSelected: Boolean,
                    hasFocus: Boolean,
                    row: Int,
                    column: Int
                ): Component {
                    val c = super.getTableCellRendererComponent(table, value, isSelected, hasFocus, row, column)
                    if (!isSelected) {
                        c.background = if (row % 2 == 0) BG_PANEL else BG_HEADER
                        c.foreground = FG_TEXT
                    }
                    if (c is JComponent) {
                        c.border = EmptyBorder(0, 6, 0, 6)
                    }
                    return c
                }
            })
        }

        private fun styledScrollPane(view: Component): JScrollPane = JScrollPane(view).apply {
            border = BorderFactory.createLineBorder(BORDER_COLOR)
            viewport.background = BG_PANEL
        }
    }

    private class PlayersTableModel : AbstractTableModel() {
        private val cols = arrayOf("Name", "Level", "Access", "Map", "Tile X", "Tile Y", "Account ID")
        private var rows: List<AdminPlayer> = emptyList()

        fun update(next: List<AdminPlayer>) {
            rows = next
            fireTableDataChanged()
        }

        fun getAt(row: Int): AdminPlayer? = rows.getOrNull(row)
        override fun getRowCount(): Int = rows.size
        override fun getColumnCount(): Int = cols.size
        override fun getColumnName(column: Int): String = cols[column]
        override fun getValueAt(rowIndex: Int, columnIndex: Int): Any {
            val p = rows[rowIndex]
            return when (columnIndex) {
                0 -> p.name
                1 -> p.level
                2 -> p.access
                3 -> p.mapId
                4 -> p.tileX
                5 -> p.tileY
                else -> p.accountId
            }
        }
    }

    private class AccountsTableModel : AbstractTableModel() {
        private val cols = arrayOf("Username", "Access", "Characters", "Banned", "Account ID")
        private var rows: List<AdminAccount> = emptyList()

        fun update(next: List<AdminAccount>) {
            rows = next
            fireTableDataChanged()
        }

        fun getAt(row: Int): AdminAccount? = rows.getOrNull(row)
        override fun getRowCount(): Int = rows.size
        override fun getColumnCount(): Int = cols.size
        override fun getColumnName(column: Int): String = cols[column]
        override fun getValueAt(rowIndex: Int, columnIndex: Int): Any {
            val a = rows[rowIndex]
            return when (columnIndex) {
                0 -> a.username
                1 -> a.access
                2 -> a.characters
                3 -> if (a.banned) "Yes" else "No"
                else -> a.id
            }
        }
    }

    private class CharactersTableModel : AbstractTableModel() {
        private val cols = arrayOf("Name", "Account", "Class", "Level", "Map", "Pos", "Status")
        private var rows: List<AdminCharacter> = emptyList()

        fun update(next: List<AdminCharacter>) {
            rows = next
            fireTableDataChanged()
        }

        fun getAt(row: Int): AdminCharacter? = rows.getOrNull(row)
        override fun getRowCount(): Int = rows.size
        override fun getColumnCount(): Int = cols.size
        override fun getColumnName(column: Int): String = cols[column]
        override fun getValueAt(rowIndex: Int, columnIndex: Int): Any {
            val c = rows[rowIndex]
            return when (columnIndex) {
                0 -> c.name
                1 -> c.accountId
                2 -> c.classId
                3 -> c.level
                4 -> c.mapId
                5 -> "(${c.tileX}, ${c.tileY})"
                else -> if (c.online) "Online" else "Offline"
            }
        }
    }

    private class SanctionsTableModel : AbstractTableModel() {
        private val cols = arrayOf("Kind", "Account", "Reason", "By", "Expires")
        private var rows: List<Sanction> = emptyList()

        fun update(next: List<Sanction>) {
            rows = next
            fireTableDataChanged()
        }

        fun getAt(row: Int): Sanction? = rows.getOrNull(row)
        override fun getRowCount(): Int = rows.size
        override fun getColumnCount(): Int = cols.size
        override fun getColumnName(column: Int): String = cols[column]
        override fun getValueAt(rowIndex: Int, columnIndex: Int): Any {
            val s = rows[rowIndex]
            return when (columnIndex) {
                0 -> s.kind.name
                1 -> s.accountName
                2 -> s.reason
                3 -> s.byName
                else -> if (s.untilMillis <= 0L) "Permanent" else TIME_FORMAT.format(Instant.ofEpochMilli(s.untilMillis))
            }
        }
    }

    private class ReportsTableModel : AbstractTableModel() {
        private val cols = arrayOf("ID", "Reporter", "Target", "Reason", "Time")
        private var rows: List<Report> = emptyList()

        fun update(next: List<Report>) {
            rows = next
            fireTableDataChanged()
        }

        fun getAt(row: Int): Report? = rows.getOrNull(row)
        override fun getRowCount(): Int = rows.size
        override fun getColumnCount(): Int = cols.size
        override fun getColumnName(column: Int): String = cols[column]
        override fun getValueAt(rowIndex: Int, columnIndex: Int): Any {
            val r = rows[rowIndex]
            return when (columnIndex) {
                0 -> r.id
                1 -> r.reporterName
                2 -> r.targetName
                3 -> r.reason
                else -> TIME_FORMAT.format(Instant.ofEpochMilli(r.atMillis))
            }
        }
    }

    private class AuditTableModel : AbstractTableModel() {
        private val cols = arrayOf("Time", "Actor", "Action", "Target", "Detail")
        private var rows: List<AuditEntry> = emptyList()

        fun update(next: List<AuditEntry>) {
            rows = next
            fireTableDataChanged()
        }

        override fun getRowCount(): Int = rows.size
        override fun getColumnCount(): Int = cols.size
        override fun getColumnName(column: Int): String = cols[column]
        override fun getValueAt(rowIndex: Int, columnIndex: Int): Any {
            val e = rows[rowIndex]
            return when (columnIndex) {
                0 -> TIME_FORMAT.format(Instant.ofEpochMilli(e.atMillis))
                1 -> e.actor
                2 -> e.action
                3 -> e.target
                else -> e.detail
            }
        }
    }

    private class TickChartPanel : JPanel() {
        private var samples: List<AdminMetricSample> = emptyList()

        init {
            background = BG_PANEL
        }

        fun updateSamples(next: List<AdminMetricSample>) {
            samples = next
            repaint()
        }

        override fun paintComponent(g: Graphics) {
            super.paintComponent(g)
            val g2 = g as Graphics2D
            g2.setRenderingHint(RenderingHints.KEY_ANTIALIASING, RenderingHints.VALUE_ANTIALIAS_ON)

            val padLeft = 48
            val padRight = 18
            val padTop = 28
            val padBottom = 26
            val w = (width - padLeft - padRight).coerceAtLeast(10)
            val h = (height - padTop - padBottom).coerceAtLeast(10)

            g2.color = FG_BRIGHT
            g2.font = font.deriveFont(Font.BOLD, 12f)
            g2.drawString("Server Tick Time (ms) — 50 ms budget (20 TPS)", padLeft, 18)

            val maxSample = (samples.maxOfOrNull { it.tickAvgMs } ?: 0.0).coerceAtLeast(50.0)
            val maxY = (maxSample * 1.15).coerceAtLeast(55.0)

            // Grid lines
            g2.font = font.deriveFont(10f)
            for (step in listOf(0.0, 25.0, 50.0)) {
                val y = padTop + h - ((step / maxY) * h).toInt()
                g2.color = if (step == 50.0) Color(0x7F, 0x2D, 0x2D) else BORDER_COLOR
                g2.drawLine(padLeft, y, padLeft + w, y)
                g2.color = FG_MUTED
                g2.drawString("${step.toInt()}ms", 8, y + 4)
            }

            if (samples.size < 2) {
                g2.color = FG_MUTED
                g2.drawString("Collecting tick metrics...", padLeft + 12, padTop + h / 2)
                return
            }

            g2.color = ACCENT_BLUE
            g2.stroke = BasicStroke(2f)
            val count = samples.size
            for (i in 0 until count - 1) {
                val x1 = padLeft + (i * w) / (count - 1)
                val x2 = padLeft + ((i + 1) * w) / (count - 1)
                val y1 = padTop + h - ((samples[i].tickAvgMs / maxY) * h).toInt().coerceIn(0, h)
                val y2 = padTop + h - ((samples[i + 1].tickAvgMs / maxY) * h).toInt().coerceIn(0, h)
                g2.drawLine(x1, y1, x2, y2)
            }
        }
    }
}
