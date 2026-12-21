package com.morgana.server

import com.morgana.domain.access.PermissionFlag
import com.morgana.domain.chat.ChatStyle
import com.morgana.domain.chat.Listener
import com.morgana.domain.chat.RolePlayChat
import com.morgana.domain.chat.RolePlayLine
import com.morgana.domain.entity.AccountDocument
import com.morgana.domain.entity.CharacterState
import com.morgana.server.admin.AdminMetricSample
import com.morgana.domain.sim.OptionalModule
import com.morgana.server.moderation.ModerationService
import com.morgana.server.moderation.SanctionKind
import com.morgana.persistence.AddressRange
import com.morgana.protocol.ChatChannel
import com.morgana.protocol.TipsAction
import com.morgana.protocol.ProtocolCapabilities
import com.morgana.protocol.ServerPacket

internal fun MorganaWorldCoordinator.sendSystemMessage(session: ClientSession, text: String) {
    session.send(
        ServerPacket.ChatBroadcast(
            channel = ChatChannel.SYSTEM,
            senderName = "Server",
            message = text,
            showOverheadBubble = false
        )
    )
}

/**
 * `/ipbans`, `/ipban <ip> [minutes] [reason]` and `/ipunban <ip>` (permission BAN_PLAYER). Returns true if the line
 * was one of these commands, whether or not it succeeded.
 */
internal fun MorganaWorldCoordinator.handleIpCommand(session: ClientSession, charId: String, line: String): Boolean {
    val parts = line.trim().removePrefix("/").trim().split(Regex("\\s+"))
    val command = parts.firstOrNull()?.lowercase() ?: return false
    if (command != "ipban" && command != "ipunban" && command != "ipbans") return false
    val admin = simulation.players[charId] ?: return true
    if (!admin.accessLevel.hasPermission(PermissionFlag.BAN_PLAYER)) {
        sendSystemMessage(session, "You do not have permission to manage IP bans.")
        return true
    }
    val gate = connectionGate
    if (gate == null) {
        sendSystemMessage(session, "Connection limits are not active on this server.")
        return true
    }
    when (command) {
        "ipbans" -> {
            val bans = gate.bans()
            if (bans.isEmpty()) sendSystemMessage(session, "No active IP bans.")
            bans.take(10).forEach {
                val minutes = ((it.untilMillis - System.currentTimeMillis()) / 60_000L).coerceAtLeast(0)
                sendSystemMessage(session, "${it.key}: $minutes min left (${it.reason})")
            }
            if (bans.size > 10) sendSystemMessage(session, "... and ${bans.size - 10} more.")
        }
        "ipban" -> {
            val address = parts.getOrNull(1)?.let { AddressRange.literal(it) }
            if (address == null) {
                sendSystemMessage(session, "Usage: /ipban <ip> [minutes] [reason]")
                return true
            }
            val minutes = parts.getOrNull(2)?.toLongOrNull() ?: 1440L
            val reason = parts.drop(if (parts.getOrNull(2)?.toLongOrNull() != null) 3 else 2).joinToString(" ").ifBlank { "banned by ${admin.name}" }
            val ban = gate.ban(address, minutes, reason.take(100))
            moderation.audit(admin.name, "ipban", address.hostAddress, "$minutes min: ${reason.take(100)}")
            sendSystemMessage(
                session,
                if (ban == null) "${address.hostAddress} is exempt (this machine or the allow-list) and cannot be banned."
                else "Banned ${ban.key} for ${minutes.coerceIn(1, ConnectionGate.MAX_MANUAL_MINUTES)} minutes."
            )
        }
        "ipunban" -> {
            val address = parts.getOrNull(1)?.let { AddressRange.literal(it) }
            if (address == null) sendSystemMessage(session, "Usage: /ipunban <ip>")
            else sendSystemMessage(session, if (gate.unban(address).also { if (it) moderation.audit(admin.name, "ipunban", address.hostAddress) }) "Lifted the ban on ${ConnectionGate.keyOf(address)}." else "${ConnectionGate.keyOf(address)} is not banned.")
        }
    }
    return true
}

/**
 * The slash commands the server handles itself (IP bans, plugins, moderation), whether the client sent them as chat or as an
 * admin command packet (the game's chat box sends the latter). Returns true when the line was one of them.
 */
internal fun MorganaWorldCoordinator.handleServerCommand(session: ClientSession, charId: String, line: String): Boolean =
    handleIpCommand(session, charId, line) || handlePluginCommand(session, charId, line) || handleModerationCommand(session, charId, line) ||
        handleIgnoreCommand(session, charId, line) || handleRolePlayCommand(session, charId, line) || handleTipsCommand(session, charId, line) ||
        handleWhisperCommand(session, charId, line) || handleUnstuckCommand(session, charId, line)


/** Built-in `/unstuck` (and `/stuck`): warps the player to the nearest open non-warp tile at their class start town. */
internal fun MorganaWorldCoordinator.handleUnstuckCommand(session: ClientSession, charId: String, line: String): Boolean {
    val trimmed = line.trim().removePrefix("/")
    val verb = trimmed.substringBefore(' ').lowercase()
    if (verb != "unstuck" && verb != "stuck") return false
    if (simulation.scripts.registry.getCommand("unstuck") != null) return false
    val player = simulation.players[charId] ?: return true
    val now = System.currentTimeMillis()
    val prev = lastUnstuckAtMs[charId] ?: 0L
    if (now - prev < 5000L) {
        val waitSec = ((5000L - (now - prev)) + 999L) / 1000L
        sendSystemMessage(session, "Please wait ${waitSec}s before using /unstuck again.")
        return true
    }
    val classDef = simulation.classes[player.classId]
    val safeMap = (classDef?.let { simulation.maps[it.startMapId] })
        ?: simulation.maps.values.firstOrNull { it.moral == com.morgana.domain.map.MapMoral.SAFE_ZONE }
        ?: simulation.maps[player.position.mapId]
        ?: run { sendSystemMessage(session, "No safe destination map found."); return true }
    val baseX = (if (classDef != null && classDef.startMapId == safeMap.id) classDef.startX else safeMap.width / 2)
        .coerceIn(0, (safeMap.width - 1).coerceAtLeast(0))
    val baseY = (if (classDef != null && classDef.startMapId == safeMap.id) classDef.startY else safeMap.height / 2)
        .coerceIn(0, (safeMap.height - 1).coerceAtLeast(0))
    fun isSafeCell(x: Int, y: Int): Boolean {
        if (x < 0 || y < 0 || x >= safeMap.width || y >= safeMap.height) return false
        val cell = safeMap.getCell(x, y) ?: return false
        if (cell.isBlocked || cell.attribute is com.morgana.domain.map.TileAttribute.ZBlock || cell.attribute is com.morgana.domain.map.TileAttribute.Warp) return false
        val hasNpc = simulation.mapNpcs[safeMap.id]?.any { it.isAlive && it.tileX == x && it.tileY == y } == true
        return !hasNpc
    }
    var destX = baseX
    var destY = baseY
    var found = isSafeCell(baseX, baseY)
    if (!found) {
        outer@ for (r in 1..6) {
            for (dy in -r..r) {
                for (dx in -r..r) {
                    if (kotlin.math.abs(dx) != r && kotlin.math.abs(dy) != r) continue
                    if (isSafeCell(baseX + dx, baseY + dy)) {
                        destX = baseX + dx
                        destY = baseY + dy
                        found = true
                        break@outer
                    }
                }
            }
        }
    }
    lastUnstuckAtMs[charId] = now
    dispatchEvents(simulation.applyScriptEffect(com.morgana.domain.script.ScriptEffect.WarpPlayer(player.id, safeMap.id, destX, destY)))
    sendSystemMessage(session, "Unstuck! Teleported to ${safeMap.name.ifBlank { "Map ${safeMap.id}" }}.")
    return true
}


/**
 * `/w <name> <text>` (also `/whisper` and `/tell`) whispers to an online character; `/r <text>` answers whoever
 * whispered last. The recipient sees "From <sender>" and the sender "To <recipient>", on the whisper channel. When no
 * character of that name is online and the game's scripts register the same command, the line is left to them (a game can
 * let players whisper to its NPCs).
 */
internal fun MorganaWorldCoordinator.handleWhisperCommand(session: ClientSession, charId: String, line: String): Boolean {
    val trimmed = line.trim().removePrefix("/")
    val verb = trimmed.substringBefore(' ').lowercase()
    val rest = trimmed.substringAfter(' ', "").trim()
    val (targetName, text) = when (verb) {
        "w", "whisper", "tell" -> rest.substringBefore(' ') to rest.substringAfter(' ', "").trim()
        "r" -> (lastWhisperFrom[charId] ?: run {
            if (simulation.scripts.registry.getCommand(verb) != null) return false
            sendSystemMessage(session, "Nobody has whispered to you yet."); return true
        }) to rest
        else -> return false
    }
    val sender = simulation.players[charId] ?: return true
    if (targetName.isEmpty() || text.isEmpty()) {
        sendSystemMessage(session, if (verb.startsWith("r")) "Usage: /r <message>" else "Usage: /w <name> <message>")
        return true
    }
    val target = simulation.players.values.firstOrNull { it.name.equals(targetName, ignoreCase = true) }
    if (target == null) {
        if (simulation.scripts.registry.getCommand(verb) != null) return false
        sendSystemMessage(session, "No player named \"$targetName\" is online.")
        return true
    }
    if (target.id == charId) {
        sendSystemMessage(session, "You whisper to yourself. Nobody hears it.")
        return true
    }
    if (refuseIfMuted(session, sender)) return true
    hookRegistry.dispatchPlayerChat(sender, ChatChannel.WHISPER, text, simulation)
    fun packet(name: String) = ServerPacket.ChatBroadcast(
        channel = ChatChannel.WHISPER, senderEntityId = sender.id, senderName = name, message = text, showOverheadBubble = false
    )
    if (!isIgnoredBy(target.id, sender)) {
        sessionByCharacterId[target.id]?.send(packet("From ${sender.name}"))
        lastWhisperFrom[target.id] = sender.name
    }
    session.send(packet("To ${target.name}"))
    return true
}

/** `/tips off`, `/tips on` and `/tips reset` (show every tip again). */
internal fun MorganaWorldCoordinator.handleTipsCommand(session: ClientSession, charId: String, line: String): Boolean {
    val parts = line.trim().removePrefix("/").trim().split(Regex("\\s+"))
    if (parts.firstOrNull()?.lowercase() != "tips") return false
    val action = when (parts.getOrNull(1)?.lowercase()) {
        "off" -> TipsAction.OFF
        "on" -> TipsAction.ON
        "reset" -> TipsAction.RESET
        else -> { sendSystemMessage(session, "Usage: /tips off | on | reset"); return true }
    }
    sendSystemMessage(session, tips.control(charId, action))
    return true
}

/** The role-play chat command on this line (`/me`, `/ooc`, ...), or null if it is none or the module is switched off. */
internal fun MorganaWorldCoordinator.rolePlayCommandOf(line: String): RolePlayLine? =
    if (simulation.modules.isEnabled(OptionalModule.ROLE_PLAY_CHAT)) RolePlayChat.parseCommand(line) else null

/** Actions go out on the emote channel; every other style is local (map) speech. */
internal fun MorganaWorldCoordinator.channelFor(style: ChatStyle): ChatChannel = if (style == ChatStyle.ACTION) ChatChannel.EMOTE else ChatChannel.MAP

/** `/me`, `/ooc`, `/say`, `/shout`, `/quiet`, `/narrate` and their aliases. Returns true if the line was one of them. */
internal fun MorganaWorldCoordinator.handleRolePlayCommand(session: ClientSession, charId: String, line: String): Boolean {
    val parsed = rolePlayCommandOf(line) ?: return false
    if (parsed.text.isEmpty()) {
        sendSystemMessage(session, RolePlayChat.usage(parsed.style))
        return true
    }
    val sender = simulation.players[charId] ?: return true
    deliverSpeech(session, sender, parsed)
    return true
}

/** Whether the sender's account is muted; if so they are told why and for how long. */
internal fun MorganaWorldCoordinator.refuseIfMuted(session: ClientSession, sender: CharacterState): Boolean {
    val mute = moderation.active(SanctionKind.MUTE, sender.accountId) ?: return false
    sendSystemMessage(session, "You are muted (${ModerationService.describeDuration(mute.untilMillis, System.currentTimeMillis())}): ${mute.reason}")
    return true
}

/**
 * Sends a line of local role-play speech to everyone who can hear it ([RolePlayChat.recipients]). Clients that know
 * chat styles get the style; older clients get it folded into the text.
 */
internal fun MorganaWorldCoordinator.deliverSpeech(session: ClientSession, sender: CharacterState, line: RolePlayLine) {
    if (line.style == ChatStyle.NARRATION && !sender.accessLevel.hasPermission(PermissionFlag.NARRATE)) {
        sendSystemMessage(session, "Only staff can narrate.")
        return
    }
    if (refuseIfMuted(session, sender)) return
    val channel = channelFor(line.style)
    hookRegistry.dispatchPlayerChat(sender, channel, line.text, simulation)
    if (line.style == ChatStyle.NARRATION) {
        org.slf4j.LoggerFactory.getLogger("Narration").info("{} narrated on map {}: {}", sender.name, sender.position.mapId, line.text)
    }

    val speaker = Listener(sender.id, sender.position.mapId, sender.position.tileX, sender.position.tileY)
    val everyone = simulation.players.values.map { Listener(it.id, it.position.mapId, it.position.tileX, it.position.tileY) }
    val hearers = RolePlayChat.recipients(speaker, everyone, line.style, rolePlayChat) { mapId ->
        simulation.maps[mapId]?.neighbors?.let { setOf(it.northMapId, it.southMapId, it.eastMapId, it.westMapId) } ?: emptySet()
    }
    val narration = line.style == ChatStyle.NARRATION
    val bubble = line.style != ChatStyle.OOC && !narration
    val styled = ServerPacket.ChatBroadcast(
        channel = channel,
        senderEntityId = if (narration) "" else sender.id,
        senderName = if (narration) RolePlayChat.NARRATOR_NAME else sender.name,
        message = line.text,
        showOverheadBubble = bubble,
        style = line.style
    )
    val (plainName, plainText) = RolePlayChat.plainFallback(line.style, sender.name, line.text)
    val plain = styled.copy(senderName = plainName, message = plainText, style = ChatStyle.NORMAL)
    hearers.filter { !isIgnoredBy(it, sender) }.forEach { id ->
        val target = sessionByCharacterId[id] ?: return@forEach
        val knowsStyles = clientCapabilitiesBySession[target.sessionId]?.contains(ProtocolCapabilities.RP_CHAT) == true
        target.send(if (knowsStyles || line.style == ChatStyle.NORMAL) styled else plain)
    }
}

/** Why this account may not log in (shown to the player), or null if it may. */
internal fun MorganaWorldCoordinator.banMessage(account: AccountDocument): String? {
    moderation.active(SanctionKind.BAN, account.id)?.let { ban ->
        val length = if (ban.untilMillis == 0L) "permanently" else "for another ${ModerationService.describeDuration(ban.untilMillis, System.currentTimeMillis())}"
        return "This account is banned $length: ${ban.reason}"
    }
    return if (account.banned) "This account is banned." else null
}

internal class ModTarget(val accountId: String, val name: String, val rank: Int, val onlineCharId: String?)

internal fun MorganaWorldCoordinator.recordTick(startedNanos: Long) {
    val micros = (System.nanoTime() - startedNanos) / 1000L
    tickAvgMicros = if (tickAvgMicros == 0.0) micros.toDouble() else tickAvgMicros * 0.99 + micros * 0.01
    if (micros > tickMaxMicros) tickMaxMicros = micros
    if (simulation.currentTick % 1200L == 0L) {
        metricSamples.addLast(AdminMetricSample(System.currentTimeMillis(), sessionByCharacterId.size, tickAvgMicros / 1000.0))
        while (metricSamples.size > MAX_METRIC_SAMPLES) metricSamples.removeFirst()
        tickMaxMicros = 0L
    }
}
internal fun MorganaWorldCoordinator.findModTarget(name: String): ModTarget? {
    simulation.players.values.firstOrNull { it.name.equals(name, ignoreCase = true) }?.let { p ->
        val account = dataStore.accounts.findById(p.accountId)
        return ModTarget(p.accountId, p.name, (account?.accessLevel ?: p.accessLevel).rank, p.id)
    }
    val stored = dataStore.characters.findByName(name) ?: return null
    val account = dataStore.accounts.findById(stored.accountId) ?: return null
    return ModTarget(account.id, stored.name, account.accessLevel.rank, null)
}

/** Ends a player's connection with a reason (the same sequence as being signed in elsewhere), saving the character. */
internal fun MorganaWorldCoordinator.disconnectWithReason(characterId: String, text: String) {
    val s = sessionByCharacterId[characterId] ?: return
    s.send(ServerPacket.SessionEnded(text, resumable = false))
    onSessionDisconnected(s)
    s.characterId = null
    s.close(text)
}

/**
 * Moderation commands typed in chat. Returns true when the line was one of them (successful or not).
 *
 * - `/kick <name> [reason]`, `/mute <name> <30m|12h|7d|perm> [reason]`, `/unmute <name>`, `/mutes`, `/reports`,
 *   `/report close <id> [note]`, `/modlog [name]`: permission KICK_MUTE.
 * - `/ban <name> [duration] [reason]`, `/unban <name>`, `/bans`: permission BAN_PLAYER (no duration = permanent).
 * - `/report <name> <reason>`: any player.
 * A moderator cannot act on themselves or on anyone of the same or higher access rank. Every action is audited.
 */
internal fun MorganaWorldCoordinator.handleModerationCommand(session: ClientSession, charId: String, line: String): Boolean {
    val parts = line.trim().removePrefix("/").trim().split(Regex("\\s+"))
    val command = parts.firstOrNull()?.lowercase() ?: return false
    if (command !in MODERATION_COMMANDS) return false
    val me = simulation.players[charId] ?: return true
    fun say(text: String) = sendSystemMessage(session, text)
    fun need(flag: PermissionFlag): Boolean {
        if (me.accessLevel.hasPermission(flag)) return true
        say("You do not have permission to use /$command.")
        return false
    }
    fun resolve(index: Int): ModTarget? {
        val name = parts.getOrNull(index)
        if (name == null) { say("Usage: " + MODERATION_USAGE.getValue(command)); return null }
        val target = findModTarget(name)
        if (target == null) { say("No player named $name."); return null }
        return target
    }
    fun allowed(target: ModTarget): Boolean {
        if (target.accountId == me.accountId) { say("You cannot do that to yourself."); return false }
        if (target.rank >= me.accessLevel.rank) { say("${target.name} has the same or a higher access level than you."); return false }
        return true
    }
    val now = System.currentTimeMillis()

    when (command) {
        "report" -> {
            if (parts.getOrNull(1)?.lowercase() == "close") {
                if (!need(PermissionFlag.KICK_MUTE)) return true
                val id = parts.getOrNull(2)?.toIntOrNull()
                if (id == null) { say("Usage: /report close <id> [note]"); return true }
                val closed = moderation.closeReport(id, me.name, parts.drop(3).joinToString(" "))
                say(if (closed == null) "No open report #$id." else "Closed report #$id.")
                return true
            }
            val targetName = parts.getOrNull(1)
            val reason = parts.drop(2).joinToString(" ").trim()
            if (targetName == null || reason.isEmpty()) { say("Usage: /report <player> <what happened>"); return true }
            val target = findModTarget(targetName)
            if (target == null) { say("No player named $targetName."); return true }
            if (target.accountId == me.accountId) { say("You cannot report yourself."); return true }
            when (val result = moderation.report(me.accountId, me.name, target.name, reason)) {
                is ModerationService.ReportResult.Refused -> say(result.why)
                is ModerationService.ReportResult.Filed -> {
                    say("Report #${result.report.id} sent. A moderator will look at it.")
                    for ((cid, s) in sessionByCharacterId) {
                        if (simulation.players[cid]?.accessLevel?.hasPermission(PermissionFlag.KICK_MUTE) == true) {
                            sendSystemMessage(s, "New report #${result.report.id}: ${me.name} reported ${target.name}: ${result.report.reason.take(80)}")
                        }
                    }
                }
            }
        }
        "reports" -> {
            if (!need(PermissionFlag.KICK_MUTE)) return true
            val open = moderation.openReports()
            if (open.isEmpty()) say("No open reports.")
            open.take(10).forEach { say("#${it.id} ${it.reporterName} about ${it.targetName}, ${ModerationService.describeDuration(now + (now - it.atMillis), now)} ago: ${it.reason}") }
            if (open.size > 10) say("... and ${open.size - 10} more.")
        }
        "modlog" -> {
            if (!need(PermissionFlag.KICK_MUTE)) return true
            val entries = moderation.recentAudit(parts.getOrNull(1), 10)
            if (entries.isEmpty()) say("Nothing logged.")
            entries.forEach { say("${java.time.Instant.ofEpochMilli(it.atMillis).toString().take(16).replace('T', ' ')} ${it.actor} ${it.action} ${it.target} ${it.detail}".trim()) }
        }
        "kick" -> {
            if (!need(PermissionFlag.KICK_MUTE)) return true
            val target = resolve(1) ?: return true
            if (!allowed(target)) return true
            val reason = parts.drop(2).joinToString(" ").ifBlank { "no reason given" }.take(ModerationService.MAX_REASON)
            val online = target.onlineCharId
            if (online == null) { say("${target.name} is not online."); return true }
            moderation.audit(me.name, "kick", target.name, reason)
            disconnectWithReason(online, "You were kicked by ${me.name}: $reason")
            say("Kicked ${target.name}.")
        }
        "mute" -> {
            if (!need(PermissionFlag.KICK_MUTE)) return true
            val target = resolve(1) ?: return true
            val duration = parts.getOrNull(2)?.let { ModerationService.parseDuration(it) }
            if (duration == null) { say("Usage: " + MODERATION_USAGE.getValue("mute")); return true }
            if (!allowed(target)) return true
            val reason = parts.drop(3).joinToString(" ").ifBlank { "no reason given" }
            val s = moderation.sanction(SanctionKind.MUTE, target.accountId, target.name, reason, me.name, duration)
            target.onlineCharId?.let { id -> sessionByCharacterId[id]?.let { sendSystemMessage(it, "You have been muted (${ModerationService.describeDuration(s.untilMillis, now)}): ${s.reason}") } }
            say("Muted ${target.name} (${ModerationService.describeDuration(s.untilMillis, now)}).")
        }
        "unmute" -> {
            if (!need(PermissionFlag.KICK_MUTE)) return true
            val target = resolve(1) ?: return true
            val lifted = moderation.lift(SanctionKind.MUTE, target.accountId, target.name, me.name)
            if (lifted) target.onlineCharId?.let { id -> sessionByCharacterId[id]?.let { sendSystemMessage(it, "You can chat again.") } }
            say(if (lifted) "Unmuted ${target.name}." else "${target.name} is not muted.")
        }
        "mutes", "bans" -> {
            val kind = if (command == "mutes") SanctionKind.MUTE else SanctionKind.BAN
            if (!need(if (kind == SanctionKind.MUTE) PermissionFlag.KICK_MUTE else PermissionFlag.BAN_PLAYER)) return true
            val list = moderation.activeList(kind)
            if (list.isEmpty()) say("No active ${command}.")
            list.take(10).forEach { say("${it.accountName}: ${ModerationService.describeDuration(it.untilMillis, now)}, by ${it.byName}: ${it.reason}") }
            if (list.size > 10) say("... and ${list.size - 10} more.")
        }
        "ban" -> {
            if (!need(PermissionFlag.BAN_PLAYER)) return true
            val target = resolve(1) ?: return true
            if (!allowed(target)) return true
            val parsed = parts.getOrNull(2)?.let { ModerationService.parseDuration(it) }
            val duration = parsed ?: 0L
            val reason = parts.drop(if (parsed != null) 3 else 2).joinToString(" ").ifBlank { "no reason given" }
            val s = moderation.sanction(SanctionKind.BAN, target.accountId, target.name, reason, me.name, duration)
            target.onlineCharId?.let { disconnectWithReason(it, "You were banned by ${me.name} (${ModerationService.describeDuration(s.untilMillis, now)}): ${s.reason}") }
            say("Banned ${target.name} (${ModerationService.describeDuration(s.untilMillis, now)}).")
        }
        "unban" -> {
            if (!need(PermissionFlag.BAN_PLAYER)) return true
            val target = resolve(1) ?: return true
            say(if (moderation.lift(SanctionKind.BAN, target.accountId, target.name, me.name)) "Lifted the ban on ${target.name}." else "${target.name} is not banned.")
        }
    }
    return true
}


/**
 * `/plugins` lists plugins; `/plugin enable|disable|reload <id>` manages one (permission SERVER_MAINTENANCE).
 * Returns true if the line was one of these commands.
 */
internal fun MorganaWorldCoordinator.handlePluginCommand(session: ClientSession, charId: String, line: String): Boolean {
    val parts = line.trim().removePrefix("/").trim().split(Regex("\\s+"))
    val command = parts.firstOrNull()?.lowercase() ?: return false
    if (command != "plugins" && command != "plugin") return false
    val admin = simulation.players[charId] ?: return true
    if (!admin.accessLevel.hasPermission(PermissionFlag.SERVER_MAINTENANCE)) {
        sendSystemMessage(session, "You do not have permission to manage plugins.")
        return true
    }
    val manager = plugins
    if (manager == null) {
        sendSystemMessage(session, "This server does not load plugins.")
        return true
    }
    val action = parts.getOrNull(1)?.lowercase()
    val id = parts.getOrNull(2)
    if (command == "plugins" || action == null || action == "list") {
        val all = manager.list()
        if (all.isEmpty()) sendSystemMessage(session, "No plugins installed.")
        all.take(15).forEach {
            sendSystemMessage(session, "${it.id} ${it.version}: ${it.status.name.lowercase()}${it.problem?.let { p -> " ($p)" } ?: ""}")
        }
        if (all.size > 15) sendSystemMessage(session, "... and ${all.size - 15} more.")
        return true
    }
    if (id == null || action !in setOf("enable", "disable", "reload")) {
        sendSystemMessage(session, "Usage: /plugins | /plugin enable|disable|reload <id>")
        return true
    }
    try {
        val message = when (action) {
            "enable" -> manager.enable(id).let { "$id is ${it.status.name.lowercase()}${it.problem?.let { p -> " ($p)" } ?: ""}" }
            "reload" -> manager.reload(id).let { "$id reloaded: ${it.status.name.lowercase()}${it.problem?.let { p -> " ($p)" } ?: ""}" }
            else -> manager.disable(id).let { off -> if (off.isEmpty()) "$id was not running." else "Disabled ${off.joinToString()}." }
        }
        sendSystemMessage(session, message)
    } catch (e: IllegalArgumentException) {
        sendSystemMessage(session, e.message ?: "No such plugin.")
    }
    return true
}

/**
 * Saves the game's rules from the F1 Game rules panel. Needs server maintenance rights. The definition must pass the game
 * rules checks, and the content already on the server must still be valid under it. It is written to `game.json` and takes
 * effect after a restart: the running simulation keeps the rules it started with.
 */
