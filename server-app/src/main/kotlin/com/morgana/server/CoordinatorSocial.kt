package com.morgana.server

import com.morgana.domain.chat.RolePlayChat
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.GuildDocument
import com.morgana.domain.social.FriendRules
import com.morgana.domain.social.GuildRules
import com.morgana.domain.social.IgnoreRules
import com.morgana.domain.entity.PartyState
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.replay.SimInput
import com.morgana.protocol.ChatChannel
import com.morgana.protocol.ClientPacket
import com.morgana.protocol.GuildActionType
import com.morgana.protocol.FriendActionType
import com.morgana.protocol.GuildMemberEntry
import com.morgana.protocol.IgnoreActionType
import com.morgana.protocol.FriendEntry
import com.morgana.protocol.PartyActionType
import com.morgana.protocol.ServerPacket
import java.util.UUID

internal fun MorganaWorldCoordinator.handleChat(session: ClientSession, charId: String, packet: ClientPacket.SendChat) {
    val sender = simulation.players[charId] ?: return
    val text = packet.message.trim()
    if (text.isEmpty()) return

    // Support slash commands typed directly into chat
    if (text.startsWith("/")) {
        if (!handleServerCommand(session, charId, text)) dispatchEvents(runInput(SimInput.AdminCommand(charId, text)))
        return
    }
    if ((packet.channel == ChatChannel.MAP || packet.channel == ChatChannel.EMOTE) && simulation.modules.isEnabled(OptionalModule.ROLE_PLAY_CHAT)) {
        val line = RolePlayChat.parseText(text, emoteChannel = packet.channel == ChatChannel.EMOTE)
        if (line.text.isNotEmpty()) deliverSpeech(session, sender, line)
        return
    }
    if (refuseIfMuted(session, sender)) return
    hookRegistry.dispatchPlayerChat(sender, packet.channel, text, simulation)

    val chatPacket = ServerPacket.ChatBroadcast(
        channel = packet.channel,
        senderEntityId = sender.id,
        senderName = sender.name,
        message = text,
        showOverheadBubble = packet.channel in setOf(ChatChannel.MAP, ChatChannel.EMOTE)
    )
    when (packet.channel) {
        ChatChannel.MAP, ChatChannel.EMOTE -> simulation.players.values.filter { it.position.mapId == sender.position.mapId }.forEach { deliverChat(it.id, sender, chatPacket) }
        ChatChannel.GLOBAL -> simulation.players.keys.toList().forEach { deliverChat(it, sender, chatPacket) }
        ChatChannel.BROADCAST, ChatChannel.SYSTEM -> broadcastToAll(chatPacket)
        ChatChannel.PARTY -> {
            val party = sender.partyId?.let { simulation.parties[it] } ?: return
            party.memberCharacterIds.forEach { memberId -> deliverChat(memberId, sender, chatPacket) }
        }
        ChatChannel.GUILD -> {
            val guild = sender.guildId?.let { simulation.guilds[it] } ?: return
            guild.memberRanks.keys.forEach { memberId -> deliverChat(memberId, sender, chatPacket) }
        }
        ChatChannel.WHISPER -> {
            val target = simulation.players.values.firstOrNull {
                it.name.equals(packet.targetPlayerName, ignoreCase = true)
            }
            if (target != null) {
                deliverChat(target.id, sender, chatPacket)
                session.send(chatPacket)
            }
        }
    }
}

internal fun MorganaWorldCoordinator.handlePartyAction(charId: String, packet: ClientPacket.PartyAction) {
    recorder?.markGap("party action")
    val player = simulation.players[charId] ?: return
    when (packet.action) {
        PartyActionType.INVITE -> {
            val target = simulation.players.values.firstOrNull {
                it.name.equals(packet.targetPlayerName, ignoreCase = true)
            } ?: run { sessionByCharacterId[charId]?.let { sendSystemMessage(it, "No player named \"${packet.targetPlayerName}\" is online.") }; return }
            if (target.id == charId) return
            if (isIgnoredBy(target.id, player)) { sessionByCharacterId[charId]?.let { sendSystemMessage(it, "Invitation sent to ${target.name}.") }; return }
            val partyId = player.partyId ?: "party-${UUID.randomUUID().toString().take(6)}"
            val partyCap = simulation.game.definition.gameplayTuning.maxPartySize
            if (partyCap > 0 && (simulation.parties[partyId]?.memberCharacterIds?.size ?: 1) >= partyCap) {
                sessionByCharacterId[charId]?.let { sendSystemMessage(it, "Your party is full ($partyCap members).") }
                return
            }
            val party = simulation.parties.getOrPut(partyId) {
                PartyState(partyId, player.id, listOf(player.id))
            }
            val updatedLeader = player.copy(partyId = partyId)
            setPlayerState(updatedLeader)
            simulation.pendingPartyInvites[target.id] = partyId
            sessionByCharacterId[target.id]?.let { sendSystemMessage(it, "${player.name} invited you to a party. Open Party & Social in the menu and press Accept.") }
            sessionByCharacterId[charId]?.let { sendSystemMessage(it, "Invitation sent to ${target.name}.") }
            sessionByCharacterId[player.id]?.send(ServerPacket.PartyUpdated(party))
        }
        PartyActionType.ACCEPT -> {
            val partyId = simulation.pendingPartyInvites.remove(charId) ?: run { sessionByCharacterId[charId]?.let { sendSystemMessage(it, "You have no party invitation.") }; return }
            val party = simulation.parties[partyId] ?: return
            val acceptCap = simulation.game.definition.gameplayTuning.maxPartySize
            if (acceptCap > 0 && charId !in party.memberCharacterIds && party.memberCharacterIds.size >= acceptCap) {
                sessionByCharacterId[charId]?.let { sendSystemMessage(it, "That party is full ($acceptCap members).") }
                return
            }
            val nextParty = party.copy(memberCharacterIds = (party.memberCharacterIds + charId).distinct())
            simulation.parties[partyId] = nextParty
            val updated = player.copy(partyId = partyId)
            setPlayerState(updated)
            nextParty.memberCharacterIds.forEach { mId ->
                sessionByCharacterId[mId]?.send(ServerPacket.PartyUpdated(nextParty))
            }
        }
        PartyActionType.LEAVE -> {
            val partyId = player.partyId ?: return
            val party = simulation.parties[partyId] ?: return
            val rem = party.memberCharacterIds - charId
            setPlayerState(player.copy(partyId = null))
            sessionByCharacterId[charId]?.send(ServerPacket.PartyUpdated(null))
            if (rem.isEmpty()) {
                simulation.parties.remove(partyId)
            } else {
                val nextParty = party.copy(
                    leaderCharacterId = rem.first(),
                    memberCharacterIds = rem
                )
                simulation.parties[partyId] = nextParty
                rem.forEach { mId -> sessionByCharacterId[mId]?.send(ServerPacket.PartyUpdated(nextParty)) }
            }
        }
        PartyActionType.TOGGLE_XP_SHARE -> {
            val partyId = player.partyId ?: return
            val party = simulation.parties[partyId] ?: return
            val nextParty = party.copy(shareXp = !party.shareXp)
            simulation.parties[partyId] = nextParty
            nextParty.memberCharacterIds.forEach { mId ->
                sessionByCharacterId[mId]?.send(ServerPacket.PartyUpdated(nextParty))
            }
        }
    }
}


internal fun MorganaWorldCoordinator.guildRank(rank: String): Int = when (rank) { GuildRules.FOUNDER -> 0; GuildRules.OFFICER -> 1; else -> 2 }

internal fun MorganaWorldCoordinator.guildRoster(guild: GuildDocument): List<GuildMemberEntry> = guild.memberRanks.map { (id, rank) ->
    val live = simulation.players[id]
    GuildMemberEntry((live ?: dataStore.characters.findById(id))?.name ?: id, rank, live != null, live?.level ?: 0)
}.sortedWith(compareBy<GuildMemberEntry>({ guildRank(it.rank) }, { !it.online }, { it.name.lowercase() }))

internal fun MorganaWorldCoordinator.saveGuild(guild: GuildDocument) {
    simulation.guilds[guild.id] = guild
    dataStore.social.guilds.save(guild.id, guild)
}

/** Sends the guild and its roster to every online member. */
internal fun MorganaWorldCoordinator.pushGuild(guild: GuildDocument) {
    val roster = guildRoster(guild)
    for (id in guild.memberRanks.keys) {
        val s = sessionByCharacterId[id] ?: continue
        s.send(ServerPacket.GuildUpdated(guild))
        s.send(ServerPacket.GuildRoster(roster))
    }
}

/** Sets (or clears, with a null [guildId]) a character's guild, online or stored. */
internal fun MorganaWorldCoordinator.setGuildMembership(characterId: String, guildId: String?, rank: String) {
    val live = simulation.players[characterId]
    if (live != null) {
        val updated = live.copy(guildId = guildId, guildRank = if (guildId == null) "" else rank)
        setPlayerState(updated)
        sessionByCharacterId[characterId]?.send(characterSync(updated))
        broadcastToMap(updated.position.mapId, ServerPacket.PlayerUpdated(toPublicSnapshot(updated)))
        if (guildId == null) sessionByCharacterId[characterId]?.let { it.send(ServerPacket.GuildUpdated(null)); it.send(ServerPacket.GuildRoster(emptyList())) }
        // Someone shown out of the guild keeps no place in its hall.
        dispatchEvents(runInput(SimInput.EjectFromGuildHall(characterId)))
    } else {
        dataStore.characters.findById(characterId)?.let { persistenceWriter.saveCharacterNow(it.copy(guildId = guildId, guildRank = if (guildId == null) "" else rank)) }
    }
}

/** On login: makes the character's guild fields match the guild (a kick or disband may have happened while offline) and sends it. */
internal fun MorganaWorldCoordinator.announceGuildOnLogin(session: ClientSession, character: CharacterState) {
    val id = character.guildId ?: return
    val guild = simulation.guilds[id]
    val rank = guild?.memberRanks?.get(character.id)
    if (guild == null || rank == null) {
        setGuildMembership(character.id, null, "")
        sendSystemMessage(session, "You are no longer in a guild.")
        return
    }
    if (character.guildRank != rank) setGuildMembership(character.id, id, rank)
    session.send(ServerPacket.GuildUpdated(guild))
    session.send(ServerPacket.GuildRoster(guildRoster(guild)))
    if (guild.motd.isNotBlank()) sendSystemMessage(session, "[${guild.tag}] ${guild.motd}")
}

internal fun MorganaWorldCoordinator.handleGuildAction(charId: String, packet: ClientPacket.GuildAction) {
    recorder?.markGap("guild action")
    val session = sessionByCharacterId[charId] ?: return
    val player = simulation.players[charId] ?: return
    val guild = player.guildId?.let { simulation.guilds[it] }
    val arg = packet.primaryArg.trim()
    fun say(text: String) = sendSystemMessage(session, text)
    fun memberByName(g: GuildDocument, name: String): String? =
        g.memberRanks.keys.firstOrNull { id -> ((simulation.players[id] ?: dataStore.characters.findById(id))?.name ?: "").equals(name, ignoreCase = true) }
    fun tellMembers(g: GuildDocument, text: String) = g.memberRanks.keys.forEach { id -> sessionByCharacterId[id]?.let { sendSystemMessage(it, text) } }

    when (packet.action) {
        GuildActionType.REFRESH -> if (guild != null) pushGuild(guild)
        GuildActionType.CREATE -> {
            if (guild != null) { say("Leave your current guild before creating another."); return }
            val tag = packet.secondaryArg.trim().ifBlank { arg.take(3) }
            GuildRules.creationProblem(arg, tag, simulation.guilds.values.map { it.name })?.let { say(it); return }
            val created = GuildRules.create("guild-${UUID.randomUUID().toString().take(6)}", arg, tag, charId)
            saveGuild(created)
            setGuildMembership(charId, created.id, GuildRules.FOUNDER)
            pushGuild(created)
            say("You founded ${created.name} [${created.tag}].")
        }
        GuildActionType.INVITE -> {
            if (guild == null) { say("You are not in a guild."); return }
            if (!GuildRules.canInvite(guild.memberRanks[charId])) { say("Only the founder and officers can invite."); return }
            val target = simulation.players.values.firstOrNull { it.name.equals(arg, ignoreCase = true) }
            if (target == null) { say("No player named \"$arg\" is online."); return }
            if (target.guildId != null) { say("${target.name} is already in a guild."); return }
            if (!isIgnoredBy(target.id, player)) {
                pendingGuildInvites[target.id] = guild.id
                sessionByCharacterId[target.id]?.let { sendSystemMessage(it, "${player.name} invited you to ${guild.name}. Open the Guild window and press Accept.") }
            }
            say("Invitation sent to ${target.name}.")
        }
        GuildActionType.ACCEPT -> {
            if (guild != null) { say("Leave your current guild first."); return }
            val invited = pendingGuildInvites.remove(charId)?.let { simulation.guilds[it] } ?: run { say("You have no guild invitation."); return }
            when (val change = GuildRules.join(invited, charId, simulation.game.definition.gameplayTuning.maxGuildMembers)) {
                is GuildRules.Change.Refused -> say(change.reason)
                is GuildRules.Change.Updated -> {
                    saveGuild(change.guild)
                    setGuildMembership(charId, invited.id, GuildRules.MEMBER)
                    pushGuild(change.guild)
                    tellMembers(change.guild, "${player.name} joined the guild.")
                }
                GuildRules.Change.Disbanded -> {}
            }
        }
        GuildActionType.LEAVE -> {
            if (guild == null) { say("You are not in a guild."); return }
            when (val change = GuildRules.leave(guild, charId)) {
                is GuildRules.Change.Refused -> say(change.reason)
                GuildRules.Change.Disbanded -> {
                    simulation.guilds.remove(guild.id)
                    dataStore.social.guilds.deleteById(guild.id)
                    setGuildMembership(charId, null, "")
                    say("You left ${guild.name}, and it was disbanded.")
                }
                is GuildRules.Change.Updated -> {
                    saveGuild(change.guild)
                    setGuildMembership(charId, null, "")
                    if (change.guild.founderCharacterId != guild.founderCharacterId) setGuildMembership(change.guild.founderCharacterId, guild.id, GuildRules.FOUNDER)
                    pushGuild(change.guild)
                    tellMembers(change.guild, "${player.name} left the guild.")
                    say("You left ${guild.name}.")
                }
            }
        }
        GuildActionType.KICK, GuildActionType.PROMOTE, GuildActionType.DEMOTE -> {
            if (guild == null) { say("You are not in a guild."); return }
            val targetId = memberByName(guild, arg) ?: run { say("\"$arg\" is not in your guild."); return }
            val change = when (packet.action) {
                GuildActionType.KICK -> if (targetId == charId) GuildRules.Change.Refused("Use Leave to leave the guild.") else GuildRules.kick(guild, charId, targetId)
                else -> GuildRules.setRank(guild, charId, targetId, promote = packet.action == GuildActionType.PROMOTE)
            }
            when (change) {
                is GuildRules.Change.Refused -> say(change.reason)
                GuildRules.Change.Disbanded -> {}
                is GuildRules.Change.Updated -> {
                    saveGuild(change.guild)
                    if (packet.action == GuildActionType.KICK) {
                        setGuildMembership(targetId, null, "")
                        sessionByCharacterId[targetId]?.let { sendSystemMessage(it, "You were removed from ${guild.name}.") }
                        tellMembers(change.guild, "$arg was removed from the guild.")
                    } else {
                        val rank = change.guild.memberRanks.getValue(targetId)
                        setGuildMembership(targetId, guild.id, rank)
                        tellMembers(change.guild, "$arg is now ${if (rank == GuildRules.OFFICER) "an officer" else "a member"}.")
                    }
                    pushGuild(change.guild)
                }
            }
        }
        GuildActionType.SET_MOTD -> {
            if (guild == null) { say("You are not in a guild."); return }
            when (val change = GuildRules.setMotd(guild, charId, packet.primaryArg)) {
                is GuildRules.Change.Refused -> say(change.reason)
                GuildRules.Change.Disbanded -> {}
                is GuildRules.Change.Updated -> { saveGuild(change.guild); pushGuild(change.guild) }
            }
        }
    }
}

// --- Ignore list ---

/** Whether [recipientId] ignores [sender]: their chat, whispers, mail and invitations do not reach them. Staff cannot be ignored. */
internal fun MorganaWorldCoordinator.isIgnoredBy(recipientId: String, sender: CharacterState): Boolean {
    if (!simulation.modules.isEnabled(OptionalModule.IGNORE) || sender.accessLevel.rank > 0) return false
    val recipient = simulation.players[recipientId] ?: return false
    return IgnoreRules.contains(recipient.ignoredNames, sender.name)
}

/** Sends a chat line to one recipient unless they ignore its sender. */
internal fun MorganaWorldCoordinator.deliverChat(recipientId: String, sender: CharacterState, packet: ServerPacket) {
    if (isIgnoredBy(recipientId, sender)) return
    sessionByCharacterId[recipientId]?.send(packet)
}

internal fun MorganaWorldCoordinator.sendIgnoreList(characterId: String) {
    val p = simulation.players[characterId] ?: return
    sessionByCharacterId[characterId]?.send(ServerPacket.IgnoreList(p.ignoredNames.sortedBy { it.lowercase() }))
}

internal fun MorganaWorldCoordinator.changeIgnore(charId: String, name: String, add: Boolean) {
    val session = sessionByCharacterId[charId] ?: return
    val player = simulation.players[charId] ?: return
    val typed = name.trim()
    val change = if (add) {
        val target = simulation.players.values.firstOrNull { it.name.equals(typed, ignoreCase = true) } ?: dataStore.characters.findByName(typed)
        when {
            target == null -> IgnoreRules.Change.Refused("No character named \"$typed\" exists.")
            target.accessLevel.rank > 0 -> IgnoreRules.Change.Refused("Staff cannot be ignored. Use Report if someone is bothering you.")
            else -> IgnoreRules.add(player.ignoredNames, player.name, target.name, simulation.game.definition.gameplayTuning.maxIgnored)
        }
    } else IgnoreRules.remove(player.ignoredNames, typed)
    when (change) {
        is IgnoreRules.Change.Refused -> sendSystemMessage(session, change.reason)
        is IgnoreRules.Change.Updated -> {
            recorder?.markGap("ignore")
            val updated = player.copy(ignoredNames = change.names)
            setPlayerState(updated)
            session.send(characterSync(updated))
            sendSystemMessage(session, if (add) "You now ignore ${typed.replaceFirstChar { it.uppercase() }}." else "You no longer ignore $typed.")
        }
    }
    sendIgnoreList(charId)
}

internal fun MorganaWorldCoordinator.handleIgnoreAction(charId: String, packet: ClientPacket.IgnoreAction) {
    when (packet.action) {
        IgnoreActionType.REFRESH -> sendIgnoreList(charId)
        IgnoreActionType.ADD -> changeIgnore(charId, packet.name, add = true)
        IgnoreActionType.REMOVE -> changeIgnore(charId, packet.name, add = false)
    }
}

/** `/ignore <name>`, `/unignore <name>` and `/ignorelist`. */
internal fun MorganaWorldCoordinator.handleIgnoreCommand(session: ClientSession, charId: String, line: String): Boolean {
    val parts = line.trim().removePrefix("/").trim().split(Regex("\\s+"))
    val command = parts.firstOrNull()?.lowercase() ?: return false
    if (command != "ignore" && command != "unignore" && command != "ignorelist") return false
    if (!simulation.modules.isEnabled(OptionalModule.IGNORE)) { sendSystemMessage(session, "Ignore list is switched off on this server."); return true }
    val name = parts.getOrNull(1).orEmpty()
    when {
        command == "ignorelist" -> {
            val names = simulation.players[charId]?.ignoredNames.orEmpty().sortedBy { it.lowercase() }
            sendSystemMessage(session, if (names.isEmpty()) "You are not ignoring anyone." else "Ignoring: ${names.joinToString(", ")}.")
        }
        name.isBlank() -> sendSystemMessage(session, "Usage: /$command <name>")
        else -> changeIgnore(charId, name, add = command == "ignore")
    }
    return true
}

/** The friends list of [owner] as clients show it: online friends (with level and map) first. */
internal fun MorganaWorldCoordinator.friendEntries(owner: CharacterState): List<FriendEntry> {
    fun live(name: String) = simulation.players.values.firstOrNull { it.name.equals(name, ignoreCase = true) }
    return FriendRules.sorted(owner.friendNames) { live(it) != null }.map { name ->
        val p = live(name)
        if (p != null) FriendEntry(p.name, true, p.level, p.position.mapId) else FriendEntry(name, false)
    }
}

internal fun MorganaWorldCoordinator.sendFriends(characterId: String) {
    val owner = simulation.players[characterId] ?: return
    sessionByCharacterId[characterId]?.send(ServerPacket.FriendList(friendEntries(owner)))
}

/** Tells every online player who has [name] on their list that it came online or went offline, and refreshes their list. */
internal fun MorganaWorldCoordinator.notifyFriendWatchers(name: String, online: Boolean, exceptId: String) {
    if (!simulation.modules.isEnabled(OptionalModule.FRIENDS)) return
    for (watcher in simulation.players.values) {
        if (watcher.id == exceptId || !FriendRules.contains(watcher.friendNames, name)) continue
        val s = sessionByCharacterId[watcher.id] ?: continue
        sendSystemMessage(s, "$name is now ${if (online) "online" else "offline"}.")
        s.send(ServerPacket.FriendList(friendEntries(watcher)))
    }
}

/** On login: sends the player their list and lets the friends who list them know they are here. */
internal fun MorganaWorldCoordinator.announceFriendsOnLogin(session: ClientSession, character: CharacterState) {
    if (!simulation.modules.isEnabled(OptionalModule.FRIENDS)) return
    if (character.friendNames.isNotEmpty()) {
        session.send(ServerPacket.FriendList(friendEntries(character)))
        val here = character.friendNames.filter { f -> simulation.players.values.any { it.name.equals(f, ignoreCase = true) } }
        if (here.isNotEmpty()) sendSystemMessage(session, "Friends online: ${here.joinToString(", ")}.")
    }
    notifyFriendWatchers(character.name, true, character.id)
}

internal fun MorganaWorldCoordinator.handleFriendAction(charId: String, packet: ClientPacket.FriendAction) {
    val session = sessionByCharacterId[charId] ?: return
    val player = simulation.players[charId] ?: return
    if (packet.action == FriendActionType.REFRESH) { sendFriends(charId); return }
    val typed = packet.name.trim()
    val change = when (packet.action) {
        FriendActionType.ADD -> {
            val target = simulation.players.values.firstOrNull { it.name.equals(typed, ignoreCase = true) }
                ?: dataStore.characters.findByName(typed)
            if (target == null) FriendRules.Change.Refused("No character named \"$typed\" exists.")
            else FriendRules.add(player.friendNames, player.name, target.name, simulation.game.definition.gameplayTuning.maxFriends)
        }
        else -> FriendRules.remove(player.friendNames, typed)
    }
    when (change) {
        is FriendRules.Change.Refused -> sendSystemMessage(session, change.reason)
        is FriendRules.Change.Updated -> {
            recorder?.markGap("friends")
            val updated = player.copy(friendNames = change.friends)
            setPlayerState(updated)
            session.send(characterSync(updated))
        }
    }
    sendFriends(charId)
}
