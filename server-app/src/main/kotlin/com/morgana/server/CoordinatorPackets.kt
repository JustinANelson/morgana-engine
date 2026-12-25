package com.morgana.server

import com.morgana.domain.access.PermissionFlag
import com.morgana.domain.entity.HotbarSlot
import com.morgana.domain.event.EventDefinition
import com.morgana.domain.event.EventPage
import com.morgana.server.assets.GameAssets
import com.morgana.domain.replay.SimInput
import com.morgana.domain.validation.ContentCatalog
import com.morgana.domain.validation.ContentCollection
import com.morgana.domain.validation.ContentValidator
import com.morgana.domain.validation.toContentCatalog
import com.morgana.persistence.AccountRepository
import com.morgana.protocol.ChatChannel
import com.morgana.protocol.ClientPacket
import com.morgana.protocol.PROTOCOL_VERSION
import com.morgana.protocol.ProtocolCapabilities
import com.morgana.protocol.PluginWindowDto
import com.morgana.protocol.ServerPacket

/**
 * Entry point for transport threads: does password hashing/verification WITHOUT holding the
 * coordinator lock (only a brief locked lookup), then applies the packet under the lock.
 */
internal fun MorganaWorldCoordinator.handleClientPacketOffLockImpl(session: ClientSession, packet: ClientPacket) {
    // Admit before any password hashing: a flood of logins must not be able to burn CPU.
    if (!admit(session, packet)) return
    if (packet !is ClientPacket.Authenticate || packet.protocolVersion != PROTOCOL_VERSION ||
        packet.password.length > InputLimits.MAX_PASSWORD
    ) {
        handleClientPacketImpl(session, packet, null)
        return
    }
    val storedHash = lookupPasswordHash(packet.username.trim())
    val check = if (storedHash != null) {
        val ok = AccountRepository.verifyPassword(packet.password, storedHash)
        val fresh = if (ok && AccountRepository.passwordNeedsUpgrade(storedHash)) {
            AccountRepository.hashPassword(packet.password)
        } else null
        MorganaWorldCoordinator.CredentialCheck(storedHash, ok, fresh)
    } else {
        MorganaWorldCoordinator.CredentialCheck(null, false, if (packet.registerIfNew) AccountRepository.hashPassword(packet.password) else null)
    }
    handleClientPacketImpl(session, packet, check)
}

/** Reads the stored hash under the coordinator lock: account data is also changed by the tick and by other sessions. */
internal fun MorganaWorldCoordinator.lookupPasswordHash(username: String): String? = synchronized(this) {
    if (username.length in 2..20) dataStore.accounts.findByUsername(username)?.passwordHash else null
}

/** Entry point for tests and in-process callers; network threads use [handleClientPacketOffLock]. */
internal fun MorganaWorldCoordinator.handleClientPacketImpl(session: ClientSession, packet: ClientPacket) {
    if (admit(session, packet)) handleClientPacketImpl(session, packet, null)
}

/** Applies the flood limits; returns false (after notifying or disconnecting the player) if the packet must be ignored. */
internal fun MorganaWorldCoordinator.admit(session: ClientSession, packet: ClientPacket): Boolean {
    val decision = limiter.admit(session.sessionId, session.characterId != null, packet)
    if (decision.allowed) return true
    decision.notice?.let { sendSystemMessage(session, it) }
    if (decision.verdict == LimitVerdict.KICK) {
        org.slf4j.LoggerFactory.getLogger("Security").warn(
            "Disconnecting session {} ({}): {} flood", session.sessionId, session.characterId ?: "not logged in", decision.packetClass.label
        )
        reportAbuse(session, "packet flood")
        session.close("Packet flood")
    }
    return false
}

/**
 * Applies [packet] under the coordinator lock. Netty calls this from several I/O threads while the tick thread steps the same
 * simulation, so without the lock its plain collections (the arena queue, players, parties) get corrupted.
 */
internal fun MorganaWorldCoordinator.handleClientPacketImpl(session: ClientSession, packet: ClientPacket, check: MorganaWorldCoordinator.CredentialCheck?) =
    synchronized(this) { applyClientPacket(session, packet, check) }

/** The packet dispatch itself; call it only while holding the coordinator lock. */
private fun MorganaWorldCoordinator.applyClientPacket(session: ClientSession, packet: ClientPacket, check: MorganaWorldCoordinator.CredentialCheck?) {
    when (packet) {
        is ClientPacket.Authenticate -> handleAuthentication(session, packet, check)
        is ClientPacket.ResumeSession -> handleResume(session, packet)
        is ClientPacket.ChooseCharacter, is ClientPacket.CreateCharacter, is ClientPacket.DeleteCharacter -> handleCharacterRequest(session, packet)
        is ClientPacket.Ping -> {
            val health = lastScriptHealth
            val degraded = if (health.healthy) emptyList() else listOf("scripts")
            session.send(ServerPacket.Pong(packet.clientTimestampMs, simulation.effectiveWorldTick(), health.healthy, degraded))
        }
        is ClientPacket.RequestMapResync -> resyncMaps(session)
        is ClientPacket.RequestWorldMap -> sendWorldMapDetail(session)
        is ClientPacket.RequestRealmInfo -> session.send(
            ServerPacket.RealmInfo(
                gameId = simulation.game.definition.id,
                gameName = simulation.game.definition.name,
                classes = realmClassSummaries()
            )
        )
        else -> {
            val charId = session.characterId ?: return
            handleAuthenticatedPacket(session, charId, packet)
        }
    }
}

/** Show a server message to one online player (used by plugins). Returns false if they are not online. */
internal fun MorganaWorldCoordinator.messagePlayerImpl(characterId: String, text: String): Boolean {
    val session = sessionByCharacterId[characterId] ?: return false
    sendSystemMessage(session, text)
    return true
}

internal fun MorganaWorldCoordinator.handleAuthenticatedPacket(session: ClientSession, charId: String, packet: ClientPacket) {
    InputLimits.violation(packet)?.let {
        sendSystemMessage(session, it)
        return
    }
    // Refuse packets for switched-off optional modules up front, with feedback, before anything is recorded.
    val module = moduleOf(packet)
    if (module != null && !simulation.modules.isEnabled(module)) {
        sendSystemMessage(session, "${module.displayName} is switched off on this server.")
        return
    }
    // Plugins may refuse a request before the server acts on it (nothing is run or recorded).
    val player = simulation.players[charId]
    if (player != null && packet is ClientPacket.ShopSell && packet.slotIndices.isNotEmpty()) {
        for (slotIdx in packet.slotIndices) {
            val itemId = player.inventory.slots.getOrNull(slotIdx)?.itemId
            val qty = player.inventory.slots.getOrNull(slotIdx)?.amount ?: 1
            val decision = hookRegistry.dispatchBeforeAction(player, PlayerAction.ShopSell(packet.shopId, slotIdx, itemId, qty), simulation)
            if (decision is HookDecision.Deny) {
                if (decision.reason.isNotBlank()) sendSystemMessage(session, decision.reason)
                return
            }
        }
    } else {
        val action = if (player != null) playerActionOf(player, packet) else null
        if (player != null && action != null) {
            val decision = hookRegistry.dispatchBeforeAction(player, action, simulation)
            if (decision is HookDecision.Deny) {
                if (decision.reason.isNotBlank()) sendSystemMessage(session, decision.reason)
                return
            }
        }
    }
    TrainingPacketHandlers.handle(simulation, charId, packet)?.let { events ->
        dispatchEvents(events)
        return
    }
    when (packet) {
        is ClientPacket.MoveInput -> {
            // Steps bunched by the network wait for a later tick instead of being dropped (see MoveInputQueue).
            val queue = moveQueues.getOrPut(session.sessionId) { MoveInputQueue() }
            queue.offer(packet, simulation.moveAllowedNow(charId, packet.mode))?.let { applyMove(charId, queue, it) }
        }
        is ClientPacket.FaceDirection -> {
            val cur = simulation.players[charId] ?: return
            val updated = cur.copy(position = cur.position.copy(direction = packet.direction))
            setPlayerState(updated)
            broadcastPlayerUpdate(updated)
        }
        is ClientPacket.Attack -> dispatchEvents(runInput(SimInput.Attack(charId)))
        is ClientPacket.CastSpell -> dispatchEvents(
            runInput(SimInput.CastSpell(charId, packet.spellId, packet.targetEntityId, packet.targetTileX, packet.targetTileY))
        )
        is ClientPacket.CustomAction -> dispatchEvents(
            runInput(SimInput.CustomAction(charId, packet.actionId, packet.params))
        )
        is ClientPacket.UnitOrder -> dispatchEvents(
            runInput(SimInput.UnitOrder(charId, packet.entityIds.take(64), packet.action, packet.tileX, packet.tileY, packet.targetEntityId))
        )
        is ClientPacket.InteractFacing -> dispatchEvents(runInput(SimInput.InteractFacing(charId)))
        is ClientPacket.PickupGroundItem -> dispatchEvents(runInput(SimInput.PickupGroundItem(charId)))
        is ClientPacket.UseInventorySlot -> dispatchEvents(runInput(SimInput.UseInventorySlot(charId, packet.slotIndex)))
        is ClientPacket.DropInventorySlot -> dispatchEvents(runInput(SimInput.DropInventorySlot(charId, packet.slotIndex, packet.amount)))
        is ClientPacket.SortInventory -> dispatchEvents(runInput(SimInput.SortInventory(charId)))
        is ClientPacket.SwapInventorySlots -> {
            val cur = simulation.players[charId] ?: return
            val updated = cur.copy(inventory = cur.inventory.swapSlots(packet.fromSlot, packet.toSlot))
            setPlayerState(updated)
            session.send(characterSync(updated))
        }
        is ClientPacket.MergeGear -> dispatchEvents(runInput(SimInput.MergeGear(charId, packet.targetSlotIndex, packet.materialSlotIndex)))
        is ClientPacket.UnequipSlot -> dispatchEvents(runInput(SimInput.UnequipSlot(charId, packet.slot)))
        is ClientPacket.AllocateStatPoint -> dispatchEvents(runInput(SimInput.AllocateStatPoint(charId, packet.attributeId)))
        is ClientPacket.SetPkMode -> dispatchEvents(runInput(SimInput.SetPkMode(charId, packet.mode)))
        is ClientPacket.UpdateAppearance -> {
            val cur = simulation.players[charId] ?: return
            val catalog = simulation.game.definition.appearance ?: return
            val baseLayers = catalog.resolveBaseLayers(packet.appearance)
            val updated = cur.copy(paperdollBaseLayers = baseLayers)
            setPlayerState(updated)
            broadcastPlayerUpdate(updated)
            session.send(characterSync(updated))
            session.send(ServerPacket.ChatBroadcast(channel = ChatChannel.BROADCAST, senderEntityId = "", senderName = "System", message = "Appearance updated."))
        }
        is ClientPacket.EquipUltimate -> {
            val updated = simulation.equipUltimateSkill(charId, packet.skillId) ?: return
            setPlayerState(updated)
            session.send(characterSync(updated))
            val msg = if (packet.skillId == 0) "Unequipped ultimate skill."
            else "Equipped ultimate: ${simulation.actionSkills[packet.skillId]?.name ?: "#${packet.skillId}"}."
            session.send(ServerPacket.ChatBroadcast(channel = ChatChannel.BROADCAST, senderEntityId = "", senderName = "System", message = msg))
        }
        is ClientPacket.JumpTo -> dispatchEvents(runInput(SimInput.JumpTo(charId, packet.targetX, packet.targetY)))
        is ClientPacket.SetHotbarSlot -> {
            val cur = simulation.players[charId] ?: return
            if (packet.hotbarIndex !in 0..9) return
            val mutableHotbar = cur.hotbar.toMutableList()
            mutableHotbar[packet.hotbarIndex] = HotbarSlot(packet.hotbarIndex, packet.type, packet.targetId)
            val updated = cur.copy(hotbar = mutableHotbar)
            setPlayerState(updated)
            session.send(characterSync(updated))
        }
        is ClientPacket.SendChat -> handleChat(session, charId, packet)
        is ClientPacket.ShopBuy -> dispatchEvents(runInput(SimInput.ShopBuy(charId, packet.shopId, packet.entryIndex, packet.quantity)))
        is ClientPacket.ShopSell -> dispatchEvents(runInput(SimInput.ShopSell(charId, packet.shopId, packet.inventorySlotIndex, packet.quantity, packet.slotIndices)))
        is ClientPacket.ShopBuyback -> dispatchEvents(runInput(SimInput.ShopBuyback(charId, packet.shopId, packet.entryIndex)))
        is ClientPacket.BankDeposit -> dispatchEvents(runInput(SimInput.BankDeposit(charId, packet.inventorySlotIndex, packet.amount)))
        is ClientPacket.BankWithdraw -> dispatchEvents(runInput(SimInput.BankWithdraw(charId, packet.bankSlotIndex, packet.amount)))
        is ClientPacket.GuildBankDeposit -> dispatchEvents(runInput(SimInput.GuildBankDeposit(charId, packet.inventorySlotIndex, packet.amount, packet.tab)))
        is ClientPacket.GuildBankUpgrade -> dispatchEvents(runInput(SimInput.UpgradeGuildBank(charId)))
        is ClientPacket.GuildBankWithdraw -> dispatchEvents(runInput(SimInput.GuildBankWithdraw(charId, packet.bankSlotIndex, packet.amount)))
        is ClientPacket.GuildBankSetAccess -> dispatchEvents(runInput(SimInput.SetGuildBankAccess(charId, packet.rank)))
        is ClientPacket.CraftRecipe -> dispatchEvents(runInput(SimInput.CraftRecipe(charId, packet.recipeId)))
        is ClientPacket.SelectDialogueChoice -> dispatchEvents(runInput(SimInput.SelectDialogueChoice(charId, packet.eventId, packet.choiceIndex)))
        is ClientPacket.SubmitTextInput -> dispatchEvents(runInput(SimInput.SubmitTextInput(charId, packet.eventId, packet.value, packet.cancelled)))
        is ClientPacket.PartyAction -> handlePartyAction(charId, packet)
        is ClientPacket.GuildAction -> handleGuildAction(charId, packet)
        is ClientPacket.SendMail -> handleSendMail(charId, packet)
        is ClientPacket.FriendAction -> handleFriendAction(charId, packet)
        is ClientPacket.MarketAction -> handleMarketAction(charId, packet)
        is ClientPacket.IgnoreAction -> handleIgnoreAction(charId, packet)
        is ClientPacket.MailAction -> handleMailAction(charId, packet)
        is ClientPacket.TradeAction -> handleTradeAction(charId, packet)
        is ClientPacket.AdminSlashCommand -> {
            if (packet.commandLine.trim().removePrefix("/").trim().equals("reload", ignoreCase = true)) {
                handleReloadCommand(session, charId)
            } else if (handleServerCommand(session, charId, packet.commandLine)) {
                // handled by the server itself: IP bans, plugins, moderation
            } else {
                dispatchEvents(runInput(SimInput.AdminCommand(charId, packet.commandLine)))
            }
        }
        // --- Live F1 Admin Editor Handlers ---
        is ClientPacket.RequestAdminCatalog -> {
            session.send(ServerPacket.ContentCatalogUpdated(buildCatalogDto(), "Catalog loaded."))
        }
        is ClientPacket.SaveMapDefinition -> {
            if (!acceptEdit(session, ContentCollection.MAPS, packet.map.id) { it.copy(maps = it.maps + (packet.map.id to packet.map)) }) return
            recorder?.markGap("live Map edit")
            val events = simulation.applyLiveMapEdit(charId, packet.map)
            if (events.isNotEmpty()) {
                val savedMap = simulation.maps[packet.map.id] ?: packet.map
                dataStore.world.maps.save(savedMap.id, savedMap)
                dispatchEvents(events)
            }
        }
        is ClientPacket.SaveItemDefinition -> {
            if (!acceptEdit(session, ContentCollection.ITEMS, packet.item.id) { it.copy(items = it.items + (packet.item.id to packet.item)) }) return
            recorder?.markGap("live Item edit")
            val events = simulation.applyLiveItemEdit(charId, packet.item)
            if (events.isNotEmpty()) {
                dataStore.world.items.save(packet.item.id, packet.item)
                dispatchEvents(events)
            }
        }
        is ClientPacket.SaveNpcDefinition -> {
            if (!acceptEdit(session, ContentCollection.NPCS, packet.npc.id) { it.copy(npcs = it.npcs + (packet.npc.id to packet.npc)) }) return
            recorder?.markGap("live Npc edit")
            val events = simulation.applyLiveNpcEdit(charId, packet.npc)
            if (events.isNotEmpty()) {
                dataStore.world.npcs.save(packet.npc.id, packet.npc)
                dispatchEvents(events)
            }
        }
        is ClientPacket.SaveSpellDefinition -> {
            if (!acceptEdit(session, ContentCollection.SPELLS, packet.spell.id) { it.copy(spells = it.spells + (packet.spell.id to packet.spell)) }) return
            recorder?.markGap("live Spell edit")
            val events = simulation.applyLiveSpellEdit(charId, packet.spell)
            if (events.isNotEmpty()) {
                dataStore.world.spells.save(packet.spell.id, packet.spell)
                dispatchEvents(events)
            }
        }
        is ClientPacket.SaveShopDefinition -> {
            if (!acceptEdit(session, ContentCollection.SHOPS, packet.shop.id) { it.copy(shops = it.shops + (packet.shop.id to packet.shop)) }) return
            recorder?.markGap("live Shop edit")
            val events = simulation.applyLiveShopEdit(charId, packet.shop)
            if (events.isNotEmpty()) {
                dataStore.world.shops.save(packet.shop.id, packet.shop)
                dispatchEvents(events)
            }
        }
        is ClientPacket.SaveResourceDefinition -> {
            if (!acceptEdit(session, ContentCollection.RESOURCES, packet.resource.id) { it.copy(resources = it.resources + (packet.resource.id to packet.resource)) }) return
            recorder?.markGap("live Resource edit")
            val events = simulation.applyLiveResourceEdit(charId, packet.resource)
            if (events.isNotEmpty()) {
                dataStore.world.resources.save(packet.resource.id, packet.resource)
                dispatchEvents(events)
            }
        }
        is ClientPacket.SaveGameDefinition -> handleSaveGame(session, charId, packet.game)
        is ClientPacket.SaveActionSkillDefinition -> {
            val def = packet.skill
            if (!acceptEdit(session, ContentCollection.ACTION_SKILLS, def.id) { it.copy(actionSkills = it.actionSkills + (def.id to def)) }) return
            recorder?.markGap("live Action skill edit")
            val events = simulation.applyLiveActionSkillEdit(charId, def)
            if (events.isNotEmpty()) {
                dataStore.world.actionSkills.save(def.id, def)
                dispatchEvents(events)
            }
        }
        is ClientPacket.SaveWeaponSetDefinition -> {
            val def = packet.weaponSet
            if (!acceptEdit(session, ContentCollection.WEAPON_SETS, def.id) { it.copy(weaponSets = it.weaponSets + (def.id to def)) }) return
            recorder?.markGap("live Weapon set edit")
            val events = simulation.applyLiveWeaponSetEdit(charId, def)
            if (events.isNotEmpty()) {
                dataStore.world.weaponSets.save(def.id, def)
                dispatchEvents(events)
            }
        }
        is ClientPacket.SetModules -> handleSetModules(session, charId, packet.disabled)
        is ClientPacket.SaveClassDefinition -> {
            val def = packet.classDefinition
            if (!acceptEdit(session, ContentCollection.CLASSES, def.id) { it.copy(classes = it.classes + (def.id to def)) }) return
            recorder?.markGap("live Class edit")
            val events = simulation.applyLiveClassEdit(charId, def)
            if (events.isNotEmpty()) {
                dataStore.world.classes.save(def.id, def)
                dispatchEvents(events)
            }
        }
        is ClientPacket.SaveRecipeDefinition -> {
            if (!acceptEdit(session, ContentCollection.RECIPES, packet.recipe.id) { it.copy(recipes = it.recipes + (packet.recipe.id to packet.recipe)) }) return
            recorder?.markGap("live Recipe edit")
            val events = simulation.applyLiveRecipeEdit(charId, packet.recipe)
            if (events.isNotEmpty()) {
                dataStore.world.recipes.save(packet.recipe.id, packet.recipe)
                dispatchEvents(events)
            }
        }
        is ClientPacket.SaveQuestDefinition -> {
            if (!acceptEdit(session, ContentCollection.QUESTS, packet.quest.id) { it.copy(quests = it.quests + (packet.quest.id to packet.quest)) }) return
            recorder?.markGap("live Quest edit")
            val events = simulation.applyLiveQuestEdit(charId, packet.quest)
            if (events.isNotEmpty()) {
                dataStore.world.quests.save(packet.quest.id, packet.quest)
                dispatchEvents(events)
            }
        }
        is ClientPacket.SaveEventDefinition -> {
            if (!acceptEdit(session, ContentCollection.EVENTS, packet.event.id) { it.copy(events = it.events + (packet.event.id to packet.event)) }) return
            recorder?.markGap("live Event edit")
            val events = simulation.applyLiveEventEdit(charId, packet.event)
            if (events.isNotEmpty()) {
                dataStore.world.events.save(packet.event.id, packet.event)
                dispatchEvents(events)
            }
        }
        is ClientPacket.SaveCommonEventDefinition -> {
            if (!acceptEdit(session, ContentCollection.COMMON_EVENTS, packet.commonEvent.id) {
                    it.copy(commonEvents = it.commonEvents + (packet.commonEvent.id to packet.commonEvent))
                }) return
            recorder?.markGap("live Common Event edit")
            val events = simulation.applyLiveCommonEventEdit(charId, packet.commonEvent)
            if (events.isNotEmpty()) {
                dataStore.world.commonEvents.save(packet.commonEvent.id, packet.commonEvent)
                dispatchEvents(events)
            }
        }
        is ClientPacket.TestEventCommands -> {
            val admin = simulation.players[charId] ?: return
            if (!admin.accessLevel.hasPermission(PermissionFlag.EDIT_CONTENT)) return
            val synthetic = EventDefinition(
                id = packet.eventId.coerceAtLeast(1),
                name = "Event test",
                pages = listOf(EventPage(commands = packet.commands))
            )
            if (!acceptEdit(session, ContentCollection.EVENTS, synthetic.id, action = "Test") {
                    it.copy(events = it.events + (synthetic.id to synthetic))
                }) return
            recorder?.markGap("live Event test")
            val events = simulation.testEventCommands(charId, packet.eventId, packet.commands)
            if (events.isNotEmpty()) dispatchEvents(events)
        }
        is ClientPacket.SaveAnimationDefinition -> {
            if (!acceptEdit(session, ContentCollection.ANIMATIONS, packet.animation.id) { it.copy(animations = it.animations + (packet.animation.id to packet.animation)) }) return
            recorder?.markGap("live Animation edit")
            val events = simulation.applyLiveAnimationEdit(charId, packet.animation)
            if (events.isNotEmpty()) {
                dataStore.world.animations.save(packet.animation.id, packet.animation)
                dispatchEvents(events)
            }
        }
        is ClientPacket.SaveTilesetDefinition -> {
            val tileset = packet.tileset
            if (!acceptEdit(session, ContentCollection.TILESETS, tileset.id) { it.copy(tilesets = it.tilesets + (tileset.id to tileset)) }) return
            recorder?.markGap("live Tileset edit")
            val events = simulation.applyLiveTilesetEdit(charId, tileset)
            if (events.isNotEmpty()) {
                dataStore.world.tilesets.save(tileset.id, tileset)
                dispatchEvents(events)
            }
        }
        is ClientPacket.ImportGameArt -> {
            val admin = simulation.players[charId] ?: return
            if (!admin.accessLevel.hasPermission(PermissionFlag.EDIT_CONTENT)) {
                sendSystemMessage(session, "Art import rejected: EDIT_CONTENT permission required.")
                return
            }
            val bytes = com.morgana.protocol.Base64Codec.decodeOrNull(packet.pngBase64)
            if (bytes == null) {
                sendSystemMessage(session, "Art import rejected: invalid PNG payload encoding.")
                return
            }
            when (val outcome = GameAssets.importPng(
                gameDir = dataStore.gameDir,
                gameId = simulation.game.definition.id,
                kind = packet.kind,
                assetId = packet.assetId,
                bytes = bytes,
                sprites = simulation.game.definition.sprites,
                tileArtSize = simulation.game.definition.tileArtSize
            )) {
                is GameAssets.ImportOutcome.Rejected -> {
                    sendSystemMessage(session, "Art import rejected: ${outcome.reason}")
                }
                is GameAssets.ImportOutcome.Accepted -> {
                    gameAssets = outcome.updated
                    recorder?.markGap("live Art import ${outcome.entry.path}")
                    for (target in sessionByCharacterId.values) {
                        val artV2 = clientCapabilitiesBySession[target.sessionId]?.contains(ProtocolCapabilities.ART_V2) == true
                        if (artV2 || outcome.entry.kind == com.morgana.protocol.realms.AssetKind.TILESET ||
                            outcome.entry.kind == com.morgana.protocol.realms.AssetKind.SPRITE
                        ) {
                            target.send(
                                ServerPacket.GameArtUpdated(
                                    entry = outcome.entry,
                                    manifest = outcome.updated.manifestFor(artV2),
                                    pngBase64 = packet.pngBase64
                                )
                            )
                        }
                    }
                    sendSystemMessage(session, "Updated art assets/${outcome.entry.path}.")
                }
            }
        }
        is ClientPacket.TipsControl -> {
            val text = tips.control(charId, packet.action)
            if (text.isNotEmpty()) sendSystemMessage(session, text)
        }
        is ClientPacket.PluginMessage -> {
            val me = simulation.players[charId] ?: return
            hookRegistry.dispatchPluginMessage(me, packet.channel, packet.payload, simulation)
        }
        is ClientPacket.PluginAction -> {
            val me = simulation.players[charId] ?: return
            // Only buttons/actions of a window this server opened for this player, and only enabled ones.
            val window = pluginWindows[charId]?.get(packet.windowId)
            val matchesDropAction = window != null && packet.buttonId.isNotEmpty() &&
                window.canvasNodes.any { it.enabled && it.dropTarget && it.dropAction == packet.buttonId }
            val matchesCanvasAction = window != null && packet.buttonId.isNotEmpty() &&
                window.canvasNodes.any { it.enabled && it.action == packet.buttonId }
            val pressable = window != null && packet.buttonId.isNotEmpty() &&
                (window.buttons.any { it.id == packet.buttonId && it.enabled } ||
                    window.rows.any { it.action == packet.buttonId } ||
                    window.tabs.any { it.id == packet.buttonId } ||
                    window.cards.any { it.enabled && it.action == packet.buttonId } ||
                    matchesCanvasAction ||
                    matchesDropAction)
            if (window != null && pressable) {
                // Keep only the window's own inputs, each cut to its limit.
                val values = window.inputs.mapNotNull { input -> packet.values[input.id]?.let { input.id to it.take(input.maxLength) } }.toMap().toMutableMap()
                if (matchesDropAction) {
                    val dragId = packet.values["drag_id"] ?: return
                    val dropId = packet.values["drop_id"] ?: return
                    val dragged = window.canvasNodes.firstOrNull { it.id == dragId && it.enabled && it.draggable } ?: return
                    val target = window.canvasNodes.firstOrNull { it.id == dropId && it.enabled && it.dropTarget && it.dropAction == packet.buttonId } ?: return
                    if (target.acceptGroup.isNotEmpty() && target.acceptGroup != dragged.dragGroup) return
                    values["drag_id"] = dragged.id
                    values["drop_id"] = target.id
                    values["drag_group"] = dragged.dragGroup
                } else if (matchesCanvasAction) {
                    val nodeId = packet.values["node_id"]
                    if (nodeId != null && window.canvasNodes.any { it.id == nodeId && it.enabled && it.action == packet.buttonId }) {
                        values["node_id"] = nodeId
                    }
                }
                val scriptHook = scriptWindowHooks[charId]?.get(packet.windowId)
                if (scriptHook != null) {
                    dispatchEvents(runInput(SimInput.ScriptWindowAction(charId, scriptHook, packet.windowId.removePrefix(SCRIPT_WINDOW_PREFIX), packet.buttonId, values)))
                } else {
                    hookRegistry.dispatchPluginAction(me, packet.windowId, packet.buttonId, values, simulation)
                }
            }
        }
        is ClientPacket.PluginWindowClosed -> {
            val me = simulation.players[charId] ?: return
            val existing = pluginWindows[charId]?.get(packet.windowId)
            if (existing != null && !existing.closable) return
            if (pluginWindows[charId]?.remove(packet.windowId) != null && scriptWindowHooks[charId]?.remove(packet.windowId) == null) {
                hookRegistry.dispatchPluginWindowClosed(me, packet.windowId, simulation)
            }
        }
        else -> {}
    }
}



/** Shows a script's window with the standard plugin window; a press comes back as [SimInput.ScriptWindowAction]. */
internal fun MorganaWorldCoordinator.openScriptWindow(characterId: String, window: com.morgana.domain.script.ScriptWindow) {
    val dto = PluginWindowDto(
        id = SCRIPT_WINDOW_PREFIX + window.name,
        title = window.title,
        lines = window.lines,
        rows = window.rows.map {
            com.morgana.protocol.PluginWindowRow(
                it.label, it.value, it.action, it.iconId, it.spriteId,
                it.barValue, it.barMax, it.barColor, it.badge, it.badgeColor, it.color
            )
        },
        buttons = window.buttons.map { com.morgana.protocol.PluginWindowButton(it.id, it.label, it.enabled, it.color, it.iconId) },
        inputs = window.inputs.map { com.morgana.protocol.PluginWindowInput(it.id, it.label, it.hint, it.initial, it.maxLength) },
        layout = window.layout,
        closable = window.closable,
        tabs = window.tabs.map { com.morgana.protocol.PluginWindowTab(it.id, it.label, it.active) },
        bars = window.bars.map { com.morgana.protocol.PluginWindowBar(it.label, it.value, it.max, it.color, it.text) },
        cards = window.cards.map {
            com.morgana.protocol.PluginWindowCard(
                it.id, it.title, it.subtitle, it.badge, it.badgeColor, it.iconId, it.spriteId,
                it.barValue, it.barMax, it.barColor, it.color, it.action, it.selected, it.enabled
            )
        },
        cardColumns = window.cardColumns,
        canvasNodes = window.canvasNodes.map {
            com.morgana.protocol.PluginWindowCanvasNode(
                id = it.id, kind = it.kind, x = it.x, y = it.y, w = it.w, h = it.h,
                zIndex = it.zIndex, alpha = it.alpha, rotationDeg = it.rotationDeg,
                text = it.text, subtitle = it.subtitle, color = it.color, bgColor = it.bgColor,
                picture = it.picture, iconId = it.iconId, spriteId = it.spriteId,
                barValue = it.barValue, barMax = it.barMax, badge = it.badge, badgeColor = it.badgeColor,
                action = it.action, draggable = it.draggable, dragGroup = it.dragGroup,
                dropTarget = it.dropTarget, acceptGroup = it.acceptGroup, dropAction = it.dropAction,
                tweenMs = it.tweenMs, easing = it.easing, hoverScale = it.hoverScale,
                enabled = it.enabled, selected = it.selected
            )
        },
        canvasWidth = window.canvasWidth,
        canvasHeight = window.canvasHeight,
        backdrop = window.backdrop
    )
    val problem = dto.problem()
    if (problem != null) {
        org.slf4j.LoggerFactory.getLogger("ScriptWindow").warn("Script window {} for {} not shown: {}", dto.id, characterId, problem)
        return
    }
    if (openPluginWindow(characterId, dto)) scriptWindowHooks.getOrPut(characterId) { HashMap() }[dto.id] = window.hook
}

internal fun MorganaWorldCoordinator.supportsPluginUi(characterId: String): Boolean {
    val session = sessionByCharacterId[characterId] ?: return false
    return clientCapabilitiesBySession[session.sessionId]?.contains(ProtocolCapabilities.PLUGIN_UI) == true
}

/** Send a plugin message to one online player. False when they are offline or their client lacks `plugin_ui`. */
internal fun MorganaWorldCoordinator.sendPluginMessageImpl(characterId: String, channel: String, payload: Map<String, String>): Boolean {
    if (!supportsPluginUi(characterId)) return false
    sessionByCharacterId[characterId]?.send(ServerPacket.PluginMessage(channel, payload))
    return true
}

/** Open (or replace) a plugin window for one player. False when they are offline or their client lacks `plugin_ui`. */
internal fun MorganaWorldCoordinator.openPluginWindowImpl(characterId: String, window: PluginWindowDto): Boolean {
    if (!supportsPluginUi(characterId)) return false
    pluginWindows.getOrPut(characterId) { linkedMapOf() }[window.id] = window
    sessionByCharacterId[characterId]?.send(ServerPacket.PluginWindow(window))
    return true
}

/** Close a plugin window for one player (no-op if it is not open). */
internal fun MorganaWorldCoordinator.closePluginWindowImpl(characterId: String, windowId: String): Boolean {
    if (pluginWindows[characterId]?.remove(windowId) == null) return false
    sessionByCharacterId[characterId]?.send(ServerPacket.PluginWindowClose(windowId))
    return true
}


/** The ids of the plugin windows open for a player. */
internal fun MorganaWorldCoordinator.openPluginWindowIdsImpl(characterId: String): Set<String> = pluginWindows[characterId]?.keys?.toSet().orEmpty()

/**
 * Validates a candidate F1 edit (schema ranges + cross-document references) against the live catalog.
 * Rejects the save and tells the editor exactly what is wrong; only issues on the edited document block it.
 */
internal fun MorganaWorldCoordinator.acceptEdit(
    session: ClientSession,
    collection: ContentCollection,
    id: Int,
    action: String = "Save",
    withCandidate: (ContentCatalog) -> ContentCatalog
): Boolean {
    val report = ContentValidator.validate(withCandidate(simulation.toContentCatalog()), simulation.game.definition).forDocument(collection, id)
    if (report.isValid) return true
    val shown = report.errors.take(3).joinToString("; ") { "${it.pointer.ifEmpty { "/" }}: ${it.message}" }
    val more = if (report.errors.size > 3) " (+${report.errors.size - 3} more)" else ""
    sendSystemMessage(session, "$action rejected for ${collection.directoryName} #$id: $shown$more")
    return false
}
