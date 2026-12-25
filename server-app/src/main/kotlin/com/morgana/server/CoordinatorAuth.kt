package com.morgana.server

import com.morgana.domain.access.AccessLevel
import com.morgana.domain.entity.AccountDocument
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.item.ItemStack
import com.morgana.domain.entity.HotbarSlot
import com.morgana.domain.item.EquipmentLoadout
import com.morgana.domain.item.Inventory
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.replay.SimInput
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import com.morgana.persistence.AccountRepository
import com.morgana.protocol.ChatChannel
import com.morgana.protocol.ClientPacket
import com.morgana.protocol.PROTOCOL_VERSION
import com.morgana.protocol.ProtocolCapabilities
import com.morgana.protocol.ServerPacket
import java.util.UUID

/** Sends a failed-login result and drops the connection after too many consecutive failures. */
internal fun MorganaWorldCoordinator.rejectLogin(session: ClientSession, message: String) {
    val failures = (authFailures[session.sessionId] ?: 0) + 1
    authFailures[session.sessionId] = failures
    if (failures >= MAX_AUTH_FAILURES) {
        session.send(ServerPacket.AuthResult(false, "Too many failed login attempts. Disconnecting."))
        reportAbuse(session, "repeated failed logins")
        session.close("Too many failed login attempts")
    } else {
        session.send(ServerPacket.AuthResult(false, message))
    }
}

internal fun MorganaWorldCoordinator.handleAuthentication(session: ClientSession, packet: ClientPacket.Authenticate, check: MorganaWorldCoordinator.CredentialCheck? = null) {
    clientCapabilitiesBySession[session.sessionId] = packet.capabilities.toSet()
    session.useBinaryFrames(ProtocolCapabilities.CBOR_FRAMES in packet.capabilities)
    if (packet.protocolVersion != PROTOCOL_VERSION) {
        val theirs = if (packet.protocolVersion == 0) "no protocol version" else "protocol ${packet.protocolVersion}"
        session.send(
            ServerPacket.AuthResult(
                success = false,
                message = "Protocol mismatch: this server speaks protocol $PROTOCOL_VERSION but your client sent $theirs. Please update your client.",
                serverProtocolVersion = PROTOCOL_VERSION
            )
        )
        return
    }
    if (session.characterId != null) {
        // One login per connection: otherwise a single socket could register accounts endlessly.
        session.send(ServerPacket.AuthResult(false, "Already logged in on this connection."))
        return
    }
    if (packet.password.length > InputLimits.MAX_PASSWORD) {
        session.send(ServerPacket.AuthResult(false, "Password must be at most ${InputLimits.MAX_PASSWORD} characters."))
        return
    }
    val cleanUser = packet.username.trim()
    if (cleanUser.length !in 2..20) {
        session.send(ServerPacket.AuthResult(false, "Username must be 2â€“20 characters."))
        return
    }
    var account = dataStore.accounts.findByUsername(cleanUser)
    val supportsCharacterSelect =
        sessionConfig.maxCharacters > 1 &&
            clientCapabilitiesBySession[session.sessionId]?.contains(ProtocolCapabilities.CHARACTER_SELECT) == true

    if (account == null) {
        if (!packet.registerIfNew) {
            rejectLogin(session, "Account not found.")
            return
        }
        val grantOwner = ownerPolicy.grantsOwnerOnRegistration(
            username = cleanUser,
            firstAccount = dataStore.accounts.count() == 0,
            loopbackConnection = session.isLoopback
        )
        val initialAccess = if (grantOwner) AccessLevel.OWNER else AccessLevel.PLAYER
        val newAccId = "acc-${UUID.randomUUID().toString().take(8)}"
        val passwordHash = check?.takeIf { it.storedHash == null }?.freshHash
            ?: AccountRepository.hashPassword(packet.password)

        if (supportsCharacterSelect) {
            account = AccountDocument(
                id = newAccId,
                username = cleanUser,
                passwordHash = passwordHash,
                accessLevel = initialAccess,
                characterIds = emptyList()
            )
            dataStore.accounts.save(account)
        } else {
            val newCharId = "char-${UUID.randomUUID().toString().take(8)}"
            val classDef = simulation.classes[packet.requestedClassId] ?: simulation.classes.values.first()
            val newChar = buildNewCharacter(newCharId, newAccId, cleanUser, classDef, packet.requestedSpriteId, initialAccess)

            account = AccountDocument(
                id = newAccId,
                username = cleanUser,
                passwordHash = passwordHash,
                accessLevel = initialAccess,
                characterIds = listOf(newCharId)
            )
            // Account and first character are created together or not at all.
            val newAccount = account
            dataStore.inTransaction {
                dataStore.accounts.save(newAccount)
                dataStore.characters.save(newChar)
            }
        }
    } else {
        // Reuse the off-lock result only if the account's hash is unchanged since it was computed.
        val trusted = check?.takeIf { it.storedHash == account.passwordHash }
        val verified = trusted?.verified ?: AccountRepository.verifyPassword(packet.password, account.passwordHash)
        if (!verified) {
            rejectLogin(session, "Invalid password.")
            return
        }
        banMessage(account)?.let { why ->
            session.send(ServerPacket.AuthResult(false, why))
            return
        }
        var updated = account
        // Transparently upgrade legacy (unsalted SHA-256) or weaker hashes now that we hold the plaintext.
        if (AccountRepository.passwordNeedsUpgrade(account.passwordHash)) {
            updated = updated.copy(
                passwordHash = trusted?.freshHash ?: AccountRepository.hashPassword(packet.password)
            )
        }
        // Operators can promote an existing account by listing it as an owner.
        if (updated.accessLevel != AccessLevel.OWNER && ownerPolicy.isConfiguredOwner(cleanUser)) {
            updated = updated.copy(accessLevel = AccessLevel.OWNER)
        }
        if (updated != account) {
            dataStore.accounts.save(updated)
            account = updated
        }
    }
    // Clients that support character select pick or create a character (including right after registration).
    if (supportsCharacterSelect) {
        authFailures.remove(session.sessionId)
        offerCharacters(session, account)
        return
    }
    completeLogin(session, account)
}

/** The classes a new character can have, as the realm info and the character list show them. */
internal fun MorganaWorldCoordinator.realmClassSummaries(): List<com.morgana.protocol.realms.RealmClassSummary> =
    simulation.classes.values.sortedBy { it.id }.map {
        com.morgana.protocol.realms.RealmClassSummary(
            id = it.id,
            name = it.name,
            description = it.description,
            spriteId = it.spriteIds.firstOrNull() ?: 1
        )
    }

/** A fresh level-1 character of [classDef] with the class's starting items, spells and position. */
internal fun MorganaWorldCoordinator.buildNewCharacter(
    id: String, accountId: String, name: String, classDef: com.morgana.domain.content.ClassDefinition,
    requestedSpriteId: Int, access: AccessLevel
): CharacterState {
    var inv = Inventory().grownTo(simulation.game.definition.inventorySlots)
    val equippedMap = mutableMapOf<com.morgana.domain.item.EquipmentSlot, ItemStack>()
    for (stack in classDef.startingItems) {
        val itemDef = simulation.items[stack.itemId] ?: continue
        val equipSlot = itemDef.equipmentSlotOrNull()
        val canAutoEquip = classDef.autoEquipStartingItems &&
            equipSlot != null && simulation.game.definition.hasSlot(equipSlot) && equipSlot !in equippedMap &&
            (!itemDef.twoHanded || com.morgana.domain.item.EquipmentSlot.SHIELD !in equippedMap) &&
            (equipSlot != com.morgana.domain.item.EquipmentSlot.SHIELD || equippedMap[com.morgana.domain.item.EquipmentSlot.WEAPON]?.let { simulation.items[it.itemId]?.twoHanded != true } != false)
        if (canAutoEquip) {
            equippedMap[equipSlot] = stack.copy(amount = 1)
            if (stack.amount > 1) {
                inv = inv.addItem(itemDef, stack.amount - 1).updatedInventory
            }
        } else {
            inv = inv.addItem(itemDef, stack.amount).updatedInventory
        }
    }
    val baseAttrs = simulation.game.definition.attributes.associate { a ->
        a.id to (classDef.baseAttributes[a.id] ?: a.base)
    }
    return CharacterState(
        id = id,
        accountId = accountId,
        name = name,
        classId = classDef.id,
        spriteId = if (requestedSpriteId > 0) requestedSpriteId else classDef.spriteIds.firstOrNull() ?: 1,
        accessLevel = access,
        attributes = baseAttrs,
        position = WorldPosition.fromTile(classDef.startMapId, classDef.startX, classDef.startY, Direction.DOWN),
        inventory = inv,
        equipment = EquipmentLoadout(equippedMap),
        knownSpellIds = classDef.startingSpellIds,
        hotbar = List(10) { HotbarSlot(it) }
    ).recalculateVitals(simulation.game, simulation.items, refill = true)
}

/** Tells a signed-in-but-not-yet-playing connection which characters the account has. [message] explains a refused request. */
internal fun MorganaWorldCoordinator.offerCharacters(session: ClientSession, account: AccountDocument, message: String = "") {
    pendingAccountBySession[session.sessionId] = account.id
    val slots = account.characterIds.mapNotNull { dataStore.characters.findById(it) }.map {
        com.morgana.protocol.CharacterSlot(it.id, it.name, it.classId, simulation.classes[it.classId]?.name ?: "Adventurer", it.level, it.spriteId)
    }
    val capabilities = clientCapabilitiesBySession[session.sessionId].orEmpty()
    val art = assetBaseUrl?.takeIf { ProtocolCapabilities.CHARACTER_ART in capabilities }
        ?.let { gameAssets.manifestFor(ProtocolCapabilities.ART_V2 in capabilities) }
        ?.takeIf { it.assets.isNotEmpty() }
    session.send(
        ServerPacket.CharacterList(
            characters = slots,
            maxCharacters = sessionConfig.maxCharacters,
            classes = realmClassSummaries(),
            message = message,
            appearance = simulation.game.definition.appearance,
            gameName = simulation.game.definition.name,
            sprites = simulation.game.definition.sprites,
            assetManifest = art,
            assetBaseUrl = assetBaseUrl.takeIf { art != null },
            assetBatch = art != null && assetBaseUrl?.contains("{host}") == true,
            uiSkin = simulation.game.definition.ui?.skin.orEmpty()
        )
    )
}

/** Choose, create or delete a character of the account this connection just signed in to. */
internal fun MorganaWorldCoordinator.handleCharacterRequest(session: ClientSession, packet: ClientPacket) {
    val accountId = pendingAccountBySession[session.sessionId]
    val account = accountId?.let { dataStore.accounts.findById(it) }
    if (account == null || session.characterId != null) {
        session.send(ServerPacket.AuthResult(false, "Sign in first."))
        return
    }
    banMessage(account)?.let { why ->
        pendingAccountBySession.remove(session.sessionId)
        session.send(ServerPacket.AuthResult(false, why))
        return
    }
    when (packet) {
        is ClientPacket.ChooseCharacter -> {
            val chosen = if (packet.characterId in account.characterIds) dataStore.characters.findById(packet.characterId) else null
            when {
                chosen == null -> offerCharacters(session, account, "That character was not found.")
                chosen.fallen -> offerCharacters(session, account, "${chosen.name} has fallen permanently and cannot re-enter the world.")
                else -> completeLogin(session, account, packet.characterId)
            }
        }
        is ClientPacket.CreateCharacter -> {
            val name = com.morgana.protocol.CharacterNames.clean(packet.name)
            val classDef = simulation.classes[packet.classId]
            val problem = com.morgana.protocol.CharacterNames.problem(name) ?: when {
                account.characterIds.size >= sessionConfig.maxCharacters ->
                    "You already have the most characters this realm allows (${sessionConfig.maxCharacters})."
                dataStore.characters.findByName(name) != null ||
                    dataStore.accounts.findByUsername(name)?.let { it.id != account.id } == true -> "That name is taken."
                classDef == null -> "Pick a class."
                else -> null
            }
            if (problem != null || classDef == null) {
                offerCharacters(session, account, problem ?: "Pick a class.")
                return
            }
            val newId = "char-${UUID.randomUUID().toString().take(8)}"
            val baseLayers = simulation.game.definition.appearance?.resolveBaseLayers(packet.appearance).orEmpty()
            val character = buildNewCharacter(newId, account.id, name, classDef, packet.spriteId, account.accessLevel)
                .let { if (baseLayers.isNotEmpty()) it.copy(paperdollBaseLayers = baseLayers) else it }
            val updated = account.copy(characterIds = account.characterIds + newId)
            dataStore.inTransaction {
                dataStore.characters.save(character)
                dataStore.accounts.save(updated)
            }
            completeLogin(session, updated, newId)
        }
        is ClientPacket.DeleteCharacter -> {
            val stored = if (packet.characterId in account.characterIds) dataStore.characters.findById(packet.characterId) else null
            val problem = when {
                stored == null -> "That character was not found."
                !stored.name.equals(packet.confirmName.trim(), ignoreCase = true) -> "Type the character's name to confirm."
                sessionByCharacterId.containsKey(stored.id) || simulation.players.containsKey(stored.id) -> "That character is in the world right now."
                stored.guildId != null -> "Leave the guild before deleting this character."
                else -> null
            }
            if (problem != null || stored == null) {
                offerCharacters(session, account, problem ?: "That character was not found.")
                return
            }
            val updated = account.copy(characterIds = account.characterIds - stored.id)
            persistenceWriter.invalidateCharacter(stored.id)
            dataStore.inTransaction {
                dataStore.characters.delete(stored.id)
                dataStore.social.exploration.deleteById(stored.id)
                dataStore.accounts.save(updated)
            }
            org.slf4j.LoggerFactory.getLogger("Accounts").info("{} deleted character {} ({})", account.username, stored.name, stored.id)
            offerCharacters(session, updated, "Deleted ${stored.name}.")
        }
        else -> {}
    }
}

/** Lets a client whose connection dropped return to its character with the token from its last login or resume. */
internal fun MorganaWorldCoordinator.handleResume(session: ClientSession, packet: ClientPacket.ResumeSession) {
    clientCapabilitiesBySession[session.sessionId] = packet.capabilities.toSet()
    session.useBinaryFrames(ProtocolCapabilities.CBOR_FRAMES in packet.capabilities)
    if (packet.protocolVersion != PROTOCOL_VERSION) {
        session.send(ServerPacket.AuthResult(false, "Protocol mismatch: please update your client.", serverProtocolVersion = PROTOCOL_VERSION))
        return
    }
    if (session.characterId != null) {
        session.send(ServerPacket.AuthResult(false, "Already logged in on this connection."))
        return
    }
    val tickets = devTickets
    if (tickets != null && packet.token.startsWith(DevTickets.PREFIX)) {
        // A one-time dev ticket stands in for the password; it is never accepted unless the operator started the server with --dev-login.
        val ticketAccount = tickets.redeem(packet.token)?.let { dataStore.accounts.findByUsername(it) }
        if (ticketAccount == null) {
            rejectLogin(session, "That login ticket is invalid, expired or already used.")
            return
        }
        banMessage(ticketAccount)?.let { why ->
            session.send(ServerPacket.AuthResult(false, why))
            return
        }
        org.slf4j.LoggerFactory.getLogger("Security").warn("Dev ticket login for account '{}' from {}", ticketAccount.username, session.sessionId)
        // Automation and developers get no tip windows (they only cover the screen).
        tips.quietAccount(ticketAccount.id)
        completeLogin(session, ticketAccount, null)
        return
    }
    if (!sessionConfig.resume) {
        rejectLogin(session, "Session resume is disabled on this server. Please log in again.")
        return
    }
    val redeemed = resumeTokens.redeemEntry(packet.token)
    val account = redeemed?.let { dataStore.accounts.findById(it.accountId) }
    if (account == null) {
        rejectLogin(session, "Your session expired. Please log in again.")
        return
    }
    banMessage(account)?.let { why ->
        session.send(ServerPacket.AuthResult(false, why))
        return
    }
    completeLogin(session, account, redeemed.characterId)
}

/** Ends any older session still holding [characterId] (a dead connection nobody has noticed yet, or another device). */
internal fun MorganaWorldCoordinator.evictExistingSession(characterId: String, replacement: ClientSession) {
    val old = sessionByCharacterId[characterId] ?: return
    if (old === replacement) return
    old.send(ServerPacket.SessionEnded("Signed in from another location.", resumable = false))
    // Save and remove the character exactly as a normal disconnect would, then detach the old session from it.
    onSessionDisconnected(old)
    old.characterId = null
    old.close("Signed in from another location")
}

/** Spawns the character for an authenticated [account] on [session] and sends the login result. */
internal fun MorganaWorldCoordinator.completeLogin(session: ClientSession, account: AccountDocument, requestedCharacterId: String? = null) {
    authFailures.remove(session.sessionId)
    pendingAccountBySession.remove(session.sessionId)

    val characterId = requestedCharacterId?.takeIf { it in account.characterIds } ?: account.characterIds.firstOrNull()
    val storedChar = characterId?.let { dataStore.characters.findById(it) }
    if (storedChar == null) {
        session.send(ServerPacket.AuthResult(false, "This account has no character to play. Sign in with a client that can create one."))
        return
    }
    val syncedChar = storedChar.copy(accessLevel = account.accessLevel)

    // One character per account in the world at a time: a second device playing another character replaces the first.
    for (otherId in sessionByCharacterId.keys.toList()) {
        if (otherId != syncedChar.id && simulation.players[otherId]?.accountId == account.id) evictExistingSession(otherId, session)
    }
    evictExistingSession(syncedChar.id, session)
    session.characterId = syncedChar.id
    sessionByCharacterId[syncedChar.id] = session

    // A player who dropped out of a PvP fight is still standing in the world: pick that character up where it is.
    val reattached = ghostRemoveAtTick.remove(syncedChar.id) != null && simulation.players.containsKey(syncedChar.id)
    val spawnEvents = if (reattached) emptyList() else runInput(SimInput.SpawnPlayer(syncedChar))
    val liveChar = simulation.players[syncedChar.id] ?: syncedChar

    val activeCapabilities = buildList {
        if (simulation.modules.isEnabled(OptionalModule.SOFT_SEAMS)) add(ProtocolCapabilities.SOFT_SEAMS)
        if (sessionConfig.resume) add(ProtocolCapabilities.SESSION_RESUME)
        add(ProtocolCapabilities.REALM_INFO)
        add(ProtocolCapabilities.MAP_CACHE)
        if (simulation.modules.isEnabled(OptionalModule.ROLE_PLAY_CHAT)) add(ProtocolCapabilities.RP_CHAT)
        // Only this server's own art endpoint can batch; a "{host}" template means the art is served from here.
        if (assetBaseUrl?.contains("{host}") == true) add(ProtocolCapabilities.ASSET_BATCH)
    }

    val artV2 = clientCapabilitiesBySession[session.sessionId]?.contains(ProtocolCapabilities.ART_V2) == true
    val clientManifest = gameAssets.manifestFor(artV2)
    session.send(
        ServerPacket.AuthResult(
            success = true,
            message = "Welcome to Morgana ORPG, ${liveChar.name}! (Access: ${liveChar.accessLevel.title})" +
                if (session.isEncrypted) " [encrypted]" else "",
            character = liveChar,
            catalog = buildCatalogDto(),
            gameDefinition = simulation.game.definition,
            disabledModules = simulation.modules.disabledKeys(),
            assetManifest = assetBaseUrl?.let { clientManifest.takeIf { it.assets.isNotEmpty() } },
            assetBaseUrl = assetBaseUrl?.takeIf { clientManifest.assets.isNotEmpty() },
            resumeToken = if (sessionConfig.resume) resumeTokens.issue(account.id, session.sessionId, syncedChar.id) else null,
            serverTick = simulation.effectiveWorldTick(),
            capabilities = activeCapabilities
        )
    )
    if (!session.isEncrypted && !session.isLoopback) {
        org.slf4j.LoggerFactory.getLogger("Security").warn(
            "{} logged in over an UNENCRYPTED connection; their password crossed the network in clear text. Enable tls in server.json.",
            liveChar.name
        )
    }
    sendFullMapSnapshotTo(session, liveChar.position.mapId)
    dispatchEvents(spawnEvents)
    if (reattached) sendSystemMessage(session, "You returned to the world while still in a fight: your character stayed where it was.")
    hookRegistry.dispatchLogin(liveChar, simulation)
    if (!reattached) tips.onLogin(liveChar.id)
    announceMailOnLogin(session, liveChar.id)
    announceFriendsOnLogin(session, liveChar)
    announceGuildOnLogin(session, liveChar)
    questGuideKeys.remove(liveChar.id)
    sendQuestGuides(liveChar)
    announceExplorationOnLogin(session, liveChar)
}

/** The optional module a packet belongs to, or null for Core packets. */
internal fun MorganaWorldCoordinator.moduleOf(packet: ClientPacket): OptionalModule? = when (packet) {
    is ClientPacket.PartyAction -> OptionalModule.PARTIES
    is ClientPacket.GuildAction -> OptionalModule.GUILDS
    is ClientPacket.SendMail, is ClientPacket.MailAction -> OptionalModule.MAIL
    is ClientPacket.FriendAction -> OptionalModule.FRIENDS
    is ClientPacket.MarketAction -> OptionalModule.MARKET
    is ClientPacket.IgnoreAction -> OptionalModule.IGNORE
    is ClientPacket.TradeAction -> OptionalModule.TRADING
    is ClientPacket.CraftRecipe -> OptionalModule.CRAFTING
    is ClientPacket.SendChat -> when (packet.channel) {
        ChatChannel.PARTY -> OptionalModule.PARTIES
        ChatChannel.GUILD -> OptionalModule.GUILDS
        else -> null
    }
    else -> null
}

/** The request as a plugin sees it, or null for packets plugins are not asked about (movement, UI plumbing, slash commands). */
internal fun MorganaWorldCoordinator.playerActionOf(player: CharacterState, packet: ClientPacket): PlayerAction? {
    fun itemIn(slot: Int): Int? = player.inventory.slots.getOrNull(slot)?.itemId
    return when (packet) {
        is ClientPacket.SendChat -> packet.message.trim().takeIf { it.isNotEmpty() }?.let { text ->
            if (text.startsWith("/")) rolePlayCommandOf(text)?.let { PlayerAction.Chat(channelFor(it.style), it.text) }
            else PlayerAction.Chat(packet.channel, text)
        }
        is ClientPacket.AdminSlashCommand -> rolePlayCommandOf(packet.commandLine)?.let { PlayerAction.Chat(channelFor(it.style), it.text) }
        is ClientPacket.UseInventorySlot -> PlayerAction.UseItem(packet.slotIndex, itemIn(packet.slotIndex))
        is ClientPacket.DropInventorySlot -> PlayerAction.DropItem(packet.slotIndex, itemIn(packet.slotIndex), packet.amount)
        is ClientPacket.CastSpell -> PlayerAction.CastSpell(packet.spellId)
        is ClientPacket.Attack -> PlayerAction.Attack
        is ClientPacket.ShopBuy -> PlayerAction.ShopBuy(packet.shopId, packet.entryIndex, packet.quantity)
        is ClientPacket.ShopSell -> PlayerAction.ShopSell(packet.shopId, packet.inventorySlotIndex, itemIn(packet.inventorySlotIndex), packet.quantity)
        is ClientPacket.CraftRecipe -> PlayerAction.Craft(packet.recipeId)
        is ClientPacket.CustomAction -> PlayerAction.Custom(packet.actionId, packet.params)
        else -> null
    }
}
