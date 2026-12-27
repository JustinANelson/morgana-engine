package com.morgana.server

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.MailMessageDocument
import com.morgana.domain.item.ItemStack
import com.morgana.domain.mail.MailRules
import com.morgana.domain.market.MarketRules
import com.morgana.domain.entity.MarketListingDocument
import com.morgana.domain.entity.ExplorationDocument
import com.morgana.domain.explore.Exploration
import com.morgana.domain.explore.ExploredMap
import com.morgana.domain.sim.MapInstances
import com.morgana.domain.social.IgnoreRules
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.replay.SimInput
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.validation.toContentCatalog
import com.morgana.protocol.ClientPacket
import com.morgana.protocol.ExploredMapInfo
import com.morgana.protocol.MailActionType
import com.morgana.protocol.MarketActionType
import com.morgana.protocol.ServerPacket
import com.morgana.protocol.TradeActionType
import java.util.UUID

internal fun MorganaWorldCoordinator.sendMarket(characterId: String) {
    val open = dataStore.social.marketListings.findAll()
        .sortedWith(compareByDescending<MarketListingDocument> { it.createdAtTick }.thenByDescending { it.id })
        .take(MarketRules.MAX_VISIBLE)
    sessionByCharacterId[characterId]?.send(ServerPacket.MarketListings(open))
}

/** A letter from the market itself (sale proceeds, returned items); it ignores the mailbox cap so nothing is ever lost. */
internal fun MorganaWorldCoordinator.postMarketMail(recipientId: String, subject: String, body: String, attached: ItemStack) {
    val message = MailMessageDocument(
        id = "mail-${UUID.randomUUID().toString().take(10)}",
        senderName = "Market",
        recipientCharacterId = recipientId,
        subject = subject,
        body = body,
        attachedItem = attached,
        sentAtTick = simulation.effectiveWorldTick()
    )
    dataStore.social.mail.save(message.id, message)
    sessionByCharacterId[recipientId]?.let { s ->
        sendSystemMessage(s, subject)
        sendInbox(recipientId)
    }
}

/**
 * A letter a script sent (`world.send_mail`); like market mail it ignores the mailbox cap. It reaches an offline character
 * too, which is how a script pays someone who is away. Dropped while `mail` is off or when no such character exists.
 */
internal fun MorganaWorldCoordinator.postScriptMail(ev: WorldSimulationEvent.ScriptMailRequested) {
    if (!simulation.modules.isEnabled(OptionalModule.MAIL)) return
    if (simulation.players[ev.characterId] == null && dataStore.characters.findById(ev.characterId) == null) return
    recorder?.markGap("mail")
    val message = MailMessageDocument(
        id = "mail-${UUID.randomUUID().toString().take(10)}",
        senderName = ev.senderName,
        recipientCharacterId = ev.characterId,
        subject = ev.subject,
        body = ev.body,
        attachedItem = if (ev.itemId != 0) ItemStack(ev.itemId, ev.amount) else null,
        sentAtTick = simulation.effectiveWorldTick()
    )
    dataStore.social.mail.save(message.id, message)
    sessionByCharacterId[ev.characterId]?.let { s ->
        sendSystemMessage(s, "New letter from ${ev.senderName}: ${ev.subject}")
        sendInbox(ev.characterId)
    }
}

/** Returns listings whose time ran out to their sellers by mail. */
internal fun MorganaWorldCoordinator.expireMarketListings() {
    if (!simulation.modules.isEnabled(OptionalModule.MARKET)) return
    val now = simulation.effectiveWorldTick()
    for (listing in dataStore.social.marketListings.findAll()) {
        if (!MarketRules.isExpired(listing, now)) continue
        dataStore.social.marketListings.deleteById(listing.id)
        postMarketMail(listing.sellerCharacterId, "Your market listing expired", "Nobody bought it in time, so it came back to you.", listing.item)
    }
}

internal fun MorganaWorldCoordinator.handleMarketAction(charId: String, packet: ClientPacket.MarketAction) {
    recorder?.markGap("market")
    val session = sessionByCharacterId[charId] ?: return
    val player = simulation.players[charId] ?: return
    val currency = MarketRules.currencyItem(simulation.items)
    when (packet.action) {
        MarketActionType.BROWSE -> {}
        MarketActionType.LIST -> {
            if (!simulation.modules.isEnabled(OptionalModule.MAIL)) {
                sendSystemMessage(session, "The market pays sellers by mail, and mail is switched off on this server.")
                sendMarket(charId)
                return
            }
            val stack = player.inventory.getSlot(packet.inventorySlotIndex)
            if (stack == null) { sendSystemMessage(session, "There is nothing in that slot."); return }
            val mine = dataStore.social.marketListings.findAll().count { it.sellerCharacterId == charId }
            MarketRules.listingProblem(simulation.items[stack.itemId], currency, packet.price, mine)?.let { sendSystemMessage(session, it); return }
            val (bag, taken) = player.inventory.removeFromSlot(packet.inventorySlotIndex, packet.amount)
                ?: run { sendSystemMessage(session, "You do not have that many."); return }
            val listing = MarketListingDocument(
                id = "mkt-${UUID.randomUUID().toString().take(10)}",
                sellerCharacterId = charId,
                sellerName = player.name,
                item = taken,
                priceCurrencyAmount = packet.price,
                createdAtTick = simulation.effectiveWorldTick()
            )
            dataStore.social.marketListings.save(listing.id, listing)
            val updated = player.copy(inventory = bag)
            setPlayerState(updated)
            session.send(characterSync(updated))
            sendSystemMessage(session, "Listed ${simulation.items[taken.itemId]?.name ?: "item"} x${taken.amount} for ${packet.price}. The market keeps ${MarketRules.TAX_PERCENT}% when it sells.")
        }
        MarketActionType.BUY -> {
            val listing = dataStore.social.marketListings.findById(packet.listingId)
            if (listing == null || MarketRules.isExpired(listing, simulation.effectiveWorldTick())) {
                sendSystemMessage(session, "That listing is gone.")
            } else {
                when (val result = MarketRules.buy(listing, charId, player.inventory, simulation.items[listing.item.itemId], currency)) {
                    is MarketRules.Purchase.Refused -> sendSystemMessage(session, result.reason)
                    is MarketRules.Purchase.Bought -> {
                        dataStore.social.marketListings.deleteById(listing.id)
                        val updated = player.copy(inventory = result.bag)
                        setPlayerState(updated)
                        session.send(characterSync(updated))
                        val itemName = simulation.items[listing.item.itemId]?.name ?: "item"
                        sendSystemMessage(session, "You bought $itemName x${listing.item.amount} for ${listing.priceCurrencyAmount}.")
                        val payout = MarketRules.proceeds(listing.priceCurrencyAmount)
                        postMarketMail(
                            listing.sellerCharacterId,
                            "Your $itemName sold for ${listing.priceCurrencyAmount}",
                            "${player.name} bought it. The market kept ${MarketRules.tax(listing.priceCurrencyAmount)}.",
                            ItemStack(currency!!.id, payout)
                        )
                    }
                }
            }
        }
        MarketActionType.CANCEL -> {
            val listing = dataStore.social.marketListings.findById(packet.listingId)?.takeIf { it.sellerCharacterId == charId }
            val def = listing?.let { simulation.items[it.item.itemId] }
            if (listing == null || def == null) {
                sendSystemMessage(session, "That listing is gone.")
            } else if (player.inventory.roomFor(def) < listing.item.amount) {
                sendSystemMessage(session, "Your bag is too full to take ${def.name} x${listing.item.amount} back.")
            } else {
                val bag = player.inventory.addStack(def, listing.item).updatedInventory
                dataStore.social.marketListings.deleteById(listing.id)
                val updated = player.copy(inventory = bag)
                setPlayerState(updated)
                session.send(characterSync(updated))
                sendSystemMessage(session, "You took ${def.name} x${listing.item.amount} off the market.")
            }
        }
    }
    sendMarket(charId)
}

// --- Game wiki ---

/**
 * The game wiki's files, built from the content now in memory (so live edits and reloads show up) and kept for
 * [WIKI_CACHE_MS] so a busy page does not rebuild it per request. See [com.morgana.server.tools.wiki.GameWiki].
 */
internal fun MorganaWorldCoordinator.gameWikiPagesImpl(): Map<String, ByteArray> {
    val now = System.currentTimeMillis()
    if (wikiCache.isEmpty() || now - wikiBuiltAtMs > WIKI_CACHE_MS) {
        wikiCache = com.morgana.server.tools.wiki.GameWiki(simulation.game, simulation.toContentCatalog()).pages()
        wikiBuiltAtMs = now
    }
    return wikiCache
}

// --- Exploration (fog of war and the world map) ---


internal fun MorganaWorldCoordinator.exploredInfo(map: com.morgana.domain.map.MapDefinition, explored: ExploredMap) = ExploredMapInfo(
    map.id, map.name, map.width, map.height,
    map.neighbors.northMapId, map.neighbors.southMapId, map.neighbors.eastMapId, map.neighbors.westMapId, explored
)

/** On login: loads the character's exploration and sends every explored map that still exists. */
internal fun MorganaWorldCoordinator.announceExplorationOnLogin(session: ClientSession, character: CharacterState) {
    if (!simulation.modules.isEnabled(OptionalModule.EXPLORATION)) return
    val doc = dataStore.social.exploration.findById(character.id) ?: ExplorationDocument(character.id)
    exploration[character.id] = doc
    session.send(ServerPacket.Exploration(doc.maps.mapNotNull { (mapId, explored) -> simulation.maps[mapId]?.let { exploredInfo(it, explored) } }))
}

/** Answers [ClientPacket.RequestWorldMap]: a picture and the spawn points of each map the character has explored, plus the overworld grid overview. */
internal fun MorganaWorldCoordinator.sendWorldMapDetail(session: ClientSession) {
    val charId = session.characterId ?: return
    if (!simulation.modules.isEnabled(OptionalModule.EXPLORATION)) {
        session.send(ServerPacket.WorldMapDetail(emptyList(), emptyList()))
        return
    }
    val doc = exploration[charId] ?: dataStore.social.exploration.findById(charId) ?: ExplorationDocument(charId)
    val entries = doc.maps.keys.sorted().mapNotNull { mapId ->
        val map = simulation.maps[mapId] ?: return@mapNotNull null
        val thumb = com.morgana.domain.explore.WorldMapTerrain.thumbnail(map)
        com.morgana.protocol.WorldMapDetailEntry(
            mapId, thumb.scale, thumb.cols, thumb.rows, thumb.cells,
            map.npcSpawns.map { com.morgana.protocol.WorldMapSpawn(it.npcId, it.spawnX, it.spawnY) }
        )
    }
    val overworld = simulation.maps.values.filter { m ->
        simulation.layout.isPlaced(m.id) && (m.worldX ?: -1) in 0 until 1000 && (m.worldY ?: -1) in 0 until 1000
    }
    val overview = if (overworld.isEmpty()) {
        emptyList()
    } else {
        val minX = overworld.minOf { it.worldX ?: 0 }
        val minY = overworld.minOf { it.worldY ?: 0 }
        val overworldIds = overworld.map { it.id }.toSet()
        val npcsById = simulation.npcs
        val hubByMapId = simulation.game.definition.townGate?.towns.orEmpty().associateBy { it.mapId }
        overworld.sortedBy { it.id }.map { map ->
            val enemyLevels = map.npcSpawns.mapNotNull { slot ->
                val def = npcsById[slot.npcId] ?: return@mapNotNull null
                val isEnemy = (def.behavior == com.morgana.domain.content.NpcBehavior.PASSIVE ||
                    def.behavior == com.morgana.domain.content.NpcBehavior.ATTACK_ON_SIGHT) && def.xpReward > 0L
                if (isEnemy) def.level else null
            }
            val dungeons = map.cells.mapNotNull { cell ->
                val warp = cell.find<com.morgana.domain.map.TileAttribute.Warp>() ?: return@mapNotNull null
                if (warp.targetMapId in overworldIds) return@mapNotNull null
                simulation.maps[warp.targetMapId]?.name
            }.distinct()
            com.morgana.protocol.WorldMapOverviewEntry(
                mapId = map.id,
                name = map.name,
                gridX = ((map.worldX ?: 0) - minX) / map.width.coerceAtLeast(1),
                gridY = ((map.worldY ?: 0) - minY) / map.height.coerceAtLeast(1),
                minLevel = enemyLevels.minOrNull() ?: 0,
                maxLevel = enemyLevels.maxOrNull() ?: 0,
                hubName = hubByMapId[map.id]?.name,
                dungeons = dungeons
            )
        }
    }
    session.send(ServerPacket.WorldMapDetail(entries, overview))
}

/** Reveals the ground around every online character; saves and sends only the maps that changed. */
internal fun MorganaWorldCoordinator.updateExploration() {
    if (!simulation.modules.isEnabled(OptionalModule.EXPLORATION)) return
    for (player in simulation.players.values) {
        val session = sessionByCharacterId[player.id] ?: continue
        val mapId = player.position.mapId
        if (MapInstances.isInstanceId(mapId)) continue
        val map = simulation.maps[mapId] ?: continue
        var doc = exploration[player.id] ?: continue
        // What the player sees: their own map and, in a seamless world, the maps around it (their position in each one's coordinates).
        val seen = ArrayList<Triple<com.morgana.domain.map.MapDefinition, Int, Int>>()
        seen += Triple(map, player.position.tileX, player.position.tileY)
        val radius = simulation.game.definition.exploration?.takeIf { it.lineOfSightFog }?.visionRadiusTiles ?: Exploration.VISION_RADIUS
        if (simulation.layout.isPlaced(mapId)) {
            for ((other, offset) in simulation.layout.around(mapId, radius)) seen += Triple(other, player.position.tileX - offset.x, player.position.tileY - offset.y)
        }
        for ((m, tx, ty) in seen) {
            val revealed = Exploration.reveal(doc.maps[m.id], m.width, m.height, tx, ty, radius = radius) ?: continue
            doc = doc.copy(maps = doc.maps + (m.id to revealed))
            exploration[player.id] = doc
            persistenceWriter.enqueueExploration(doc)
            session.send(ServerPacket.ExplorationUpdate(exploredInfo(m, revealed)))
        }
        // Towns and other revealAreas show up whole the moment the character steps into them, so their shops and services
        // appear on the minimap, the world map and the Services list without walking every street.
        for (area in simulation.game.definition.exploration?.revealAreas.orEmpty()) {
            if (!area.contains(mapId, player.position.tileX, player.position.tileY)) continue
            val revealed = Exploration.revealRect(doc.maps[map.id], map.width, map.height, area.x, area.y, area.width, area.height) ?: continue
            doc = doc.copy(maps = doc.maps + (map.id to revealed))
            exploration[player.id] = doc
            persistenceWriter.enqueueExploration(doc)
            session.send(ServerPacket.ExplorationUpdate(exploredInfo(map, revealed)))
            sendSystemMessage(session, "You arrive at ${area.name}. It is added to your map; open Menu > Services to find its shops and trainers.")
        }
    }
}

internal fun MorganaWorldCoordinator.sendInbox(characterId: String) {
    sessionByCharacterId[characterId]?.send(ServerPacket.MailInbox(dataStore.social.mailFor(characterId)))
}

/** On login: sends the mailbox when it holds anything and says how many letters are unread. */
internal fun MorganaWorldCoordinator.announceMailOnLogin(session: ClientSession, characterId: String) {
    if (!simulation.modules.isEnabled(OptionalModule.MAIL)) return
    val box = dataStore.social.mailFor(characterId)
    if (box.isEmpty()) return
    session.send(ServerPacket.MailInbox(box))
    val unread = box.count { !it.read }
    if (unread > 0) sendSystemMessage(session, "You have $unread unread letter${if (unread == 1) "" else "s"}.")
}

internal fun MorganaWorldCoordinator.handleSendMail(charId: String, packet: ClientPacket.SendMail) {
    recorder?.markGap("mail")
    val session = sessionByCharacterId[charId] ?: return
    val sender = simulation.players[charId] ?: return
    val recipientName = packet.recipientName.trim()
    MailRules.textProblem(packet.subject.trim(), packet.body)?.let { sendSystemMessage(session, it); return }
    val recipient = simulation.players.values.firstOrNull { it.name.equals(recipientName, ignoreCase = true) }
        ?: dataStore.characters.findByName(recipientName)
    if (recipient == null) { sendSystemMessage(session, "No character named \"$recipientName\" exists."); return }
    if (recipient.id == charId) { sendSystemMessage(session, "You cannot mail yourself."); return }
    if (simulation.modules.isEnabled(OptionalModule.IGNORE) && sender.accessLevel.rank == 0 && IgnoreRules.contains(recipient.ignoredNames, sender.name)) {
        sendSystemMessage(session, "${recipient.name} is not accepting letters from you.")
        return
    }
    if (!MailRules.hasRoom(dataStore.social.mailFor(recipient.id), simulation.game.definition.gameplayTuning.maxMailboxSize)) {
        sendSystemMessage(session, "${recipient.name}'s mailbox is full.")
        return
    }
    var attached: ItemStack? = null
    var senderAfter = sender
    if (packet.inventorySlotIndex >= 0) {
        val stack = sender.inventory.getSlot(packet.inventorySlotIndex)
        if (stack == null) { sendSystemMessage(session, "There is nothing in that slot."); return }
        MailRules.attachmentProblem(simulation.items[stack.itemId])?.let { sendSystemMessage(session, it); return }
        val (bag, taken) = MailRules.takeAttachment(sender.inventory, packet.inventorySlotIndex, packet.amount)
            ?: run { sendSystemMessage(session, "You do not have that many."); return }
        attached = taken
        senderAfter = sender.copy(inventory = bag)
    }
    val message = MailMessageDocument(
        id = "mail-${UUID.randomUUID().toString().take(10)}",
        senderName = sender.name,
        recipientCharacterId = recipient.id,
        subject = packet.subject.trim(),
        body = packet.body,
        attachedItem = attached,
        sentAtTick = simulation.effectiveWorldTick()
    )
    dataStore.social.mail.save(message.id, message)
    if (attached != null) {
        setPlayerState(senderAfter)
        session.send(characterSync(senderAfter))
    }
    sendSystemMessage(session, "Letter sent to ${recipient.name}.")
    sessionByCharacterId[recipient.id]?.let { target ->
        sendSystemMessage(target, "New letter from ${sender.name}: ${message.subject}")
        sendInbox(recipient.id)
    }
}

internal fun MorganaWorldCoordinator.handleMailAction(charId: String, packet: ClientPacket.MailAction) {
    recorder?.markGap("mail")
    val session = sessionByCharacterId[charId] ?: return
    if (packet.action == MailActionType.REFRESH) { sendInbox(charId); return }
    val message = dataStore.social.mail.findById(packet.mailId)?.takeIf { it.recipientCharacterId == charId } ?: run {
        sendSystemMessage(session, "That letter is gone.")
        sendInbox(charId)
        return
    }
    when (packet.action) {
        MailActionType.READ -> if (!message.read) dataStore.social.mail.save(message.id, message.copy(read = true))
        MailActionType.DELETE -> {
            if (!MailRules.canDelete(message)) sendSystemMessage(session, "Take the attachment before deleting this letter.")
            else dataStore.social.mail.deleteById(message.id)
        }
        MailActionType.CLAIM -> {
            val player = simulation.players[charId] ?: return
            val itemDef = message.attachedItem?.let { simulation.items[it.itemId] }
            when (val result = MailRules.claim(message, player.inventory, itemDef)) {
                is MailRules.Claim.Refused -> sendSystemMessage(session, result.reason)
                is MailRules.Claim.Taken -> {
                    val updated = player.copy(inventory = result.bag)
                    setPlayerState(updated)
                    dataStore.social.mail.save(message.id, result.message)
                    session.send(characterSync(updated))
                    sendSystemMessage(session, "You took ${itemDef?.name ?: "the item"} from the letter.")
                }
            }
        }
        MailActionType.REFRESH -> {}
    }
    sendInbox(charId)
}

internal fun MorganaWorldCoordinator.handleTradeAction(charId: String, packet: ClientPacket.TradeAction) {
    when (packet.action) {
        TradeActionType.REQUEST -> {
            val target = simulation.players.values.firstOrNull {
                it.name.equals(packet.targetPlayerName, ignoreCase = true)
            } ?: return
            dispatchEvents(runInput(SimInput.InitiateTrade(charId, target.id)))
        }
        TradeActionType.ADD_ITEM -> {
            dispatchEvents(runInput(SimInput.AddTradeOfferItem(charId, packet.inventorySlotIndex, packet.amount)))
        }
        TradeActionType.LOCK -> {
            dispatchEvents(runInput(SimInput.ConfirmTrade(charId, false)))
        }
        TradeActionType.CONFIRM -> {
            dispatchEvents(runInput(SimInput.ConfirmTrade(charId, true)))
        }
        TradeActionType.CANCEL -> {
            val session = simulation.tradeSessions.values.firstOrNull {
                it.initiatorId == charId || it.partnerId == charId
            } ?: return
            simulation.tradeSessions.remove(session.sessionId)
            dispatchEvents(
                listOf(WorldSimulationEvent.TradeUpdated(listOf(session.initiatorId, session.partnerId), null))
            )
        }
    }
}

/**
 * Indexes of events whose public `PlayerUpdated` broadcast is dropped because a later event of the same batch tells the
 * same map about the same player again (one step of walking produces both a move and a character update, and each used
 * to send the whole snapshot to everyone on the map). The last one carries the final state.
 */
