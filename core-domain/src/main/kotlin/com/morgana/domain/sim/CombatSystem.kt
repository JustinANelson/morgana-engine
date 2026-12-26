package com.morgana.domain.sim

import com.morgana.domain.combat.landedShotDamage
import com.morgana.domain.combat.actionCrit
import com.morgana.domain.combat.actionDefence
import com.morgana.domain.combat.shielded
import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.content.SpellDefinition
import com.morgana.domain.content.SpellTargetType
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.MapGroundItem
import com.morgana.domain.entity.MapNpcInstance
import com.morgana.domain.entity.MapProjectile
import com.morgana.domain.event.CommonEventTrigger
import com.morgana.domain.event.QuestObjectiveType
import com.morgana.domain.item.EquipmentSlot
import com.morgana.domain.item.ItemRoller
import com.morgana.domain.item.ItemStack
import com.morgana.domain.item.WeaponStyle
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapMoral
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.map.VitalType
import com.morgana.domain.game.VitalRole
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.TileCoord
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.stats.ActiveStatusEffect
import com.morgana.domain.stats.StatusEffectType
import com.morgana.domain.stats.VitalState
import kotlin.math.max

/**
 * Combat: projectiles, status effects and regeneration, melee/ranged/spell attacks, damage, death, XP and loot.
 *
 * Implemented as internal extension functions over [WorldSimulation] state;
 * the public API is exposed by thin delegating methods on [WorldSimulation].
 */

internal fun WorldSimulation.tickProjectiles(out: MutableList<WorldSimulationEvent>) {
    for ((mapId, projList) in mapProjectiles) {
        if (projList.isEmpty()) continue
        val map = maps[mapId] ?: continue
        val updatedList = mutableListOf<MapProjectile>()
        var changed = false

        for (proj in projList) {
            if (proj.free) {
                // A free-flight projectile moves every tick; the others step a tile at a time.
                changed = true
                stepFreeProjectile(proj, mapId, map, out)?.let { updatedList.add(it) }
                continue
            }
            if (currentTick < proj.nextStepTick) {
                updatedList.add(proj)
                continue
            }
            changed = true
            val nextCoord = TileCoord(proj.currentTileX, proj.currentTileY).step(proj.direction)
            if (!map.isInBounds(nextCoord)) continue
            val cell = map.getCell(nextCoord)
            if (cell?.isBlocked == true) continue

            // Check collision with NPCs (if fired by player) or Players (if fired by player in PvP or by NPC)
            var hitSomething = false
            var hitIds = proj.hitEntityIds
            if (proj.isFromPlayer) {
                val attacker = players[proj.sourceEntityId]
                val matchingNpcs = mapNpcs[mapId].orEmpty().filter {
                    it.isAlive && npcOccupiesTile(it, nextCoord.x, nextCoord.y) && it.instanceId !in hitIds && isHostileNpc(it)
                }
                val npcsToHit = if (proj.pierce) matchingNpcs else matchingNpcs.take(1)
                for (targetNpc in npcsToHit) {
                    if (attacker != null) {
                        applyDamageToNpc(attacker, targetNpc, proj.damage, isCrit = false, out = out)
                        if (proj.weaponType.isNotBlank()) {
                            registerWeaponHit(proj.sourceEntityId, proj.weaponType, out)
                        }
                    }
                    if (proj.pierce) hitIds = hitIds + targetNpc.instanceId
                    hitSomething = true
                }
                if (!hitSomething && attacker != null) {
                    worldObjectAt(mapId, nextCoord.x, nextCoord.y)?.let { obj ->
                        if (com.morgana.domain.systems.WorldStateSystem.strike(this, attacker, obj, proj.damage, out)) hitSomething = true
                    }
                }
                if ((!hitSomething || proj.pierce) && map.moral.pvpEnabled && attacker != null) {
                    val matchingPlayers = players.values.filter {
                        it.id != proj.sourceEntityId &&
                            it.id !in hitIds &&
                            it.isAlive(game.lifeVitalId) &&
                            it.position.mapId == mapId &&
                            it.position.tileX == nextCoord.x &&
                            it.position.tileY == nextCoord.y &&
                            canAttackPlayer(attacker, it)
                    }
                    val playersToHit = if (proj.pierce) matchingPlayers else matchingPlayers.take(1)
                    for (targetPlayer in playersToHit) {
                        applyPvpDamage(attacker, targetPlayer, shielded(targetPlayer, projectileDamageOn(targetPlayer, proj.damage)), isCrit = false, out = out)
                        if (proj.weaponType.isNotBlank()) {
                            registerWeaponHit(proj.sourceEntityId, proj.weaponType, out)
                        }
                        if (proj.pierce) hitIds = hitIds + targetPlayer.id
                        hitSomething = true
                    }
                }
            } else {
                // Projectile from NPC - check collision with players
                val matchingPlayers = players.values.filter {
                    it.id !in hitIds &&
                        it.isAlive(game.lifeVitalId) &&
                        it.position.mapId == mapId &&
                        it.position.tileX == nextCoord.x &&
                        it.position.tileY == nextCoord.y
                }
                val playersToHit = if (proj.pierce) matchingPlayers else matchingPlayers.take(1)
                for (targetPlayer in playersToHit) {
                    applyEnemyProjectileHitToPlayer(proj, mapId, map, targetPlayer, out)
                    if (proj.pierce) hitIds = hitIds + targetPlayer.id
                    hitSomething = true
                }
            }

            if ((!hitSomething || proj.pierce) && proj.remainingTiles > 1) {
                updatedList.add(
                    proj.copy(
                        currentTileX = nextCoord.x,
                        currentTileY = nextCoord.y,
                        remainingTiles = proj.remainingTiles - 1,
                        nextStepTick = currentTick + proj.ticksPerTile,
                        hitEntityIds = hitIds
                    )
                )
            }
        }

        if (changed) {
            projList.clear()
            projList.addAll(updatedList)
            out.add(WorldSimulationEvent.ProjectilesChanged(mapId, projList.toList()))
        }
    }
}

internal fun WorldSimulation.applyEnemyProjectileHitToPlayer(
    proj: MapProjectile,
    mapId: Int,
    map: MapDefinition,
    targetPlayer: CharacterState,
    out: MutableList<WorldSimulationEvent>
) {
    val lifeId = game.lifeVitalId
    val curLife = targetPlayer.vitals[lifeId]?.cur ?: 0
    val projDamage = actionDefence(targetPlayer, proj.currentTileX, proj.currentTileY, proj.damage, out, fromMonster = !proj.isFromPlayer)
    val newLife = (curLife - projDamage).coerceAtLeast(0)
    var updated = targetPlayer.copy(
        vitals = targetPlayer.vitals + (lifeId to (targetPlayer.vitals[lifeId]?.copy(cur = newLife) ?: VitalState(newLife, newLife)))
    )
    out.add(
        WorldSimulationEvent.FloatingTextEmitted(
            mapId = mapId,
            tileX = updated.position.tileX,
            tileY = updated.position.tileY,
            text = "-$projDamage",
            category = "DAMAGE",
            colorHex = "#EF4444"
        )
    )
    updated = afterStruck(updated, out)
    if (!updated.isAlive(lifeId)) {
        updated = handlePlayerDeath(updated, map, out, if (proj.isFromPlayer) proj.sourceEntityId else null)
    }
    players[updated.id] = updated
    out.add(WorldSimulationEvent.CharacterUpdated(updated))
}

/** The squared distance from the point ([qx], [qy]) to the segment ([ax], [ay])-([bx], [by]). */
internal fun segmentDistance2(ax: Float, ay: Float, bx: Float, by: Float, qx: Float, qy: Float): Float {
    val dx = bx - ax
    val dy = by - ay
    val len2 = dx * dx + dy * dy
    val t = if (len2 < 1e-6f) 0f else (((qx - ax) * dx + (qy - ay) * dy) / len2).coerceIn(0f, 1f)
    val cx = ax + t * dx - qx
    val cy = ay + t * dy - qy
    return cx * cx + cy * cy
}

/**
 * Moves one free-flight projectile a tick: advances linear or curved/wave/homing kinematics, stops at a wall or the map's edge,
 * hits hostile monsters (and, where PvP is on, players) when fired by a player, or hits alive players when fired by an NPC/pattern
 * (the whole step is swept, so a fast shot cannot skip a target), and ends when its range runs out. Returns the projectile still
 * in flight, or null when it has ended.
 */
private fun WorldSimulation.stepFreeProjectile(proj: MapProjectile, mapId: Int, map: MapDefinition, out: MutableList<WorldSimulationEvent>): MapProjectile? {
    val ts = map.tileSize
    val targetCenter = resolveProjectileTargetCenter(mapId, proj.homingTargetId, ts)
    val step = advanceFreeProjectileKinematics(proj, targetCenter)
    val nx = step.nx
    val ny = step.ny
    val seamless = layout.isPlaced(mapId)
    if (!seamless && (nx < 0f || ny < 0f)) return null
    fun tileBlocked(tx: Int, ty: Int): Boolean {
        if (map.isInBounds(TileCoord(tx, ty))) return map.getCell(TileCoord(tx, ty))?.isBlocked == true
        if (!seamless) return true
        val across = layout.crossing(map, tx, ty)
        return across == null || across.map.getCell(across.tileX, across.tileY)?.isBlocked == true
    }
    val prevTile = TileCoord(kotlin.math.floor(proj.px / ts).toInt(), kotlin.math.floor(proj.py / ts).toInt())
    val midTile = TileCoord(kotlin.math.floor(((proj.px + nx) * 0.5f) / ts).toInt(), kotlin.math.floor(((proj.py + ny) * 0.5f) / ts).toInt())
    val tile = TileCoord(kotlin.math.floor(nx / ts).toInt(), kotlin.math.floor(ny / ts).toInt())
    if (tileBlocked(midTile.x, midTile.y) || tileBlocked(tile.x, tile.y)) return null
    if (tile.x != prevTile.x && tile.y != prevTile.y && tileBlocked(tile.x, prevTile.y) && tileBlocked(prevTile.x, tile.y)) return null

    val reach = if (proj.hitRadiusPx > 0f) proj.hitRadiusPx else (game.definition.gameplayTuning.actionTargetRadiusPixels + 6).toFloat()
    val reach2 = reach * reach
    var hitIds = proj.hitEntityIds
    var hitSomething = false
    if (proj.isFromPlayer) {
        val attacker = players[proj.sourceEntityId]
        if (attacker != null) {
            for (reachNpc in hostileNpcsInReach(mapId, tile.x, tile.y, 3)) {
                val npc = reachNpc.npc
                if (npc.instanceId in hitIds) continue
                val (ncx, ncy) = npcBodyCenterPixels(npc, ts)
                val npcReach = reach + npcHitRadiusBonus(npc, ts)
                if (segmentDistance2(proj.px, proj.py, nx, ny, ncx + reachNpc.shiftTilesX * ts, ncy + reachNpc.shiftTilesY * ts) > npcReach * npcReach) continue
                val dealt = landedShotDamage(attacker, proj, npc)
                applyDamageToNpc(attacker, npc, dealt, isCrit = proj.crit, out = out)
                if (proj.crit) actionCrit(attacker, out)
                if (proj.actionSkillId > 0) {
                    onActionCombatHitLanded(attacker.id, proj.actionSkillId, out, target = npc)
                    val after = mapNpcs[npc.mapId]?.firstOrNull { it.instanceId == npc.instanceId }
                    afterSkillHit(attacker.id, com.morgana.domain.script.ScriptSkillHit(
                        proj.actionSkillId, "NONE", npc.mapId, npc.instanceId, npc.npcId, after?.tileX ?: npc.tileX, after?.tileY ?: npc.tileY,
                        dealt, proj.crit, killed = after?.isAlive != true
                    ), out)
                }
                hitSomething = true
                hitIds = hitIds + npc.instanceId
                if (!proj.pierce) break
            }
            if (!hitSomething && map.isInBounds(tile)) {
                worldObjectAt(mapId, tile.x, tile.y)?.let { obj ->
                    if (com.morgana.domain.systems.WorldStateSystem.strike(this, attacker, obj, proj.damage, out)) hitSomething = true
                }
            }
            if ((!hitSomething || proj.pierce) && map.moral.pvpEnabled) {
                for (target in players.values.toList()) {
                    if (target.id == proj.sourceEntityId || target.id in hitIds || !target.isAlive(game.lifeVitalId) || target.position.mapId != mapId || !canAttackPlayer(attacker, target)) continue
                    if (segmentDistance2(proj.px, proj.py, nx, ny, target.position.pixelX + ts / 2f, target.position.pixelY + ts / 2f) > reach2) continue
                    val dealt = landedShotDamage(attacker, proj, target.effectiveAttributes(game, items))
                    applyPvpDamage(attacker, target, shielded(target, projectileDamageOn(target, dealt)), isCrit = proj.crit, out = out)
                    hitSomething = true
                    hitIds = hitIds + target.id
                    if (!proj.pierce) break
                }
            }
        }
    } else {
        for (target in players.values.toList()) {
            if (target.id == proj.sourceEntityId || target.id in hitIds || !target.isAlive(game.lifeVitalId) || target.position.mapId != mapId) continue
            if (segmentDistance2(proj.px, proj.py, nx, ny, target.position.pixelX + ts / 2f, target.position.pixelY + ts / 2f) > reach2) continue
            applyEnemyProjectileHitToPlayer(proj, mapId, map, target, out)
            hitSomething = true
            hitIds = hitIds + target.id
            if (!proj.pierce) break
        }
    }
    if (hitSomething && !proj.pierce) return null
    val left = proj.remainingPixels - step.stepDist
    if (left <= 0f) return null
    return proj.copy(
        px = nx, py = ny, vx = step.nvx, vy = step.nvy, ageTicks = step.nextAgeTicks,
        currentTileX = tile.x, currentTileY = tile.y, remainingPixels = left,
        nextStepTick = currentTick + 1L, hitEntityIds = hitIds
    )
}

internal const val LAST_SEEN_STAMP_TICKS = 200L

internal fun WorldSimulation.tickPlayers(out: MutableList<WorldSimulationEvent>) {
    val playerIds = players.keys.toList()
    for (charId in playerIds) {
        var player = players[charId] ?: continue
        var modified = false
        // Remembering when the player was last here fills their rested pool while they are away; saved with them, no packet.
        if (game.definition.rested?.enabled == true && currentTick % LAST_SEEN_STAMP_TICKS == 0L) {
            player = player.copy(lastSeenWorldTick = effectiveWorldTick())
            players[charId] = player
        }

        // Check spell cast completion
        if (player.isCasting && currentTick >= player.castFinishTick) {
            val spellId = player.castingSpellId ?: 0
            val spell = spells[spellId]
            val targetEntityId = player.castTargetEntityId
            val targetTileX = player.castTargetTileX
            val targetTileY = player.castTargetTileY

            player = player.copy(
                castingSpellId = null,
                castFinishTick = 0L,
                castTotalTicks = 0,
                castTargetEntityId = null,
                castTargetTileX = 0,
                castTargetTileY = 0,
                spellCooldowns = if (spell != null) {
                    player.spellCooldowns + (spellId to (currentTick + spell.cooldownTicks))
                } else player.spellCooldowns
            )
            players[charId] = player
            modified = true

            if (spell != null && player.level >= spell.levelReq && (spell.classReqIds.isEmpty() || player.classId in spell.classReqIds)) {
                out.add(WorldSimulationEvent.SpellCooldownStarted(charId, spellId, spell.cooldownTicks))
                resolveSpellEffect(player, spell, targetEntityId, targetTileX, targetTileY, out)
                player = players[charId] ?: player
            }
        }

        // Tick active status effects
        if (player.statusEffects.isNotEmpty()) {
            val remainingEffects = mutableListOf<ActiveStatusEffect>()
            for (effect in player.statusEffects) {
                val nextPulse = effect.ticksUntilNextPulse - 1
                val nextRem = effect.remainingTicks - 1
                if (nextPulse <= 0) {
                    when (effect.type) {
                        StatusEffectType.DOT_POISON, StatusEffectType.DOT_BURN, StatusEffectType.DOT_BLEED -> {
                            val dmg = max(1, effect.magnitude)
                            val lifeId = game.lifeVitalId
                            val curLife = player.vitals[lifeId]?.cur ?: 0
                            val newLife = (curLife - dmg).coerceAtLeast(0)
                            player = player.copy(vitals = player.vitals + (lifeId to (player.vitals[lifeId]?.copy(cur = newLife) ?: VitalState(newLife, newLife))))
                            modified = true
                            out.add(
                                WorldSimulationEvent.FloatingTextEmitted(
                                    mapId = player.position.mapId,
                                    tileX = player.position.tileX,
                                    tileY = player.position.tileY,
                                    text = "-$dmg",
                                    category = "STATUS",
                                    colorHex = "#C084FC"
                                )
                            )
                        }
                        StatusEffectType.HOT_REGEN -> {
                            val heal = max(1, effect.magnitude)
                            val lifeId = game.lifeVitalId
                            val curLife = player.vitals[lifeId]
                            if (curLife != null) {
                                player = player.copy(vitals = player.vitals + (lifeId to curLife.heal(heal)))
                                modified = true
                            }
                            out.add(
                                WorldSimulationEvent.FloatingTextEmitted(
                                    mapId = player.position.mapId,
                                    tileX = player.position.tileX,
                                    tileY = player.position.tileY,
                                    text = "+$heal",
                                    category = "HEAL",
                                    colorHex = "#22C55E"
                                )
                            )
                        }
                        else -> {}
                    }
                }
                if (nextRem > 0) {
                    remainingEffects.add(
                        effect.copy(
                            remainingTicks = nextRem,
                            ticksUntilNextPulse = if (nextPulse <= 0) effect.tickInterval else nextPulse
                        )
                    )
                } else {
                    modified = true
                }
            }
            if (remainingEffects != player.statusEffects) {
                player = player.copy(statusEffects = remainingEffects)
                modified = true
            }
        }

        // Natural regeneration driven by game.json
        if (player.isAlive(game.lifeVitalId)) {
            val eff = player.effectiveAttributes(game, items)
            val updatedVitals = player.vitals.toMutableMap()
            var healedAny = false
            for (vDef in game.definition.vitals) {
                val interval = game.regenEveryTicks(vDef.id) ?: continue
                if (currentTick % interval.toLong() == 0L) {
                    val amount = game.regenAmount(vDef.id, player.level, eff)?.toInt() ?: 0
                    if (amount > 0) {
                        val cur = updatedVitals[vDef.id]
                        if (cur != null && cur.cur < cur.max) {
                            updatedVitals[vDef.id] = cur.heal(amount)
                            healedAny = true
                        }
                    }
                }
            }
            if (healedAny) {
                player = player.copy(vitals = updatedVitals)
                modified = true
            }
        }

        // Check HealTrap attribute on current tile
        val map = maps[player.position.mapId]
        val cellAttr = map?.getCell(player.position.tileX, player.position.tileY)?.find<TileAttribute.HealTrap>()
        if (cellAttr != null && currentTick % max(1, cellAttr.intervalTicks).toLong() == 0L) {
            val targetVitalId = when (cellAttr.vitalType) {
                VitalType.HP -> game.lifeVitalId
                VitalType.MP -> "mp"
                VitalType.SP -> "sp"
            }
            val cur = player.vitals[targetVitalId]
            if (cur != null) {
                if (cellAttr.isTrapDamage) {
                    player = player.copy(vitals = player.vitals + (targetVitalId to cur.applyDamage(cellAttr.amount)))
                    out.add(
                        WorldSimulationEvent.FloatingTextEmitted(
                            mapId = player.position.mapId,
                            tileX = player.position.tileX,
                            tileY = player.position.tileY,
                            text = "-${cellAttr.amount}",
                            category = "DAMAGE",
                            colorHex = "#EF4444"
                        )
                    )
                } else {
                    player = player.copy(vitals = player.vitals + (targetVitalId to cur.heal(cellAttr.amount)))
                    out.add(
                        WorldSimulationEvent.FloatingTextEmitted(
                            mapId = player.position.mapId,
                            tileX = player.position.tileX,
                            tileY = player.position.tileY,
                            text = "+${cellAttr.amount}",
                            category = "HEAL",
                            colorHex = "#22C55E"
                        )
                    )
                }
                modified = true
            }
        }

        val pkRules = game.definition.combat.pk
        if (pkRules != null && pkRules.decayIntervalTicks > 0 && player.pkPoints > 0 && currentTick % pkRules.decayIntervalTicks.toLong() == 0L) {
            val nextPk = (player.pkPoints - 1).coerceAtLeast(0)
            player = player.copy(pkPoints = nextPk, isRoguePk = nextPk > 0 && player.isRoguePk)
            modified = true
        }

        if (player.isGhost) {
            val wait = game.definition.ghost?.autoReleaseTicks ?: 0
            if (game.definition.ghost?.enabled != true || (wait > 0 && currentTick - player.ghostSinceTick >= wait)) {
                if (modified) players[charId] = player
                out.addAll(releaseGhostImpl(charId))
                continue
            }
        } else if (!player.isAlive(game.lifeVitalId)) {
            player = handlePlayerDeath(player, map, out)
            modified = true
        }

        if (modified) {
            players[charId] = player
            out.add(WorldSimulationEvent.CharacterUpdated(player))
        }
    }
}

internal fun WorldSimulation.playerAttackImpl(characterId: String): List<WorldSimulationEvent> {
    var player = players[characterId] ?: return emptyList()
    if (!player.isAlive(game.lifeVitalId)) return emptyList()
    if (player.statusEffects.any { it.preventsActions } || actionBlocked(characterId, PlayerActivity.ATTACK)) return emptyList()

    val weaponStack = player.equipment.getActive(EquipmentSlot.WEAPON, game.definition.gearRules)
    val weaponDef = weaponStack?.let { items[it.itemId] }
    val attackSpeed = weaponDef?.attackSpeedTicks ?: game.definition.combat.defaultAttackSpeedTicks
    if (currentTick - player.lastAttackTick < attackSpeed) return emptyList()
    if (weaponDef?.weaponStyle == WeaponStyle.RANGED_BOW && !modules.isEnabled(OptionalModule.PROJECTILES)) {
        return listOf(moduleDisabledNotice(player, OptionalModule.PROJECTILES))
    }

    player = player.copy(lastAttackTick = currentTick)
    players[characterId] = player

    val out = mutableListOf<WorldSimulationEvent>()
    val mapId = player.position.mapId
    val map = maps[mapId] ?: return emptyList()

    // Ranged Bow / Projectile weapon
    if (weaponDef != null && weaponDef.weaponStyle == WeaponStyle.RANGED_BOW) {
        val requiredAmmoId = weaponDef.requiredAmmoItemId
        var ammoBonusDmg = 0
        if (requiredAmmoId > 0) {
            val equippedAmmo = player.equipment.getEquipped(EquipmentSlot.AMMO)
            if (equippedAmmo != null && equippedAmmo.itemId == requiredAmmoId && equippedAmmo.amount > 0) {
                ammoBonusDmg = items[requiredAmmoId]?.attackDamage ?: 0
                val nextEquip = if (equippedAmmo.amount > 1) {
                    player.equipment.equipped + (EquipmentSlot.AMMO to equippedAmmo.copy(amount = equippedAmmo.amount - 1))
                } else {
                    player.equipment.equipped - EquipmentSlot.AMMO
                }
                player = player.copy(equipment = player.equipment.copy(equipped = nextEquip))
                players[characterId] = player
                out.add(WorldSimulationEvent.CharacterUpdated(player))
            } else {
                val afterInv = player.inventory.removeByItemId(requiredAmmoId, 1)
                if (afterInv == null) {
                    out.add(
                        WorldSimulationEvent.FloatingTextEmitted(
                            mapId = mapId,
                            tileX = player.position.tileX,
                            tileY = player.position.tileY,
                            text = "Out of Ammo!",
                            category = "MISS_DODGE",
                            colorHex = "#94A3B8"
                        )
                    )
                    return out
                }
                ammoBonusDmg = items[requiredAmmoId]?.attackDamage ?: 0
                player = player.copy(inventory = afterInv)
                players[characterId] = player
                out.add(WorldSimulationEvent.CharacterUpdated(player))
            }
        }

        val attrs = player.effectiveAttributes(game, items)
        val critBp = (game.critChanceBp(attrs).toInt() + player.equipment.totalCritBonusBp(items, game.definition.gearRules) + com.morgana.domain.game.BuildBonuses.critChanceBpBonus(player, game.definition)).coerceIn(0, 10_000)
        val isCrit = rng.rollBasisPoints(critBp)
        val defaultDefender = game.definition.attributes.associate { it.id to it.base }
        val rawProjDamage = game.rangedDamage(
            attacker = attrs,
            defender = defaultDefender,
            weapon = (player.equipment.weaponBaseDamage(weaponStack, items, game.definition.gearRules) + player.equipment.rolledAttackDamage(items, game.definition.gearRules) + com.morgana.domain.game.BuildBonuses.attackDamageBonus(player, game.definition)).toLong(),
            ammo = ammoBonusDmg.toLong(),
            armor = 0L,
            crit = isCrit
        )
        val profMult = weaponProficiencyDamageMultiplierPercent(player, weaponDef.weaponType)
        val projDamage = (rawProjDamage * profMult / 100L).toInt().coerceAtLeast(1)
        val proj = MapProjectile(
            projectileId = nextId("proj"),
            sourceEntityId = player.id,
            isFromPlayer = true,
            mapId = mapId,
            currentTileX = player.position.tileX,
            currentTileY = player.position.tileY,
            direction = player.position.direction,
            remainingTiles = max(2, weaponDef.rangeTiles),
            spriteId = max(1, weaponDef.projectileSpriteId),
            damage = projDamage,
            weaponType = weaponDef.weaponType,
            ticksPerTile = 1,
            nextStepTick = currentTick + 1L
        )
        val list = mapProjectiles.getOrPut(mapId) { mutableListOf() }
        list.add(proj)
        out.add(WorldSimulationEvent.ProjectilesChanged(mapId, list.toList()))
        return out
    }

    // Melee / Staff attack on facing tile(s) up to weapon range
    val reach = max(1, weaponDef?.rangeTiles ?: 1)
    val attackerAttrs = player.effectiveAttributes(game, items)
    val weaponDamage = player.equipment.weaponBaseDamage(weaponStack, items, game.definition.gearRules) + player.equipment.rolledAttackDamage(items, game.definition.gearRules)

    for (step in 1..reach) {
        val targetTile = player.position.tileCoord.step(player.position.direction, step)
        val targetNpc = mapNpcs[mapId]?.firstOrNull {
            it.isAlive && npcOccupiesTile(it, targetTile.x, targetTile.y)
        }
        if (targetNpc != null) {
            val npcDef = npcs[targetNpc.npcId]
            if (npcDef != null && isHostileNpc(targetNpc)) {
                val critBp = (game.critChanceBp(attackerAttrs).toInt() + player.equipment.totalCritBonusBp(items, game.definition.gearRules) + com.morgana.domain.game.BuildBonuses.critChanceBpBonus(player, game.definition)).coerceIn(0, 10_000)
                val isCrit = rng.rollBasisPoints(critBp)
                val npcAttrs = game.definition.attributes.associate { a ->
                    a.id to (npcDef.attributes[a.id] ?: a.base)
                }
                val rawDmg = game.meleeDamage(
                    attacker = attackerAttrs,
                    defender = npcAttrs,
                    weapon = (weaponDamage + com.morgana.domain.game.BuildBonuses.attackDamageBonus(player, game.definition)).toLong(),
                    armor = 0L,
                    crit = isCrit
                )
                val profMult = weaponProficiencyDamageMultiplierPercent(player, weaponDef?.weaponType.orEmpty())
                val dmg = (rawDmg * profMult / 100L).toInt().coerceAtLeast(1)
                applyDamageToNpc(player, targetNpc, dmg, isCrit, out)
                if (weaponDef != null) {
                    registerWeaponHit(characterId, weaponDef.weaponType, out)
                }
                rollOffHandStrike(characterId, attackerAttrs, npcAttrs, 0L)?.let { offDmg ->
                    mapNpcs[mapId]?.firstOrNull { it.instanceId == targetNpc.instanceId && it.isAlive }?.let { stillAlive ->
                        applyDamageToNpc(players[characterId] ?: player, stillAlive, offDmg, false, out)
                    }
                }
                if (weaponDef?.animationId != null && weaponDef.animationId > 0) {
                    out.add(WorldSimulationEvent.AnimationTriggered(mapId, targetTile.x, targetTile.y, weaponDef.animationId))
                }
                return out
            }
        }

        // Check PvP target
        val targetPlayer = players.values.firstOrNull {
            it.id != player.id &&
                it.isAlive(game.lifeVitalId) && !it.isFlying &&
                it.position.mapId == mapId &&
                it.position.tileX == targetTile.x &&
                it.position.tileY == targetTile.y
        }
        if (targetPlayer != null) {
            if (!map.moral.pvpEnabled) {
                out.add(
                    WorldSimulationEvent.FloatingTextEmitted(
                        mapId = mapId,
                        tileX = targetTile.x,
                        tileY = targetTile.y,
                        text = "Safe Zone",
                        category = "MISS_DODGE",
                        colorHex = "#94A3B8"
                    )
                )
                return out
            }
            if (!canAttackPlayer(player, targetPlayer)) {
                out.add(
                    WorldSimulationEvent.FloatingTextEmitted(
                        mapId = mapId,
                        tileX = targetTile.x,
                        tileY = targetTile.y,
                        text = "${player.pkMode.label} Mode",
                        category = "MISS_DODGE",
                        colorHex = "#94A3B8"
                    )
                )
                return out
            }
            val isCrit = rng.rollBasisPoints(game.critChanceBp(attackerAttrs).toInt())
            val defAttrs = targetPlayer.effectiveAttributes(game, items)
            val defArmor = armorOf(targetPlayer)
            val rawDmg = game.meleeDamage(
                attacker = attackerAttrs,
                defender = defAttrs,
                weapon = weaponDamage.toLong(),
                armor = defArmor.toLong(),
                crit = isCrit
            )
            val profMult = weaponProficiencyDamageMultiplierPercent(player, weaponDef?.weaponType.orEmpty())
            val dmg = (rawDmg * profMult / 100L).toInt().coerceAtLeast(1)
            applyPvpDamage(player, targetPlayer, dmg, isCrit, out)
            if (weaponDef != null) {
                registerWeaponHit(characterId, weaponDef.weaponType, out)
            }
            rollOffHandStrike(characterId, attackerAttrs, defAttrs, defArmor.toLong())?.let { offDmg ->
                players[targetPlayer.id]?.takeIf { it.isAlive(game.lifeVitalId) }?.let { stillAlive ->
                    applyPvpDamage(players[characterId] ?: player, stillAlive, offDmg, false, out)
                }
            }
            return out
        }

        // A structure in reach (a wall, a totem): the blow lands on it when its kind can be attacked
        worldObjectAt(mapId, targetTile.x, targetTile.y)?.let { obj ->
            if (com.morgana.domain.systems.WorldStateSystem.strike(this, player, obj, com.morgana.domain.systems.WorldStateSystem.plainHitDamage(this, player), out)) {
                if (weaponDef != null) registerWeaponHit(characterId, weaponDef.weaponType, out)
                return out
            }
        }
    }

    // If facing a resource node, allow melee swing with tool/weapon to harvest it as well!
    val facingTile = player.position.tileCoord.step(player.position.direction)
    val facingAttr = map.getCell(facingTile)?.find<TileAttribute.ResourceNode>()
    if (facingAttr != null) {
        harvestResourceAt(player, facingTile, facingAttr.resourceId, out)
    }

    return out
}
