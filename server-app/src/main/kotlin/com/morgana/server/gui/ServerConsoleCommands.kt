package com.morgana.server.gui

import com.morgana.server.admin.AdminBackend
import com.morgana.server.moderation.ModerationService
import com.morgana.server.moderation.SanctionKind

/**
 * Result of executing one operator command from the server GUI console.
 */
data class CommandOutput(
    val ok: Boolean,
    val lines: List<String>
)

/**
 * Parses and executes operator console commands against [AdminBackend] and server lifecycle callbacks.
 */
class ServerConsoleCommands(
    private val backend: AdminBackend,
    private val onSave: () -> Unit,
    private val onStop: () -> Unit,
    private val onRestart: (() -> Unit)? = null,
    private val actor: String = ACTOR
) {
    fun execute(rawInput: String): CommandOutput {
        val tokens = tokenize(rawInput)
        if (tokens.isEmpty()) return CommandOutput(true, emptyList())
        val cmd = tokens[0].lowercase()
        val args = tokens.drop(1)
        return when (cmd) {
            "help", "?" -> CommandOutput(
                true,
                listOf(
                    "Commands:",
                    "  help                                      Show this list",
                    "  status                                    Show server tick, uptime, players, heap",
                    "  players                                   List online players",
                    "  broadcast <message> (or say <message>)    Send a global server announcement",
                    "  reload                                    Hot-reload content and scripts",
                    "  save                                      Persist server state now",
                    "  kick <player> [reason]                    Disconnect an online player",
                    "  kickall [reason]                          Disconnect all online players",
                    "  mute <player> <duration> [reason]         Mute a player (e.g. 30m, 12h, 7d, perm)",
                    "  unmute <player>                           Remove an active mute",
                    "  ban <player> [duration] [reason]          Ban a player (default permanent, or 30m/7d/perm)",
                    "  unban <player>                            Remove an active ban",
                    "  accounts                                  List all accounts",
                    "  delaccount <username>                     Permanently delete an account and its characters",
                    "  passwd <username> <newPassword>           Reset an account password",
                    "  setaccess <username> <level>              Set account access level",
                    "  characters [account]                      List characters (optionally for one account)",
                    "  delchar <name>                            Permanently delete a character",
                    "  warp <player> <mapId> <x> <y>             Move an online player",
                    "  give <player> <itemId> [amount]           Grant items to an online player",
                    "  start                                     Start the server (when stopped)",
                    "  restart                                   Restart the server gracefully",
                    "  stop (or shutdown)                        Stop the server gracefully"
                )
            )
            "status" -> {
                val s = backend.status()
                CommandOutput(
                    true,
                    listOf(
                        "Tick ${s.serverTick} | Uptime ${formatUptime(s.uptimeSeconds)} | Players ${s.playersOnline} | Maps ${s.maps}",
                        "Tick avg ${"%.2f".format(s.tickAvgMs)} ms (max ${"%.2f".format(s.tickMaxMs)} ms) | Heap ${s.heapUsedMb}/${s.heapMaxMb} MB",
                        "Accounts ${s.accounts} | Characters ${s.characters} | Open reports ${s.openReports} | Bans ${s.activeBans} | Mutes ${s.activeMutes}"
                    )
                )
            }
            "players" -> {
                val list = backend.players()
                if (list.isEmpty()) {
                    CommandOutput(true, listOf("No players online."))
                } else {
                    CommandOutput(
                        true,
                        listOf("Online players (${list.size}):") + list.map { p ->
                            "  ${p.name} (Lv ${p.level}, ${p.access}) at map ${p.mapId} (${p.tileX}, ${p.tileY})"
                        }
                    )
                }
            }
            "broadcast", "say" -> {
                val msg = args.joinToString(" ").trim()
                if (msg.isEmpty()) return CommandOutput(false, listOf("Usage: $cmd <message>"))
                val res = backend.broadcast(msg, actor)
                CommandOutput(res.ok, listOf(res.message))
            }
            "reload" -> {
                val res = backend.reloadContent(actor)
                CommandOutput(res.ok, listOf(res.message))
            }
            "save" -> {
                onSave()
                CommandOutput(true, listOf("Saved server state."))
            }
            "kick" -> {
                if (args.isEmpty()) return CommandOutput(false, listOf("Usage: kick <player> [reason]"))
                val target = args[0]
                val reason = args.drop(1).joinToString(" ")
                val res = backend.kick(target, reason, actor)
                CommandOutput(res.ok, listOf(res.message))
            }
            "kickall" -> {
                val reason = args.joinToString(" ").ifBlank { "Server kick all." }
                val online = backend.players()
                if (online.isEmpty()) return CommandOutput(true, listOf("No players online."))
                var kicked = 0
                for (p in online) {
                    if (backend.kick(p.name, reason, ACTOR).ok) kicked++
                }
                CommandOutput(true, listOf("Kicked $kicked player(s)."))
            }
            "accounts" -> {
                val list = backend.accounts()
                if (list.isEmpty()) {
                    CommandOutput(true, listOf("No accounts."))
                } else {
                    CommandOutput(
                        true,
                        listOf("Accounts (${list.size}):") + list.map { a ->
                            "  ${a.username} (${a.access}, ${a.characters} char(s)${if (a.banned) ", BANNED" else ""})"
                        }
                    )
                }
            }
            "delaccount" -> {
                if (args.isEmpty()) return CommandOutput(false, listOf("Usage: delaccount <username>"))
                val res = backend.deleteAccount(args[0], ACTOR)
                CommandOutput(res.ok, listOf(res.message))
            }
            "passwd" -> {
                if (args.size < 2) return CommandOutput(false, listOf("Usage: passwd <username> <newPassword>"))
                val res = backend.resetPassword(args[0], args[1], ACTOR)
                CommandOutput(res.ok, listOf(res.message))
            }
            "setaccess" -> {
                if (args.size < 2) return CommandOutput(false, listOf("Usage: setaccess <username> <level>"))
                val res = backend.setAccess(args[0], args[1], ACTOR)
                CommandOutput(res.ok, listOf(res.message))
            }
            "characters" -> {
                val list = backend.characters(args.firstOrNull())
                if (list.isEmpty()) {
                    CommandOutput(true, listOf("No characters."))
                } else {
                    CommandOutput(
                        true,
                        listOf("Characters (${list.size}):") + list.map { c ->
                            "  ${c.name} (Lv ${c.level}, acc ${c.accountId}) at map ${c.mapId} (${c.tileX}, ${c.tileY})${if (c.online) " [ONLINE]" else ""}"
                        }
                    )
                }
            }
            "delchar" -> {
                if (args.isEmpty()) return CommandOutput(false, listOf("Usage: delchar <name>"))
                val res = backend.deleteCharacter(args[0], ACTOR)
                CommandOutput(res.ok, listOf(res.message))
            }
            "mute" -> {
                if (args.size < 2) return CommandOutput(false, listOf("Usage: mute <player> <duration> [reason]"))
                val target = args[0]
                val duration = ModerationService.parseDuration(args[1])
                    ?: return CommandOutput(false, listOf("Invalid duration '${args[1]}'. Use e.g. 30m, 12h, 7d, or perm."))
                val reason = args.drop(2).joinToString(" ")
                val res = backend.sanction(SanctionKind.MUTE, target, duration, reason, actor)
                CommandOutput(res.ok, listOf(res.message))
            }
            "unmute" -> {
                if (args.isEmpty()) return CommandOutput(false, listOf("Usage: unmute <player>"))
                val res = backend.lift(SanctionKind.MUTE, args[0], actor)
                CommandOutput(res.ok, listOf(res.message))
            }
            "ban" -> {
                if (args.isEmpty()) return CommandOutput(false, listOf("Usage: ban <player> [duration] [reason]"))
                val target = args[0]
                val parsedDuration = args.getOrNull(1)?.let { ModerationService.parseDuration(it) }
                val duration = parsedDuration ?: 0L
                val reasonStart = if (parsedDuration != null) 2 else 1
                val reason = args.drop(reasonStart).joinToString(" ")
                val res = backend.sanction(SanctionKind.BAN, target, duration, reason, actor)
                CommandOutput(res.ok, listOf(res.message))
            }
            "unban" -> {
                if (args.isEmpty()) return CommandOutput(false, listOf("Usage: unban <player>"))
                val res = backend.lift(SanctionKind.BAN, args[0], actor)
                CommandOutput(res.ok, listOf(res.message))
            }
            "warp" -> {
                if (args.size < 4) return CommandOutput(false, listOf("Usage: warp <player> <mapId> <x> <y>"))
                val target = args[0]
                val mapId = args[1].toIntOrNull() ?: return CommandOutput(false, listOf("Invalid mapId '${args[1]}'."))
                val x = args[2].toIntOrNull() ?: return CommandOutput(false, listOf("Invalid x '${args[2]}'."))
                val y = args[3].toIntOrNull() ?: return CommandOutput(false, listOf("Invalid y '${args[3]}'."))
                val res = backend.warp(target, mapId, x, y, actor)
                CommandOutput(res.ok, listOf(res.message))
            }
            "give" -> {
                if (args.size < 2) return CommandOutput(false, listOf("Usage: give <player> <itemId> [amount]"))
                val target = args[0]
                val itemId = args[1].toIntOrNull() ?: return CommandOutput(false, listOf("Invalid itemId '${args[1]}'."))
                val amount = if (args.size >= 3) {
                    args[2].toIntOrNull() ?: return CommandOutput(false, listOf("Invalid amount '${args[2]}'."))
                } else 1
                val res = backend.give(target, itemId, amount, actor)
                CommandOutput(res.ok, listOf(res.message))
            }
            "restart" -> {
                val restart = onRestart ?: return CommandOutput(false, listOf("Restart is not configured."))
                restart()
                CommandOutput(true, listOf("Restarting server..."))
            }
            "stop", "shutdown" -> {
                onStop()
                CommandOutput(true, listOf("Stopping server..."))
            }
            else -> CommandOutput(false, listOf("Unknown command '$cmd'. Type 'help' for a list of commands."))
        }
    }

    internal fun tokenize(input: String): List<String> {
        val out = mutableListOf<String>()
        val current = StringBuilder()
        var inQuotes = false
        var quoteChar = '"'
        var hasToken = false

        for (ch in input.trim()) {
            when {
                inQuotes -> {
                    if (ch == quoteChar) {
                        inQuotes = false
                    } else {
                        current.append(ch)
                    }
                }
                ch == '"' || ch == '\'' -> {
                    inQuotes = true
                    quoteChar = ch
                    hasToken = true
                }
                ch.isWhitespace() -> {
                    if (hasToken) {
                        out.add(current.toString())
                        current.setLength(0)
                        hasToken = false
                    }
                }
                else -> {
                    current.append(ch)
                    hasToken = true
                }
            }
        }
        if (hasToken) {
            out.add(current.toString())
        }
        return out
    }

    companion object {
        const val ACTOR = "server-gui"
    }
}
