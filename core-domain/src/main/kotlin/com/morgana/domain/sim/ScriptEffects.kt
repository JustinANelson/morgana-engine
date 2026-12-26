package com.morgana.domain.sim

import com.morgana.domain.entity.MapProjectile
import com.morgana.domain.script.ScriptCapability
import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.script.ScriptWindow
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.stats.ActiveStatusEffect
import com.morgana.domain.stats.StatusEffectType
import com.morgana.domain.stats.VitalState

internal fun WorldSimulation.applyScriptEffectImpl(effect: ScriptEffect): List<WorldSimulationEvent> {
    val allowed = game.definition.capabilities?.contains(ScriptCapability.requiredCapability(effect)) ?: true
    if (!allowed) {
        return emptyList()
    }
    val out = mutableListOf<WorldSimulationEvent>()
    when (effect) {
        is ScriptEffect.DamagePlayer -> {
            val player = players[effect.targetId] ?: return emptyList()
            val vital = player.vitals[effect.vitalId] ?: return emptyList()
            val newCur = (vital.cur - effect.amount).coerceAtLeast(0)
            val updatedVitals = player.vitals + (effect.vitalId to vital.copy(cur = newCur))
            val updated = player.copy(vitals = updatedVitals)
            players[player.id] = updated
            out.add(
                WorldSimulationEvent.FloatingTextEmitted(
                    mapId = player.position.mapId,
                    tileX = player.position.tileX,
                    tileY = player.position.tileY,
                    text = "-${effect.amount}",
                    category = "DAMAGE",
                    colorHex = "#EF4444"
                )
            )
            out.add(WorldSimulationEvent.CharacterUpdated(updated))
            if (effect.vitalId == game.lifeVitalId && newCur <= 0) {
                handlePlayerDeath(updated, maps[player.position.mapId], out)
            }
        }
        is ScriptEffect.DamageNpc -> {
            val list = mapNpcs[effect.mapId] ?: return emptyList()
            val idx = list.indexOfFirst { it.instanceId == effect.npcInstanceId }
            if (idx < 0) return emptyList()
            val npc = list[idx]
            val vital = npc.vitals[effect.vitalId] ?: return emptyList()
            val newCur = (vital.cur - effect.amount).coerceAtLeast(0)
            val updatedVitals = npc.vitals + (effect.vitalId to vital.copy(cur = newCur))
            var updatedNpc = npc.copy(vitals = updatedVitals)
            out.add(
                WorldSimulationEvent.FloatingTextEmitted(
                    mapId = effect.mapId,
                    tileX = npc.tileX,
                    tileY = npc.tileY,
                    text = "-${effect.amount}",
                    category = "DAMAGE",
                    colorHex = "#EF4444"
                )
            )
            if (effect.vitalId == game.lifeVitalId && newCur <= 0) {
                val npcDef = npcs[npc.npcId]
                if (npcDef != null) {
                    val killer = effect.sourcePlayerId?.let { players[it] }
                    updatedNpc = handleNpcKilled(updatedNpc, npcDef, killer, out)
                }
            }
            list[idx] = updatedNpc
            out.add(WorldSimulationEvent.NpcUpdated(updatedNpc))
        }
        is ScriptEffect.HealPlayer -> {
            val player = players[effect.targetId] ?: return emptyList()
            val vital = player.vitals[effect.vitalId] ?: return emptyList()
            val newCur = (vital.cur + effect.amount).coerceAtMost(vital.max)
            val updatedVitals = player.vitals + (effect.vitalId to vital.copy(cur = newCur))
            val updated = player.copy(vitals = updatedVitals)
            players[player.id] = updated
            out.add(
                WorldSimulationEvent.FloatingTextEmitted(
                    mapId = player.position.mapId,
                    tileX = player.position.tileX,
                    tileY = player.position.tileY,
                    text = "+${effect.amount}",
                    category = "HEAL",
                    colorHex = "#22C55E"
                )
            )
            out.add(WorldSimulationEvent.CharacterUpdated(updated))
        }
        is ScriptEffect.HealNpc -> {
            val list = mapNpcs[effect.mapId] ?: return emptyList()
            val idx = list.indexOfFirst { it.instanceId == effect.npcInstanceId }
            if (idx < 0) return emptyList()
            val npc = list[idx]
            val vital = npc.vitals[effect.vitalId] ?: return emptyList()
            val newCur = (vital.cur + effect.amount).coerceAtMost(vital.max)
            val updatedVitals = npc.vitals + (effect.vitalId to vital.copy(cur = newCur))
            val updatedNpc = npc.copy(vitals = updatedVitals)
            list[idx] = updatedNpc
            out.add(
                WorldSimulationEvent.FloatingTextEmitted(
                    mapId = effect.mapId,
                    tileX = npc.tileX,
                    tileY = npc.tileY,
                    text = "+${effect.amount}",
                    category = "HEAL",
                    colorHex = "#22C55E"
                )
            )
            out.add(WorldSimulationEvent.NpcUpdated(updatedNpc))
        }
        is ScriptEffect.StunNpc -> {
            val list = mapNpcs[effect.mapId] ?: return emptyList()
            val idx = list.indexOfFirst { it.instanceId == effect.npcInstanceId }
            if (idx < 0) return emptyList()
            val npc = list[idx]
            if (!npc.isAlive) return emptyList()
            val ticks = effect.durationTicks.coerceIn(1, 600)
            val stun = ActiveStatusEffect("script-stun", StatusEffectType.STUN, "", 0, emptyMap(), ticks)
            val updatedNpc = npc.copy(statusEffects = npc.statusEffects.filterNot { it.id == "script-stun" } + stun)
            list[idx] = updatedNpc
            out.add(WorldSimulationEvent.NpcUpdated(updatedNpc))
        }
        is ScriptEffect.GiveItem -> {
            val player = players[effect.playerId] ?: return emptyList()
            val def = items[effect.itemId] ?: return emptyList()
            val mut = player.inventory.addItem(def, effect.amount)
            val updated = player.copy(inventory = mut.updatedInventory)
            players[player.id] = updated
            out.add(WorldSimulationEvent.CharacterUpdated(updated))
        }
        is ScriptEffect.RemoveItem -> {
            val player = players[effect.playerId] ?: return emptyList()
            val after = when (val slot = effect.slot) {
                null -> player.inventory.removeByItemId(effect.itemId, effect.amount)
                else -> player.inventory.removeFromSlot(slot, effect.itemId, effect.amount)
            } ?: return emptyList()
            val updated = player.copy(inventory = after)
            players[player.id] = updated
            out.add(WorldSimulationEvent.CharacterUpdated(updated))
        }
        is ScriptEffect.WarpPlayer -> {
            val player = players[effect.playerId] ?: return emptyList()
            val oldMap = player.position.mapId
            val updated = warpedPlayer(player, effect.mapId, effect.x, effect.y, Direction.DOWN, out) ?: return out
            players[player.id] = updated
            out.add(WorldSimulationEvent.PlayerMoved(updated, oldMap, updated.position.mapId))
            out.add(WorldSimulationEvent.CharacterUpdated(updated))
            checkQuestVisitMap(updated, updated.position.mapId, out)
            fireMapEntryEvents(player.id, out)
        }
        is ScriptEffect.GrapplePlayer -> {
            out.addAll(com.morgana.domain.systems.GrappleSystem.grapple(this, effect.characterId, effect.maxRange))
        }
        is ScriptEffect.ApplyStatus -> {
            val player = players[effect.targetPlayerId] ?: return emptyList()
            val filtered = player.statusEffects.filterNot { it.id == effect.effect.id }
            val updated = player.copy(statusEffects = filtered + effect.effect)
            players[player.id] = updated
            out.add(WorldSimulationEvent.CharacterUpdated(updated))
        }
        is ScriptEffect.RemoveStatus -> {
            val player = players[effect.targetPlayerId] ?: return emptyList()
            val filtered = player.statusEffects.filterNot { it.type == effect.type }
            val updated = player.copy(statusEffects = filtered)
            players[player.id] = updated
            out.add(WorldSimulationEvent.CharacterUpdated(updated))
        }
        is ScriptEffect.BroadcastMessage -> {
            out.add(
                WorldSimulationEvent.ChatEmitted(
                    channel = "GLOBAL",
                    mapId = effect.mapId ?: 0,
                    senderId = "SYSTEM",
                    senderName = "SYSTEM",
                    targetCharacterId = null,
                    message = effect.message,
                    showOverheadBubble = false,
                    colorHex = effect.colorHex
                )
            )
        }
        is ScriptEffect.SetWorldText -> {
            val key = effect.key.trim()
            if (key.isEmpty() || key.length > ScriptEffect.SetWorldText.MAX_KEY) return emptyList()
            val value = effect.value.take(ScriptEffect.SetWorldText.MAX_VALUE)
            if (value.isEmpty()) worldStringVariables.remove(key) else worldStringVariables[key] = value
        }
        is ScriptEffect.OpenWindow -> {
            if (players[effect.playerId] == null) return emptyList()
            out.add(WorldSimulationEvent.ScriptWindowOpened(effect.playerId, effect.window.clipped()))
        }
        is ScriptEffect.CloseWindow -> {
            if (players[effect.playerId] == null) return emptyList()
            out.add(WorldSimulationEvent.ScriptWindowClosed(effect.playerId, ScriptWindow.safeName(effect.name)))
        }
        is ScriptEffect.NpcSay -> {
            val npc = mapNpcs[effect.mapId]?.firstOrNull { it.instanceId == effect.npcInstanceId } ?: return emptyList()
            val text = effect.message.trim().take(ScriptEffect.NpcSay.MAX_NPC_SAY)
            if (text.isEmpty()) return emptyList()
            out.add(
                WorldSimulationEvent.ChatEmitted(
                    channel = "MAP",
                    mapId = effect.mapId,
                    senderId = npc.instanceId,
                    senderName = npcs[npc.npcId]?.name ?: "NPC",
                    targetCharacterId = null,
                    message = text,
                    showOverheadBubble = true,
                    colorHex = effect.colorHex
                )
            )
        }
        is ScriptEffect.SendPlayerMessage -> {
            val player = players[effect.playerId] ?: return emptyList()
            out.add(
                WorldSimulationEvent.ChatEmitted(
                    channel = "SYSTEM",
                    mapId = player.position.mapId,
                    senderId = "SYSTEM",
                    senderName = "SYSTEM",
                    targetCharacterId = effect.playerId,
                    message = effect.message,
                    showOverheadBubble = false,
                    colorHex = effect.colorHex
                )
            )
        }
        is ScriptEffect.EmitFloatingText -> {
            out.add(
                WorldSimulationEvent.FloatingTextEmitted(
                    mapId = effect.mapId,
                    tileX = effect.x,
                    tileY = effect.y,
                    text = effect.text,
                    category = effect.category,
                    colorHex = effect.colorHex
                )
            )
        }
        is ScriptEffect.TriggerAnimation -> {
            out.add(
                WorldSimulationEvent.AnimationTriggered(
                    mapId = effect.mapId,
                    tileX = effect.x,
                    tileY = effect.y,
                    animationId = effect.animationId,
                    soundId = effect.soundId
                )
            )
        }
        is ScriptEffect.EmitSkillEffect -> {
            out.add(
                WorldSimulationEvent.SkillEffect(
                    mapId = effect.mapId,
                    tileX = (effect.toX / 32f).toInt(),
                    tileY = (effect.toY / 32f).toInt(),
                    effect = effect.effect,
                    fromX = effect.fromX,
                    fromY = effect.fromY,
                    toX = effect.toX,
                    toY = effect.toY,
                    radius = effect.radius,
                    delayTicks = 0,
                    spanTicks = effect.spanTicks.coerceIn(1, 60)
                )
            )
        }
        is ScriptEffect.SpawnProjectile -> {
            val proj = MapProjectile(
                projectileId = nextId("proj"),
                sourceEntityId = effect.sourceEntityId,
                isFromPlayer = effect.isFromPlayer,
                mapId = effect.mapId,
                currentTileX = effect.currentTileX,
                currentTileY = effect.currentTileY,
                direction = effect.direction,
                remainingTiles = effect.remainingTiles.coerceAtLeast(1),
                spriteId = effect.spriteId.coerceAtLeast(1),
                damage = effect.damage.coerceAtLeast(1),
                spellId = effect.spellId,
                ticksPerTile = effect.ticksPerTile.coerceAtLeast(1),
                nextStepTick = currentTick + effect.ticksPerTile.coerceAtLeast(1)
            )
            val list = mapProjectiles.getOrPut(effect.mapId) { mutableListOf() }
            list.add(proj)
            out.add(WorldSimulationEvent.ProjectilesChanged(effect.mapId, list.toList()))
        }
        is ScriptEffect.SpawnBulletPattern -> spawnBulletPattern(effect, out)
        is ScriptEffect.AwardExperience -> {
            awardPartyOrSoloExperience(players[effect.playerId] ?: return emptyList(), effect.amount, out)
        }
        is ScriptEffect.ScheduleOnce ->
            scheduleOnce(effect.id, effect.atMillis, effect.name, effect.warningsSeconds, effect.data, effect.warningMessage, effect.fireMessage)
        is ScriptEffect.CancelSchedule -> cancelSchedule(effect.id)
        is ScriptEffect.DespawnNpcs -> despawnNpcs(effect.mapId, effect.npcId, out)
        is ScriptEffect.SpawnNpc -> spawnScriptNpc(effect, out)
        is ScriptEffect.GiveGift -> giveGift(effect.playerId, effect.npcId, effect.itemId, out)
        is ScriptEffect.AddFriendship -> addFriendship(effect.playerId, effect.npcId, effect.delta, out)
        is ScriptEffect.SetWorldFlag -> setWorldFlag(effect.id, effect.on, out)
        is ScriptEffect.OpenShop -> if (players.containsKey(effect.playerId) && shops.containsKey(effect.shopId)) openShopFor(effect.playerId, effect.shopId, out)
        is ScriptEffect.RunEventCommands -> if (players.containsKey(effect.playerId) && effect.commands.isNotEmpty())
            runEventSteps(effect.playerId, SCRIPT_EVENT_ID, listOf(effect.commands), out, effect.commands)
        is ScriptEffect.PlaySound -> {
            val mapId = players[effect.playerId]?.position?.mapId ?: 0
            out.add(WorldSimulationEvent.SoundPlayed(effect.playerId, mapId, effect.soundId))
        }
        is ScriptEffect.PlayMusic -> {
            val mapId = players[effect.playerId]?.position?.mapId ?: 0
            out.add(WorldSimulationEvent.MusicChanged(effect.playerId, mapId, effect.trackId, effect.fadeMs.coerceIn(0, 10_000), effect.restoreDefault))
        }
        is ScriptEffect.PlayAmbient -> {
            val mapId = players[effect.playerId]?.position?.mapId ?: 0
            out.add(WorldSimulationEvent.AmbientChanged(effect.playerId, mapId, effect.trackId, effect.fadeMs.coerceIn(0, 10_000), effect.restoreDefault))
        }
        is ScriptEffect.RemoveNpc -> {
            val list = mapNpcs[effect.mapId] ?: return emptyList()
            val gone = list.firstOrNull { it.instanceId == effect.instanceId } ?: return emptyList()
            list.remove(gone)
            val life = game.lifeVitalId
            out.add(WorldSimulationEvent.NpcUpdated(gone.copy(vitals = gone.vitals + (life to VitalState(0, gone.vitals[life]?.max ?: 1)), respawnAtTick = 0L)))
        }
        is ScriptEffect.ResetMap -> resetMapRuntime(effect.mapId, out)
        is ScriptEffect.PlaceObject -> placeWorldObject(effect.kind, effect.mapId, effect.x, effect.y, effect.ownerId, null, effect.data, out)
        is ScriptEffect.RemoveObject -> removeWorldObject(effect.id, effect.reason, out)
        is ScriptEffect.DamageObject -> damageWorldObject(effect.id, effect.amount, out)
        is ScriptEffect.HealObject -> healWorldObject(effect.id, effect.amount, out)
        is ScriptEffect.SetObjectData -> setWorldObjectData(effect.id, effect.data, out)
        is ScriptEffect.WaterSoil -> waterSoil(effect.mapId, effect.x, effect.y, effect.ticks, out)
        is ScriptEffect.EnsureHome -> com.morgana.domain.systems.HousingSystem.ensureHome(this, effect.ownerId, effect.tier)
        is ScriptEffect.EnterHome -> {
            val p = players[effect.playerId] ?: return emptyList()
            val (ok, reason) = com.morgana.domain.systems.HousingSystem.enterHome(this, p, effect.ownerId, out)
            if (!ok && reason != null) out.add(tellPlayer(p, reason, "WARNING"))
        }
        is ScriptEffect.LeaveHome -> {
            val p = players[effect.playerId] ?: return emptyList()
            com.morgana.domain.systems.HousingSystem.leaveHome(this, p, out)
        }
        is ScriptEffect.SetHomeAccess -> {
            val policy = runCatching { com.morgana.domain.entity.HomeAccessPolicy.valueOf(effect.policy.uppercase()) }.getOrNull() ?: return emptyList()
            com.morgana.domain.systems.HousingSystem.setAccess(this, effect.ownerId, policy, out)
        }
        is ScriptEffect.InviteToHome -> com.morgana.domain.systems.HousingSystem.invite(this, effect.ownerId, effect.targetId)
        is ScriptEffect.UninviteFromHome -> com.morgana.domain.systems.HousingSystem.uninvite(this, effect.ownerId, effect.targetId, out)
        is ScriptEffect.UpgradeHome -> {
            val (ok, reason) = com.morgana.domain.systems.HousingSystem.upgradeHome(this, effect.ownerId, effect.newTier, out)
            if (!ok && reason != null) players[effect.ownerId]?.let { out.add(tellPlayer(it, reason, "WARNING")) }
        }
        is ScriptEffect.StartTurns -> com.morgana.domain.systems.TurnSystem.startTurns(this, effect.mapId, effect.participants, effect.phase, out)
        is ScriptEffect.AdvanceTurn -> com.morgana.domain.systems.TurnSystem.advanceTurn(this, effect.mapId, out)
        is ScriptEffect.EndTurns -> com.morgana.domain.systems.TurnSystem.endTurns(this, effect.mapId, out)
        is ScriptEffect.SetTileHighlights -> {
            val mapId = if (effect.mapId > 0) effect.mapId else (players[effect.characterId]?.position?.mapId ?: 0)
            out.add(WorldSimulationEvent.TileHighlightsChanged(effect.characterId, mapId, effect.group.ifBlank { "default" }, effect.tiles.take(256)))
        }
        is ScriptEffect.ClearTileHighlights -> {
            val mapId = players[effect.characterId]?.position?.mapId ?: 0
            out.add(WorldSimulationEvent.TileHighlightsChanged(effect.characterId, mapId, effect.group, emptyList()))
        }
        is ScriptEffect.SpawnSwarm -> spawnSwarm(
            mapId = effect.mapId,
            kind = effect.kind,
            spriteId = effect.spriteId,
            x = effect.x,
            y = effect.y,
            count = effect.count,
            spreadTiles = effect.spreadTiles,
            hp = effect.hp,
            speed = effect.speed,
            damage = effect.damage,
            radiusTiles = effect.radiusTiles,
            out = out
        )
        is ScriptEffect.ClearSwarm -> clearSwarm(effect.mapId, effect.kind.ifBlank { null }, out)
        is ScriptEffect.PhysicsImpulse -> applyKinematicImpulse(effect.entityId, effect.vx, effect.vy)
        is ScriptEffect.SetTileLayer -> {
            val cell = maps[effect.mapId]?.getCell(effect.x, effect.y) ?: return emptyList()
            val layers = if (effect.placement == null) cell.layers - effect.layer else cell.layers + (effect.layer to effect.placement)
            setTileCell(effect.mapId, effect.x, effect.y, cell.copy(layers = layers), out)
        }
        is ScriptEffect.SetTileAttribute -> {
            val cell = maps[effect.mapId]?.getCell(effect.x, effect.y) ?: return emptyList()
            // Spawns are laid out when a map loads, so these would do nothing set later (the Lua binding refuses them too).
            if (com.morgana.domain.script.ScriptTileAttributes.typeOf(effect.attribute) in com.morgana.domain.script.ScriptTileAttributes.NOT_SETTABLE) return emptyList()
            setTileCell(effect.mapId, effect.x, effect.y, cell.copy(attribute = effect.attribute), out)
        }
        is ScriptEffect.RestoreTile -> restoreTile(effect.mapId, effect.x, effect.y, out)
        is ScriptEffect.SetState -> {
            if (effect.values.isEmpty()) scriptState.remove(effect.key) else scriptState[effect.key] = effect.values.toSortedMap()
        }
        is ScriptEffect.SetPlayerVariable -> {
            val player = players[effect.playerId] ?: return emptyList()
            if (effect.name.isBlank() || player.variables[effect.name] == effect.value) return emptyList()
            val updated = withBuildVitals(player, player.copy(variables = player.variables + (effect.name to effect.value)))
            players[player.id] = updated
            out.add(WorldSimulationEvent.CharacterUpdated(updated))
        }
        is ScriptEffect.SetCompanions -> {
            val player = players[effect.playerId] ?: return emptyList()
            val cap = game.definition.maxCompanions.coerceIn(0, 8)
            val ids = effect.npcIds.distinct().filter { npcs[it]?.companion != null }.take(cap)
            if (ids == player.companionNpcIds) return emptyList()
            val updated = player.copy(companionNpcIds = ids)
            players[player.id] = updated
            out.add(WorldSimulationEvent.CharacterUpdated(updated))
        }
        is ScriptEffect.SendMail -> {
            // The recipient may be offline: the server, which knows every character, drops a letter to one that does not exist.
            if (effect.playerId.isBlank() || effect.senderName.isBlank()) return emptyList()
            val subject = effect.subject.trim()
            if (com.morgana.domain.mail.MailRules.textProblem(subject, effect.body) != null) return emptyList()
            val attach = effect.itemId != 0
            if (attach && (items[effect.itemId] == null || effect.amount < 1)) return emptyList()
            out.add(
                WorldSimulationEvent.ScriptMailRequested(
                    effect.playerId, effect.senderName.trim().take(32), subject, effect.body,
                    if (attach) effect.itemId else 0, if (attach) effect.amount else 0
                )
            )
        }
        is ScriptEffect.SetRunSeed -> {
            if (players[effect.playerId] == null) return emptyList()
            if (effect.seed == 0L) customRunSeeds.remove(effect.playerId) else customRunSeeds[effect.playerId] = effect.seed
        }
        is ScriptEffect.ConsumeVital -> {
            val player = players[effect.playerId] ?: return emptyList()
            val cur = player.vitals[effect.vitalId] ?: return emptyList()
            val newCur = (cur.cur - effect.amount).coerceAtLeast(0)
            val updated = player.copy(vitals = player.vitals + (effect.vitalId to cur.copy(cur = newCur)))
            players[player.id] = updated
            out.add(WorldSimulationEvent.CharacterUpdated(updated))
        }
        is ScriptEffect.UpgradeGear -> {
            val eqSlot = if (effect.slot.startsWith("BAG_", ignoreCase = true)) {
                val bagIdx = effect.slot.substring(4).toIntOrNull() ?: return emptyList()
                val player = players[effect.playerId] ?: return emptyList()
                val bagStack = player.inventory.slots.getOrNull(bagIdx) ?: return emptyList()
                val bagDef = items[bagStack.itemId] ?: return emptyList()
                out.addAll(useInventorySlot(effect.playerId, bagIdx))
                if (effect.kind.equals("EQUIP", ignoreCase = true)) return out
                val targetSlot = bagDef.equipmentSlotOrNull() ?: return out
                if (players[effect.playerId]?.equipment?.getEquipped(targetSlot)?.itemId != bagStack.itemId) return out
                targetSlot
            } else {
                com.morgana.domain.item.EquipmentSlot(effect.slot.uppercase())
            }
            val k = com.morgana.domain.event.GearUpgradeKind.values().firstOrNull {
                it.name.equals(effect.kind, ignoreCase = true)
            } ?: return out
            val matId = when (k) {
                com.morgana.domain.event.GearUpgradeKind.ENHANCE -> 2
                com.morgana.domain.event.GearUpgradeKind.ADD_SOCKET,
                com.morgana.domain.event.GearUpgradeKind.UPGRADE_QUALITY -> 5
                com.morgana.domain.event.GearUpgradeKind.SOCKET_GEM,
                com.morgana.domain.event.GearUpgradeKind.UPGRADE_LEVEL -> 0
            }
            val cmd = com.morgana.domain.event.EventCommand.UpgradeGear(
                kind = k,
                slot = eqSlot,
                materialItemId = matId,
                amount = 1,
                successPercent = 100
            )
            for (handler in eventCommandHandlers) {
                if (handler.handle(this, effect.playerId, cmd, out)) break
            }
        }
    }
    return out
}

/** The event id event commands run from Lua (`world.run_command`) are run under: no event of a game has id 0. */
internal const val SCRIPT_EVENT_ID = 0
