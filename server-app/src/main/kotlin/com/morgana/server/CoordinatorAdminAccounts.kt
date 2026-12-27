package com.morgana.server

import com.morgana.domain.access.AccessLevel
import com.morgana.domain.entity.AccountDocument
import com.morgana.server.admin.AdminPlayer
import com.morgana.server.admin.AdminResult
import com.morgana.server.moderation.ModerationService
import com.morgana.server.moderation.SanctionKind
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.sim.SystemTags
import com.morgana.domain.validation.ContentCollection
import com.morgana.persistence.AccountRepository
import com.morgana.persistence.ServerConfig
import com.morgana.protocol.Base64Codec
import com.morgana.protocol.ChatChannel
import com.morgana.protocol.ProtocolCapabilities
import com.morgana.protocol.ServerPacket
import com.morgana.protocol.realms.AssetKind
import com.morgana.server.admin.AdminAssetEntry
import com.morgana.server.admin.AdminAssetListResponse
import com.morgana.server.admin.AdminBinaryResponse
import com.morgana.server.admin.AdminModuleDescriptor
import com.morgana.server.admin.AdminModulesResponse
import com.morgana.server.assets.GameAssets
import java.util.UUID

internal fun MorganaWorldCoordinator.adminPlayersImpl(): List<AdminPlayer> = simulation.players.values.filter { sessionByCharacterId.containsKey(it.id) }
    .sortedBy { it.name.lowercase() }
    .map { AdminPlayer(it.id, it.name, it.accountId, it.level, it.position.mapId, it.position.tileX, it.position.tileY, it.accessLevel.title) }

internal fun MorganaWorldCoordinator.adminKickImpl(name: String, reason: String, actor: String): AdminResult {
    val target = findModTarget(name) ?: return AdminResult(false, "No player named $name.")
    val online = target.onlineCharId ?: return AdminResult(false, "${target.name} is not online.")
    val why = reason.ifBlank { "no reason given" }
    moderation.audit(actor, "kick", target.name, why)
    disconnectWithReason(online, "You were kicked: $why")
    return AdminResult(true, "Kicked ${target.name}.")
}

internal fun MorganaWorldCoordinator.adminSanctionImpl(kind: SanctionKind, name: String, durationMillis: Long, reason: String, actor: String): AdminResult {
    val target = findModTarget(name) ?: return AdminResult(false, "No player named $name.")
    val s = moderation.sanction(kind, target.accountId, target.name, reason.ifBlank { "no reason given" }, actor, durationMillis)
    val length = ModerationService.describeDuration(s.untilMillis, System.currentTimeMillis())
    val online = target.onlineCharId
    if (kind == SanctionKind.BAN) {
        online?.let { disconnectWithReason(it, "You were banned ($length): ${s.reason}") }
        return AdminResult(true, "Banned ${target.name} ($length).")
    }
    online?.let { id -> sessionByCharacterId[id]?.let { sendSystemMessage(it, "You have been muted ($length): ${s.reason}") } }
    return AdminResult(true, "Muted ${target.name} ($length).")
}

internal fun MorganaWorldCoordinator.adminLiftImpl(kind: SanctionKind, name: String, actor: String): AdminResult {
    val target = findModTarget(name) ?: return AdminResult(false, "No player named $name.")
    if (!moderation.lift(kind, target.accountId, target.name, actor)) {
        return AdminResult(false, "${target.name} is not ${if (kind == SanctionKind.BAN) "banned" else "muted"}.")
    }
    if (kind == SanctionKind.MUTE) target.onlineCharId?.let { id -> sessionByCharacterId[id]?.let { sendSystemMessage(it, "You can chat again.") } }
    return AdminResult(true, "${if (kind == SanctionKind.BAN) "Lifted the ban on" else "Unmuted"} ${target.name}.")
}

internal fun MorganaWorldCoordinator.adminBroadcastImpl(message: String, actor: String): AdminResult {
    moderation.audit(actor, "broadcast", "", message.take(200))
    broadcastToAll(ServerPacket.ChatBroadcast(channel = ChatChannel.BROADCAST, senderEntityId = "", senderName = "Server", message = message))
    return AdminResult(true, "Sent to ${sessionByCharacterId.size} online player(s).")
}

internal fun MorganaWorldCoordinator.adminReloadImpl(actor: String): AdminResult {
    val result = reloadContent()
    if (!result.applied) recordAdminError("content-reload", result.summary)
    moderation.audit(actor, "reload", "", result.summary.take(200))
    return AdminResult(result.applied, result.summary)
}

// ---- Admin API: accounts, characters, tickets, live player changes and content (see AdminApi) ----

internal fun MorganaWorldCoordinator.accountByName(name: String): AccountDocument? = dataStore.accounts.findByUsername(name.trim())

internal fun MorganaWorldCoordinator.adminAccountsImpl(): List<com.morgana.server.admin.AdminAccount> = dataStore.accounts.findAll().sortedBy { it.username.lowercase() }
    .map { com.morgana.server.admin.AdminAccount(it.id, it.username, it.accessLevel.name, it.characterIds.size, it.banned) }

/**
 * Creates an account without anyone typing a password. With a blank [password] a random one nobody knows is set, so the account
 * can only be entered with a dev ticket (or a password an operator sets later). An account named in the owner list starts as Owner.
 */
internal fun MorganaWorldCoordinator.adminCreateAccountImpl(username: String, password: String, actor: String): AdminResult {
    val name = username.trim()
    if (name.length !in 2..20) return AdminResult(false, "Username must be 2-20 characters.")
    if (accountByName(name) != null) return AdminResult(false, "An account named $name already exists.")
    val secret = password.ifBlank { com.morgana.server.admin.AdminToken.generate() }
    val access = if (ownerPolicy.isConfiguredOwner(name)) AccessLevel.OWNER else AccessLevel.PLAYER
    dataStore.accounts.save(
        AccountDocument(
            id = "acc-${UUID.randomUUID().toString().take(8)}",
            username = name,
            passwordHash = AccountRepository.hashPassword(secret),
            accessLevel = access
        )
    )
    moderation.audit(actor, "create_account", name, access.name)
    val how = if (password.isBlank()) " with no usable password: enter it with a dev ticket" else ""
    return AdminResult(true, "Created account $name ($access)$how.")
}

/** Sets an account's access level. Owner is never granted here (that is the owner list's job) and an Owner is never changed. */
internal fun MorganaWorldCoordinator.adminSetAccessImpl(username: String, access: String, actor: String): AdminResult {
    val account = accountByName(username) ?: return AdminResult(false, "No account named $username.")
    val level = AccessLevel.values().firstOrNull { it.name.equals(access, ignoreCase = true) }
        ?: return AdminResult(false, "access must be one of: ${AccessLevel.values().filter { it != AccessLevel.OWNER }.joinToString { it.name }}.")
    if (level == AccessLevel.OWNER) return AdminResult(false, "Owner is granted only through the owner list (owners.txt or MORGANA_OWNERS).")
    if (account.accessLevel == AccessLevel.OWNER) return AdminResult(false, "${account.username} is an Owner; edit the owner list instead.")
    if (account.characterIds.any { sessionByCharacterId.containsKey(it) }) return AdminResult(false, "${account.username} is online; kick them first so the change applies cleanly.")
    dataStore.inTransaction {
        dataStore.accounts.save(account.copy(accessLevel = level))
        account.characterIds.mapNotNull { dataStore.characters.findById(it) }.forEach { dataStore.characters.save(it.copy(accessLevel = level)) }
    }
    moderation.audit(actor, "set_access", account.username, level.name)
    return AdminResult(true, "${account.username} is now ${level.name}.")
}

internal fun MorganaWorldCoordinator.adminCharactersImpl(account: String?): List<com.morgana.server.admin.AdminCharacter> {
    val owner = account?.let { accountByName(it) ?: dataStore.accounts.findById(it) ?: return emptyList() }
    val chars = if (owner == null) dataStore.characters.findAll() else owner.characterIds.mapNotNull { dataStore.characters.findById(it) }
    return chars.sortedBy { it.name.lowercase() }.map {
        val live = simulation.players[it.id] ?: it
        com.morgana.server.admin.AdminCharacter(
            it.id, it.name, it.accountId, it.classId, live.level, live.position.mapId, live.position.tileX, live.position.tileY,
            online = sessionByCharacterId.containsKey(it.id)
        )
    }
}

/** Makes a character on an existing account, by the same rules as the character screen (name, class, character limit). */
internal fun MorganaWorldCoordinator.adminCreateCharacterImpl(account: String, name: String, classId: Int, spriteId: Int, actor: String): AdminResult {
    val acc = accountByName(account) ?: return AdminResult(false, "No account named $account.")
    val clean = com.morgana.protocol.CharacterNames.clean(name)
    val classDef = simulation.classes[if (classId > 0) classId else simulation.classes.keys.minOrNull() ?: 0]
    val problem = com.morgana.protocol.CharacterNames.problem(clean) ?: when {
        acc.characterIds.size >= sessionConfig.maxCharacters -> "${acc.username} already has the most characters this realm allows (${sessionConfig.maxCharacters})."
        dataStore.characters.findByName(clean) != null || dataStore.accounts.findByUsername(clean)?.let { it.id != acc.id } == true -> "That name is taken."
        classDef == null -> "No such class. Known classes: ${simulation.classes.keys.sorted().joinToString()}."
        else -> null
    }
    if (problem != null || classDef == null) return AdminResult(false, problem ?: "No such class.")
    val newId = "char-${UUID.randomUUID().toString().take(8)}"
    val character = buildNewCharacter(newId, acc.id, clean, classDef, spriteId, acc.accessLevel)
    dataStore.inTransaction {
        dataStore.characters.save(character)
        dataStore.accounts.save(acc.copy(characterIds = acc.characterIds + newId))
    }
    moderation.audit(actor, "create_character", acc.username, "$clean (class ${classDef.id})")
    return AdminResult(true, "Created $clean (class ${classDef.id}) on ${acc.username}.")
}

/** Permanently deletes a non-Owner account, disconnecting any online characters and removing its stored characters. */
internal fun MorganaWorldCoordinator.adminDeleteAccountImpl(username: String, actor: String): AdminResult {
    val account = accountByName(username) ?: return AdminResult(false, "No account named $username.")
    if (account.accessLevel == AccessLevel.OWNER) {
        return AdminResult(false, "${account.username} is an Owner; remove from the owner list first.")
    }
    for (cid in account.characterIds) {
        sessionByCharacterId[cid]?.let { sess ->
            onSessionDisconnected(sess)
            sess.close("Account deleted by operator.")
        }
        exploration.remove(cid)
        persistenceWriter.invalidateCharacter(cid)
    }
    dataStore.inTransaction {
        for (cid in account.characterIds) {
            dataStore.characters.delete(cid)
            dataStore.social.exploration.deleteById(cid)
        }
        dataStore.accounts.delete(account.id)
    }
    moderation.audit(actor, "delete_account", account.username, "${account.characterIds.size} char(s)")
    return AdminResult(true, "Deleted account ${account.username} and ${account.characterIds.size} character(s).")
}

/** Sets a new password for an existing account. */
internal fun MorganaWorldCoordinator.adminResetPasswordImpl(username: String, newPassword: String, actor: String): AdminResult {
    val account = accountByName(username) ?: return AdminResult(false, "No account named $username.")
    if (newPassword.length < 4) return AdminResult(false, "Password must be at least 4 characters.")
    dataStore.accounts.save(account.copy(passwordHash = AccountRepository.hashPassword(newPassword)))
    moderation.audit(actor, "reset_password", account.username, "")
    return AdminResult(true, "Reset password for ${account.username}.")
}

/** Permanently deletes a character by name, disconnecting them if online and unlinking from their account. */
internal fun MorganaWorldCoordinator.adminDeleteCharacterImpl(name: String, actor: String): AdminResult {
    val stored = dataStore.characters.findByName(name.trim()) ?: return AdminResult(false, "No character named $name.")
    sessionByCharacterId[stored.id]?.let { sess ->
        onSessionDisconnected(sess)
        sess.close("Character deleted by operator.")
    }
    exploration.remove(stored.id)
    persistenceWriter.invalidateCharacter(stored.id)
    dataStore.inTransaction {
        dataStore.characters.delete(stored.id)
        dataStore.social.exploration.deleteById(stored.id)
        dataStore.accounts.findById(stored.accountId)?.let { acc ->
            dataStore.accounts.save(acc.copy(characterIds = acc.characterIds - stored.id))
        }
    }
    moderation.audit(actor, "delete_character", stored.name, stored.id)
    return AdminResult(true, "Deleted character ${stored.name}.")
}

/** A one-time login ticket for an existing account, or null when dev login is off or the account does not exist. */
internal fun MorganaWorldCoordinator.adminMintTicketImpl(username: String, ttlSeconds: Long, actor: String): com.morgana.server.admin.AdminTicket? {
    val tickets = devTickets ?: return null
    val account = accountByName(username) ?: return null
    val ticket = tickets.mint(account.username, ttlSeconds)
    moderation.audit(actor, "mint_ticket", account.username, "${ttlSeconds}s")
    return com.morgana.server.admin.AdminTicket(ticket, account.username, ttlSeconds)
}

internal fun MorganaWorldCoordinator.onlinePlayerByName(name: String) = simulation.players.values
    .firstOrNull { it.name.equals(name.trim(), ignoreCase = true) && sessionByCharacterId.containsKey(it.id) }

internal fun MorganaWorldCoordinator.adminWarpImpl(name: String, mapId: Int, x: Int, y: Int, actor: String): AdminResult {
    val player = onlinePlayerByName(name) ?: return AdminResult(false, "$name is not online.")
    val map = simulation.maps[mapId] ?: return AdminResult(false, "No map $mapId.")
    if (x !in 0 until map.width || y !in 0 until map.height) return AdminResult(false, "($x, $y) is outside map $mapId (${map.width} x ${map.height}).")
    recorder?.markGap("admin warp")
    dispatchEvents(simulation.applyScriptEffect(com.morgana.domain.script.ScriptEffect.WarpPlayer(player.id, mapId, x, y)))
    moderation.audit(actor, "warp", player.name, "map $mapId ($x, $y)")
    return AdminResult(true, "Warped ${player.name} to map $mapId ($x, $y).")
}

internal fun MorganaWorldCoordinator.adminGiveImpl(name: String, itemId: Int, amount: Int, actor: String): AdminResult {
    val player = onlinePlayerByName(name) ?: return AdminResult(false, "$name is not online.")
    val item = simulation.items[itemId] ?: return AdminResult(false, "No item $itemId.")
    recorder?.markGap("admin give")
    dispatchEvents(simulation.applyScriptEffect(com.morgana.domain.script.ScriptEffect.GiveItem(player.id, itemId, amount)))
    moderation.audit(actor, "give", player.name, "$amount x item $itemId")
    return AdminResult(true, "Gave ${player.name} $amount x ${item.name}.")
}

internal fun MorganaWorldCoordinator.collectionNamed(name: String?): ContentCollection? = ContentCollection.values().firstOrNull { it.directoryName == name }

internal fun MorganaWorldCoordinator.contentFile(collection: ContentCollection, id: Int): java.nio.file.Path {
    val root = dataStore.contentDir.toAbsolutePath().normalize()
    val file = root.resolve(collection.directoryName).resolve(collection.fileStem(id) + ".json").normalize()
    check(file.startsWith(root)) { "path escapes the content folder" }
    return file
}

internal fun MorganaWorldCoordinator.adminContentListImpl(collection: String?): List<com.morgana.server.admin.AdminContentEntry> {
    val wanted = if (collection == null) ContentCollection.values().toList() else listOfNotNull(collectionNamed(collection))
    val out = mutableListOf<com.morgana.server.admin.AdminContentEntry>()
    for (col in wanted) {
        val dir = dataStore.contentDir.resolve(col.directoryName)
        if (!java.nio.file.Files.isDirectory(dir)) continue
        java.nio.file.Files.list(dir).use { files ->
            files.map { it.fileName.toString() }
                .filter { it.startsWith(col.filePrefix + "_") && it.endsWith(".json") }
                .forEach { f -> f.removePrefix(col.filePrefix + "_").removeSuffix(".json").toIntOrNull()?.let { out += com.morgana.server.admin.AdminContentEntry(col.directoryName, it, "${col.directoryName}/$f") } }
        }
    }
    return out.sortedWith(compareBy({ it.collection }, { it.id }))
}

internal fun MorganaWorldCoordinator.adminContentGetImpl(collection: String, id: Int): String? {
    val col = collectionNamed(collection) ?: return null
    val file = contentFile(col, id)
    return if (java.nio.file.Files.isRegularFile(file)) java.nio.file.Files.readString(file) else null
}

/**
 * Writes one content document through the same pipeline as a hand edit or the F1 editor: the file is saved, the whole set is
 * validated and hot-swapped, and if that refuses the document the previous file is put back (or the new one removed) and the
 * world is reloaded from it again, so a bad edit never stays on disk.
 */
internal fun MorganaWorldCoordinator.adminContentPutImpl(collection: String, id: Int, json: String, actor: String): AdminResult {
    val col = collectionNamed(collection) ?: return AdminResult(false, "Unknown collection '$collection'. Known: ${ContentCollection.values().joinToString { it.directoryName }}.")
    val parsed = try { kotlinx.serialization.json.Json.parseToJsonElement(json) } catch (e: Exception) { return AdminResult(false, "Not valid JSON: ${e.message?.take(120)}") }
    val obj = parsed as? kotlinx.serialization.json.JsonObject ?: return AdminResult(false, "A document must be a JSON object.")
    val declaredId = (obj["id"] as? kotlinx.serialization.json.JsonPrimitive)?.content?.toIntOrNull()
    if (declaredId != null && declaredId != id) return AdminResult(false, "The document's id ($declaredId) does not match the address ($id).")
    val file = contentFile(col, id)
    val previous = if (java.nio.file.Files.isRegularFile(file)) java.nio.file.Files.readAllBytes(file) else null
    java.nio.file.Files.createDirectories(file.parent)
    java.nio.file.Files.writeString(file, json)
    val result = reloadContent()
    val errors = result.report.forDocument(col, id).errors
    if (!result.applied || errors.isNotEmpty()) {
        if (previous != null) java.nio.file.Files.write(file, previous) else java.nio.file.Files.deleteIfExists(file)
        reloadContent()
        val why = errors.take(5).joinToString("; ") { "${it.pointer} [${it.code}] ${it.message}" }.ifBlank { result.summary }
        moderation.audit(actor, "content_put_rejected", "${col.directoryName}/$id", why.take(200))
        return AdminResult(false, "Rejected, nothing changed: $why")
    }
    moderation.audit(actor, "content_put", "${col.directoryName}/$id", result.summary.take(200))
    return AdminResult(true, "Saved ${col.directoryName}/${col.fileStem(id)}.json. ${result.summary}")
}

/**
 * Deletes one content document and reloads the world to check for dangling references.
 * If removing the file causes validation errors or fails to apply, the file is restored and reloaded.
 */
internal fun MorganaWorldCoordinator.adminContentDeleteImpl(collection: String, id: Int, actor: String): AdminResult {
    val col = collectionNamed(collection) ?: return AdminResult(false, "Unknown collection '$collection'. Known: ${ContentCollection.values().joinToString { it.directoryName }}.")
    val file = contentFile(col, id)
    if (!java.nio.file.Files.isRegularFile(file)) return AdminResult(false, "No such document ${col.directoryName}/$id.")
    val previous = java.nio.file.Files.readAllBytes(file)
    java.nio.file.Files.delete(file)
    val result = reloadContent()
    if (!result.applied || result.report.errors.isNotEmpty()) {
        java.nio.file.Files.write(file, previous)
        reloadContent()
        val why = result.report.errors.take(5).joinToString("; ") { "${it.pointer} [${it.code}] ${it.message}" }.ifBlank { result.summary }
        moderation.audit(actor, "content_delete_rejected", "${col.directoryName}/$id", why.take(200))
        return AdminResult(false, "Cannot delete (referenced or invalid after removal): $why")
    }
    moderation.audit(actor, "content_delete", "${col.directoryName}/$id", result.summary.take(200))
    return AdminResult(true, "Deleted ${col.directoryName}/${col.fileStem(id)}.json. ${result.summary}")
}

internal fun MorganaWorldCoordinator.adminModulesGetImpl(): AdminModulesResponse {
    val list = OptionalModule.entries.map { m ->
        AdminModuleDescriptor(
            id = m.configKey,
            displayName = m.displayName,
            description = m.description,
            enabled = simulation.modules.isEnabled(m),
            builtIn = true,
            tags = m.tags.toList(),
            requires = m.requires.toList()
        )
    }
    return AdminModulesResponse(modules = list, genreTitles = SystemTags.TITLES)
}

internal fun MorganaWorldCoordinator.adminModulesPutImpl(disabled: List<String>, actor: String): AdminResult {
    val unknown = disabled.filter { OptionalModule.fromConfigKey(it) == null }
    if (unknown.isNotEmpty()) {
        return AdminResult(false, "Unknown module(s): ${unknown.joinToString()}.")
    }
    val disabledSet = disabled.toSet()
    val current = ServerConfig.load(dataStore.rootDir)
    val builtIn = OptionalModule.entries.associate { it.configKey to (it.configKey !in disabledSet) }
    val updated = current.copy(modules = current.modules.filterKeys { OptionalModule.fromConfigKey(it) == null } + builtIn)
    ServerConfig.save(dataStore.rootDir, updated)
    simulation.modules = updated.moduleFlags()
    recorder?.markGap("optional systems changed")
    val summary = if (disabledSet.isEmpty()) "all on." else "off: ${disabledSet.sorted().joinToString()}."
    moderation.audit(actor, "modules_set", "server.json", summary.take(200))
    return AdminResult(true, "Systems saved to ${ServerConfig.FILE_NAME}: $summary")
}

internal fun MorganaWorldCoordinator.adminAssetsListImpl(): AdminAssetListResponse {
    val entries = gameAssets.manifest.assets.values
        .sortedBy { it.path }
        .map { AdminAssetEntry(it.path, it.kind.name, it.sizeBytes, it.sha256) }
    return AdminAssetListResponse(assets = entries, errors = gameAssets.errors)
}

internal fun MorganaWorldCoordinator.adminAssetFileImpl(path: String): AdminBinaryResponse? {
    val file = gameAssets.fileFor(path) ?: return null
    if (!java.nio.file.Files.isRegularFile(file)) return null
    val lower = path.lowercase()
    val contentType = when {
        lower.endsWith(".png") -> "image/png"
        lower.endsWith(".ogg") -> "audio/ogg"
        lower.endsWith(".wav") -> "audio/wav"
        lower.endsWith(".json") -> "application/json; charset=utf-8"
        else -> "application/octet-stream"
    }
    return AdminBinaryResponse(contentType, java.nio.file.Files.readAllBytes(file))
}

internal fun MorganaWorldCoordinator.adminAssetUploadPngImpl(kind: String, assetId: Int, pngBase64: String, actor: String): AdminResult {
    if (assetId <= 0) return AdminResult(false, "assetId must be positive.")
    val assetKind = when (kind.uppercase()) {
        "TILESET", "TILESETS" -> AssetKind.TILESET
        "SPRITE", "SPRITES" -> AssetKind.SPRITE
        "ICON", "ICONS" -> AssetKind.ICON
        "PAPERDOLL", "PAPERDOLLS" -> AssetKind.PAPERDOLL
        "PROJECTILE", "PROJECTILES" -> AssetKind.PROJECTILE
        "ANIMATION", "ANIMATIONS" -> AssetKind.ANIMATION
        else -> return AdminResult(false, "Unsupported asset kind '$kind'.")
    }
    val bytes = Base64Codec.decodeOrNull(pngBase64)
        ?: return AdminResult(false, "Art import rejected: invalid PNG payload encoding.")
    return when (val outcome = GameAssets.importPng(
        gameDir = dataStore.gameDir,
        gameId = simulation.game.definition.id,
        kind = assetKind,
        assetId = assetId.toString(),
        bytes = bytes,
        sprites = simulation.game.definition.sprites,
        tileArtSize = simulation.game.definition.tileArtSize
    )) {
        is GameAssets.ImportOutcome.Rejected -> AdminResult(false, "Art import rejected: ${outcome.reason}")
        is GameAssets.ImportOutcome.Accepted -> {
            gameAssets = outcome.updated
            recorder?.markGap("live Art import ${outcome.entry.path}")
            for (target in sessionByCharacterId.values) {
                val artV2 = clientCapabilitiesBySession[target.sessionId]?.contains(ProtocolCapabilities.ART_V2) == true
                if (artV2 || outcome.entry.kind == AssetKind.TILESET || outcome.entry.kind == AssetKind.SPRITE) {
                    target.send(
                        ServerPacket.GameArtUpdated(
                            entry = outcome.entry,
                            manifest = outcome.updated.manifestFor(artV2),
                            pngBase64 = pngBase64
                        )
                    )
                }
            }
            moderation.audit(actor, "asset_upload", outcome.entry.path, "${bytes.size} bytes")
            AdminResult(true, "Uploaded assets/${outcome.entry.path}.")
        }
    }
}

/** Finds a player by character name, online or not. */
