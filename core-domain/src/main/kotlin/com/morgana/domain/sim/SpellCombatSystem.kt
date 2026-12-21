package com.morgana.domain.sim

import com.morgana.domain.combat.actionCrit
import com.morgana.domain.combat.actionDefence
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


/** Spells, weapon proficiency, and ally/NPC spell application. */

internal fun WorldSimulation.playerCastSpellImpl(
    characterId: String,
    spellId: Int,
    targetEntityId: String? = null,
    targetTileX: Int = 0,
    targetTileY: Int = 0
): List<WorldSimulationEvent> {
    var caster = players[characterId] ?: return emptyList()
    if (!caster.isAlive(game.lifeVitalId)) return emptyList()
    if (caster.statusEffects.any { it.preventsActions } || actionBlocked(characterId, PlayerActivity.CAST)) return emptyList()

    val spell = spells[spellId] ?: return emptyList()
    if (spell.targetType == SpellTargetType.DIRECTIONAL_PROJECTILE && !modules.isEnabled(OptionalModule.PROJECTILES)) {
        return listOf(moduleDisabledNotice(caster, OptionalModule.PROJECTILES))
    }
    if (caster.level < spell.levelReq) {
        return listOf(tellPlayer(caster, "${spell.name} requires Lv ${spell.levelReq}.", "WARN"))
    }
    if (spell.classReqIds.isNotEmpty() && caster.classId !in spell.classReqIds) {
        return listOf(tellPlayer(caster, classRestrictionMessage(spell.name, spell.classReqIds), "WARN"))
    }
    spellRefusal(caster, spell)?.let { return listOf(tellPlayer(caster, it, "WARN")) }
    val equippedWeaponDef = caster.equipment.getActive(EquipmentSlot.WEAPON, game.definition.gearRules)?.let { items[it.itemId] }
    val equippedWeaponType = equippedWeaponDef?.weaponType.orEmpty()
    if (spell.weaponTypeReqs.isNotEmpty() && equippedWeaponType !in spell.weaponTypeReqs) {
        val wpTypes = game.definition.weaponProficiency?.weaponTypes?.associateBy { it.id }.orEmpty()
        val neededNames = spell.weaponTypeReqs.sorted().joinToString(" or ") { id ->
            wpTypes[id]?.name ?: id.replaceFirstChar { it.uppercase() }
        }
        return listOf(tellPlayer(caster, "${spell.name} requires a $neededNames equipped.", "WARN"))
    }
    if (spell.weaponProficiencyLevelReq > 0 && game.definition.weaponProficiency?.enabled == true) {
        if (equippedWeaponType.isBlank() || caster.weaponProficiencyLevel(equippedWeaponType) < spell.weaponProficiencyLevelReq) {
            return listOf(tellPlayer(caster, "${spell.name} requires weapon proficiency Lv ${spell.weaponProficiencyLevelReq}.", "WARN"))
        }
    }

    val readyTick = caster.spellCooldowns[spellId] ?: 0L
    if (currentTick < readyTick) return emptyList()
    if (caster.isCasting) return emptyList()

    val newVitals = caster.vitals.toMutableMap()
    for ((vitalId, cost) in spell.costs) {
        val cur = newVitals[vitalId] ?: return emptyList()
        if (cur.cur < cost) {
            return listOf(tellPlayer(caster, "Not enough ${vitalId.uppercase()} for ${spell.name}.", "WARN"))
        }
        newVitals[vitalId] = cur.copy(cur = cur.cur - cost)
    }

    if (spell.castTimeTicks > 0) {
        caster = caster.copy(
            vitals = newVitals,
            castingSpellId = spellId,
            castFinishTick = currentTick + spell.castTimeTicks,
            castTotalTicks = spell.castTimeTicks,
            castTargetEntityId = targetEntityId,
            castTargetTileX = targetTileX,
            castTargetTileY = targetTileY
        )
        players[characterId] = caster
        val out = mutableListOf<WorldSimulationEvent>()
        out.add(WorldSimulationEvent.SpellCastStarted(characterId, spellId, caster.position.mapId, spell.castTimeTicks))
        out.add(WorldSimulationEvent.CharacterUpdated(caster))
        return out
    }

    caster = caster.copy(
        vitals = newVitals,
        spellCooldowns = caster.spellCooldowns + (spellId to (currentTick + spell.cooldownTicks))
    )
    players[characterId] = caster

    val out = mutableListOf<WorldSimulationEvent>()
    out.add(WorldSimulationEvent.SpellCooldownStarted(characterId, spellId, spell.cooldownTicks))
    resolveSpellEffect(caster, spell, targetEntityId, targetTileX, targetTileY, out)
    out.add(WorldSimulationEvent.CharacterUpdated(players[characterId] ?: caster))
    return out
}

internal fun WorldSimulation.resolveSpellEffect(
    caster: CharacterState,
    spell: SpellDefinition,
    targetEntityId: String?,
    targetTileX: Int,
    targetTileY: Int,
    out: MutableList<WorldSimulationEvent>
) {
    var activeCaster = caster
    val characterId = activeCaster.id
    val mapId = activeCaster.position.mapId
    val casterAttrs = activeCaster.effectiveAttributes(game, items)
    out.add(WorldSimulationEvent.SpellCast(characterId, spell.id, mapId))

    val defaultTarget = game.definition.attributes.associate { it.id to it.base }

    when (spell.targetType) {
        SpellTargetType.WARP -> {
            val warped = warpedPlayer(activeCaster, spell.warpMapId, spell.warpX, spell.warpY, Direction.DOWN, out)
            if (warped != null) {
                val oldMap = activeCaster.position.mapId
                activeCaster = warped
                players[characterId] = activeCaster
                out.add(WorldSimulationEvent.PlayerMoved(activeCaster, oldMap, activeCaster.position.mapId))
                fireMapEntryEvents(characterId, out)
            }
        }
        SpellTargetType.SELF -> if (spell.revivePercent > 0) {
            val reach = max(1, spell.rangeTiles)
            val ghosts = players.values.filter {
                it.isGhost && it.id != activeCaster.id && it.position.mapId == mapId &&
                    it.position.tileCoord.chebyshevDistanceTo(activeCaster.position.tileCoord) <= reach
            }
            val ghost = ghosts.firstOrNull { it.id == targetEntityId }
                ?: ghosts.minWithOrNull(compareBy<CharacterState> { it.position.tileCoord.chebyshevDistanceTo(activeCaster.position.tileCoord) }.thenBy { it.id })
            if (ghost == null) out.add(tellPlayer(activeCaster, "There is no fallen player in range to revive.", "WARN"))
            else {
                reviveGhost(ghost, spell.revivePercent, out)
                out.add(tellPlayer(ghost, "${activeCaster.name} revived you.", "INFO"))
            }
        } else {
            if (spell.groupTarget) {
                // A group spell lands on the caster and every living party or guild ally within reach, in a fixed order.
                val reach = max(1, spell.rangeTiles)
                val lifeId = game.lifeVitalId
                val group = players.values.filter {
                    it.position.mapId == mapId && it.isAlive(lifeId) && isSupportAlly(activeCaster, it) &&
                        it.position.tileCoord.chebyshevDistanceTo(activeCaster.position.tileCoord) <= reach
                }.sortedBy { it.id }
                for (member in group) applySpellEffectToPlayer(activeCaster, players[member.id] ?: member, spell, casterAttrs, out)
            } else {
                val recipient = if (spell.allyTargetable) pickAllySpellTarget(activeCaster, spell, targetEntityId) else activeCaster
                applySpellEffectToPlayer(activeCaster, recipient, spell, casterAttrs, out)
            }
            activeCaster = players[characterId] ?: activeCaster
        }
        SpellTargetType.DIRECTIONAL_PROJECTILE -> {
            // Aim toward explicit target tile (or target entity) when provided, otherwise fire along current facing.
            val aimCoord = when {
                targetTileX > 0 || targetTileY > 0 -> com.morgana.domain.spatial.TileCoord(targetTileX, targetTileY)
                targetEntityId != null -> {
                    players[targetEntityId]?.takeIf { it.position.mapId == mapId }?.position?.tileCoord
                        ?: mapNpcs[mapId].orEmpty().firstOrNull { it.instanceId == targetEntityId && it.isAlive }?.tileCoord
                }
                else -> null
            }
            val aimDirection = if (aimCoord != null && aimCoord != activeCaster.position.tileCoord) {
                val dx = aimCoord.x - activeCaster.position.tileX
                val dy = aimCoord.y - activeCaster.position.tileY
                if (kotlin.math.abs(dx) >= kotlin.math.abs(dy)) {
                    if (dx >= 0) com.morgana.domain.spatial.Direction.RIGHT else com.morgana.domain.spatial.Direction.LEFT
                } else {
                    if (dy >= 0) com.morgana.domain.spatial.Direction.DOWN else com.morgana.domain.spatial.Direction.UP
                }
            } else {
                activeCaster.position.direction
            }
            val projPower = game.spellOutput(
                caster = casterAttrs,
                target = defaultTarget,
                basePower = spell.basePower.toLong(),
                scales = spell.scales,
                heals = false
            ).toInt().coerceAtLeast(1)
            val proj = MapProjectile(
                projectileId = nextId("spellproj"),
                sourceEntityId = activeCaster.id,
                isFromPlayer = true,
                mapId = mapId,
                currentTileX = activeCaster.position.tileX,
                currentTileY = activeCaster.position.tileY,
                direction = aimDirection,
                remainingTiles = max(2, spell.rangeTiles),
                spriteId = max(1, spell.projectileSpriteId),
                damage = projPower,
                spellId = spell.id,
                ticksPerTile = 1,
                nextStepTick = currentTick + 1L,
                pierce = spell.pierce
            )
            val list = mapProjectiles.getOrPut(mapId) { mutableListOf() }
            list.add(proj)
            out.add(WorldSimulationEvent.ProjectilesChanged(mapId, list.toList()))
        }
        SpellTargetType.SINGLE_TARGET -> {
            val reach = max(1, spell.rangeTiles)
            val findNearestEligible: () -> MapNpcInstance? = {
                val list = mapNpcs[mapId].orEmpty()
                list.firstOrNull {
                    it.isAlive && (spell.isHealing || isHostileNpc(it)) &&
                        (it.instanceId == targetEntityId || (targetTileX > 0 && targetTileY > 0 && it.tileX == targetTileX && it.tileY == targetTileY))
                } ?: list.firstOrNull {
                    val facing = activeCaster.position.tileCoord.step(activeCaster.position.direction)
                    it.isAlive && (spell.isHealing || isHostileNpc(it)) && it.tileX == facing.x && it.tileY == facing.y
                } ?: if (!spell.isHealing) {
                    list.filter { isHostileNpc(it) && it.tileCoord.chebyshevDistanceTo(activeCaster.position.tileCoord) <= reach }
                        .minWithOrNull(compareBy<MapNpcInstance> { it.tileCoord.chebyshevDistanceTo(activeCaster.position.tileCoord) }.thenBy { it.instanceId })
                } else null
            }

            var currentTarget = findNearestEligible()
            if (currentTarget != null) {
                val hits = spell.effectiveHitCount(activeCaster.spellLevel(spell.id))
                var landed = 0
                for (hitIdx in 0 until hits) {
                    val liveTarget = mapNpcs[mapId]?.firstOrNull { it.instanceId == currentTarget!!.instanceId && it.isAlive }
                        ?: if (!spell.isHealing) {
                            mapNpcs[mapId].orEmpty()
                                .filter { isHostileNpc(it) && it.tileCoord.chebyshevDistanceTo(activeCaster.position.tileCoord) <= reach }
                                .minWithOrNull(compareBy<MapNpcInstance> { it.tileCoord.chebyshevDistanceTo(activeCaster.position.tileCoord) }.thenBy { it.instanceId })
                        } else null
                    if (liveTarget == null) break
                    currentTarget = liveTarget
                    val outVal = computeSpellDamageToNpc(activeCaster, casterAttrs, liveTarget, spell)
                    applySpellToNpc(activeCaster, liveTarget, spell, outVal, out)
                    landed++
                }
                if (landed > 0) {
                    levelUpSpellOnUse(characterId, activeCaster, spell, out)
                    if (spell.baseDamagePercent > 0) {
                        val weaponType = activeCaster.equipment.getEquipped(EquipmentSlot.WEAPON)?.let { items[it.itemId]?.weaponType }.orEmpty()
                        if (weaponType.isNotBlank()) {
                            registerWeaponHit(characterId, weaponType, out)
                        }
                    }
                }
            } else if (spell.isHealing) {
                applySpellEffectToPlayer(activeCaster, activeCaster, spell, casterAttrs, out)
                activeCaster = players[characterId] ?: activeCaster
            }
        }
        SpellTargetType.AOE_SELF_CENTERED, SpellTargetType.AOE_TARGET_CENTERED -> {
            val allHostile = mapNpcs[mapId]?.filter { isHostileNpc(it) }.orEmpty()
            val center = when {
                spell.targetType == SpellTargetType.AOE_SELF_CENTERED -> activeCaster.position.tileCoord
                targetEntityId != null -> allHostile.firstOrNull { it.instanceId == targetEntityId }?.tileCoord
                    ?: activeCaster.position.tileCoord
                targetTileX > 0 || targetTileY > 0 -> TileCoord(targetTileX, targetTileY)
                else -> {
                    val reach = max(1, spell.rangeTiles)
                    allHostile
                        .filter { it.tileCoord.chebyshevDistanceTo(activeCaster.position.tileCoord) <= reach }
                        .minWithOrNull(compareBy<MapNpcInstance> { it.tileCoord.chebyshevDistanceTo(activeCaster.position.tileCoord) }.thenBy { it.instanceId })
                        ?.tileCoord ?: activeCaster.position.tileCoord
                }
            }

            val radius = max(1, spell.aoeRadiusTiles)
            val candidates = allHostile
                .filter { it.tileCoord.chebyshevDistanceTo(center) <= radius }
                .sortedWith(compareBy<MapNpcInstance> { it.tileCoord.chebyshevDistanceTo(center) }.thenBy { it.instanceId })
            val targets = if (spell.maxTargets > 0) candidates.take(spell.maxTargets) else candidates

            for (npcTarget in targets) {
                val outVal = computeSpellDamageToNpc(activeCaster, casterAttrs, npcTarget, spell)
                applySpellToNpc(activeCaster, npcTarget, spell, outVal, out)
            }
            if (targets.isEmpty() && spell.animationId > 0) {
                out.add(WorldSimulationEvent.AnimationTriggered(mapId, center.x, center.y, spell.animationId, casterEntityId = activeCaster.id, spellId = spell.id))
            }
            if (targets.isNotEmpty()) {
                levelUpSpellOnUse(characterId, activeCaster, spell, out)
                if (spell.baseDamagePercent > 0) {
                    val weaponType = activeCaster.equipment.getEquipped(EquipmentSlot.WEAPON)?.let { items[it.itemId]?.weaponType }.orEmpty()
                    if (weaponType.isNotBlank()) {
                        registerWeaponHit(characterId, weaponType, out)
                    }
                }
            }
        }
        SpellTargetType.GROUND_AOE -> {
            val map = maps[mapId]
            val casterTile = activeCaster.position.tileCoord
            val reach = max(1, spell.rangeTiles)
            val rawCenter = if (targetTileX > 0 || targetTileY > 0) {
                TileCoord(targetTileX, targetTileY)
            } else {
                val stepDist = minOf(reach, 3)
                TileCoord(casterTile.x + activeCaster.position.direction.dx * stepDist, casterTile.y + activeCaster.position.direction.dy * stepDist)
            }
            val clampedX = rawCenter.x.coerceIn(casterTile.x - reach, casterTile.x + reach)
            val clampedY = rawCenter.y.coerceIn(casterTile.y - reach, casterTile.y + reach)
            val center = if (map != null) {
                TileCoord(clampedX.coerceIn(0, (map.width - 1).coerceAtLeast(0)), clampedY.coerceIn(0, (map.height - 1).coerceAtLeast(0)))
            } else {
                TileCoord(clampedX, clampedY)
            }
            val radius = max(1, spell.aoeRadiusTiles)
            if (spell.isHealing) {
                val lifeId = game.lifeVitalId
                val allies = players.values
                    .filter { it.position.mapId == mapId && it.isAlive(lifeId) && isSupportAlly(activeCaster, it) && it.position.tileCoord.chebyshevDistanceTo(center) <= radius }
                    .sortedBy { it.id }
                val recipients = if (spell.maxTargets > 0) allies.take(spell.maxTargets) else allies
                for (member in recipients) {
                    applySpellEffectToPlayer(activeCaster, players[member.id] ?: member, spell, casterAttrs, out)
                }
                if (recipients.isEmpty() && spell.animationId > 0) {
                    out.add(WorldSimulationEvent.AnimationTriggered(mapId, center.x, center.y, spell.animationId, casterEntityId = activeCaster.id, spellId = spell.id))
                }
                if (recipients.isNotEmpty()) {
                    levelUpSpellOnUse(characterId, activeCaster, spell, out)
                }
            } else {
                val allHostile = mapNpcs[mapId]?.filter { isHostileNpc(it) }.orEmpty()
                val candidates = allHostile
                    .filter { it.tileCoord.chebyshevDistanceTo(center) <= radius }
                    .sortedWith(compareBy<MapNpcInstance> { it.tileCoord.chebyshevDistanceTo(center) }.thenBy { it.instanceId })
                val targets = if (spell.maxTargets > 0) candidates.take(spell.maxTargets) else candidates
                for (npcTarget in targets) {
                    val outVal = computeSpellDamageToNpc(activeCaster, casterAttrs, npcTarget, spell)
                    applySpellToNpc(activeCaster, npcTarget, spell, outVal, out)
                }
                if (targets.isEmpty() && spell.animationId > 0) {
                    out.add(WorldSimulationEvent.AnimationTriggered(mapId, center.x, center.y, spell.animationId, casterEntityId = activeCaster.id, spellId = spell.id))
                }
                if (targets.isNotEmpty()) {
                    levelUpSpellOnUse(characterId, activeCaster, spell, out)
                    if (spell.baseDamagePercent > 0) {
                        val weaponType = activeCaster.equipment.getEquipped(EquipmentSlot.WEAPON)?.let { items[it.itemId]?.weaponType }.orEmpty()
                        if (weaponType.isNotBlank()) {
                            registerWeaponHit(characterId, weaponType, out)
                        }
                    }
                }
            }
        }
    }
}

internal fun WorldSimulation.computeSpellDamageToNpc(
    caster: CharacterState,
    casterAttrs: Map<String, Int>,
    npcTarget: MapNpcInstance,
    spell: SpellDefinition
): Int {
    val npcDef = npcs[npcTarget.npcId]
    val npcAttrs = game.definition.attributes.associate { a ->
        a.id to (npcDef?.attributes?.get(a.id) ?: a.base)
    }
    if (spell.baseDamagePercent > 0) {
        val spellLv = caster.spellLevel(spell.id)
        val casterWeapon = caster.equipment.getActive(EquipmentSlot.WEAPON, game.definition.gearRules)
        val weaponDef = casterWeapon?.let { items[it.itemId] }
        val weaponDamage = (caster.equipment.weaponBaseDamage(casterWeapon, items, game.definition.gearRules) + caster.equipment.rolledAttackDamage(items, game.definition.gearRules)).toLong()
        val ammoDmg = (weaponDef?.requiredAmmoItemId?.takeIf { it > 0 }?.let { items[it]?.attackDamage } ?: 0).toLong()
        val pct = (spell.baseDamagePercent + (spellLv - 1) * spell.baseDamagePercentPerLevel).coerceAtLeast(1)
        val baseDmg = if (weaponDef?.weaponStyle == WeaponStyle.RANGED_BOW) {
            game.rangedDamage(
                attacker = casterAttrs,
                defender = npcAttrs,
                weapon = weaponDamage,
                ammo = ammoDmg,
                armor = 0L,
                crit = false
            )
        } else {
            game.meleeDamage(
                attacker = casterAttrs,
                defender = npcAttrs,
                weapon = weaponDamage,
                armor = 0L,
                crit = false
            )
        }
        val profMult = weaponProficiencyDamageMultiplierPercent(caster, weaponDef?.weaponType.orEmpty())
        return (baseDmg * pct * profMult / 10_000L).toInt().coerceAtLeast(1)
    }
    val baseOut = game.spellOutput(
        caster = casterAttrs,
        target = npcAttrs,
        basePower = spell.basePower.toLong(),
        scales = spell.scales,
        heals = spell.isHealing
    )
    val spellLv = caster.spellLevel(spell.id)
    val lvMult = 100L + (spellLv - 1).coerceAtLeast(0) * spell.powerPercentPerLevel
    return (baseOut * lvMult / 100L).toInt().coerceAtLeast(1)
}

internal fun WorldSimulation.levelUpSpellOnUse(
    characterId: String,
    fallbackCaster: CharacterState,
    spell: SpellDefinition,
    out: MutableList<WorldSimulationEvent>
) {
    val spellLv = fallbackCaster.spellLevel(spell.id)
    if ((spell.baseDamagePercentPerLevel <= 0 && spell.powerPercentPerLevel <= 0 && spell.maxHitCount <= spell.hitCount) || spell.castsPerLevel <= 0 || spellLv >= spell.maxSpellLevel) return
    val latestCaster = players[characterId] ?: fallbackCaster
    val nextUses = (latestCaster.spellUses[spell.id] ?: 0) + 1
    val needed = max(1, spell.castsPerLevel) * spellLv
    val updatedCaster = if (nextUses >= needed) {
        val newLv = spellLv + 1
        out.add(tellPlayer(latestCaster, "${spell.name} leveled up to Lv $newLv!", "GOOD"))
        latestCaster.copy(
            spellLevels = latestCaster.spellLevels + (spell.id to newLv),
            spellUses = latestCaster.spellUses + (spell.id to 0)
        )
    } else {
        latestCaster.copy(spellUses = latestCaster.spellUses + (spell.id to nextUses))
    }
    players[characterId] = updatedCaster
    out.add(WorldSimulationEvent.CharacterUpdated(updatedCaster))
}

internal fun WorldSimulation.weaponProficiencyDamageMultiplierPercent(
    player: CharacterState,
    weaponType: String
): Int {
    val cfg = game.definition.weaponProficiency ?: return 100
    if (!cfg.enabled || weaponType.isBlank()) return 100
    val lv = player.weaponProficiencyLevel(weaponType).coerceAtMost(cfg.maxLevel)
    return 100 + cfg.bonusPermille(lv) / 10
}

/** One landed weapon hit: wears the weapon (when `durability` is configured), then advances weapon proficiency. */
internal fun WorldSimulation.registerWeaponHit(
    characterId: String,
    weaponType: String,
    out: MutableList<WorldSimulationEvent>
) {
    afterAttack(characterId, out)
    awardWeaponProficiencyHit(characterId, weaponType, out)
}

internal fun WorldSimulation.awardWeaponProficiencyHit(
    characterId: String,
    weaponType: String,
    out: MutableList<WorldSimulationEvent>
) {
    val cfg = game.definition.weaponProficiency ?: return
    if (!cfg.enabled || weaponType.isBlank()) return
    val player = players[characterId] ?: return
    val curLv = player.weaponProficiencyLevel(weaponType)
    if (curLv >= cfg.maxLevel) return
    val needed = cfg.toNext(curLv)
    val nextHits = player.weaponProficiencyHitsFor(weaponType) + 1
    val typeName = cfg.weaponTypes.firstOrNull { it.id == weaponType }?.name
        ?: weaponType.replaceFirstChar { it.uppercase() }
    val updated = if (nextHits >= needed) {
        val newLv = curLv + 1
        out.add(tellPlayer(player, "$typeName Proficiency leveled up to Lv $newLv!", "GOOD"))
        out.add(
            WorldSimulationEvent.FloatingTextEmitted(
                mapId = player.position.mapId,
                tileX = player.position.tileX,
                tileY = player.position.tileY,
                text = "$typeName Lv.$newLv!",
                category = "XP",
                colorHex = "#FBBF24"
            )
        )
        player.copy(
            weaponProficiencyLevels = player.weaponProficiencyLevels + (weaponType to newLv),
            weaponProficiencyHits = player.weaponProficiencyHits + (weaponType to 0)
        )
    } else {
        player.copy(
            weaponProficiencyHits = player.weaponProficiencyHits + (weaponType to nextHits)
        )
    }
    players[characterId] = updated
    out.add(WorldSimulationEvent.CharacterUpdated(updated))
}

/** True when [other] shares the caster's party or guild (the caster counts as their own ally). */
internal fun WorldSimulation.isSupportAlly(caster: CharacterState, other: CharacterState): Boolean =
    other.id == caster.id ||
        (caster.partyId != null && caster.partyId == other.partyId) ||
        (caster.guildId != null && caster.guildId == other.guildId)

/**
 * Chooses who an [SpellDefinition.allyTargetable] support spell lands on: the explicit target when it
 * is a living ally in range, else (healing only) the most wounded living ally in range, else the caster.
 */
internal fun WorldSimulation.pickAllySpellTarget(
    caster: CharacterState,
    spell: SpellDefinition,
    targetEntityId: String?
): CharacterState {
    val lifeId = game.lifeVitalId
    val reach = max(1, spell.rangeTiles)
    val inRange = players.values.filter {
        it.position.mapId == caster.position.mapId && it.isAlive(lifeId) && isSupportAlly(caster, it) &&
            it.position.tileCoord.chebyshevDistanceTo(caster.position.tileCoord) <= reach
    }
    inRange.firstOrNull { it.id == targetEntityId }?.let { return it }
    if (spell.cleanses) {
        // A cleanse with no named target goes to the ally carrying the most harmful statuses.
        return inRange.filter { c -> c.statusEffects.any { it.type.isNegative } }
            .sortedWith(compareByDescending<CharacterState> { c -> c.statusEffects.count { it.type.isNegative } }.thenBy { it.id })
            .firstOrNull() ?: caster
    }
    if (!spell.isHealing) return caster
    fun missing(c: CharacterState): Double {
        val v = c.vitals[lifeId] ?: return 0.0
        return if (v.max <= 0) 0.0 else 1.0 - v.cur.toDouble() / v.max
    }
    return inRange.filter { missing(it) > 0.0 }
        .sortedWith(compareByDescending<CharacterState> { missing(it) }.thenBy { it.id })
        .firstOrNull() ?: caster
}

internal fun WorldSimulation.applySpellEffectToPlayer(
    caster: CharacterState,
    target: CharacterState,
    spell: SpellDefinition,
    casterAttrs: Map<String, Int>,
    out: MutableList<WorldSimulationEvent>
) {
    var updated = target
    val targetAttrs = target.effectiveAttributes(game, items)
    val power = game.spellOutput(
        caster = casterAttrs,
        target = targetAttrs,
        basePower = spell.basePower.toLong(),
        scales = spell.scales,
        heals = spell.isHealing
    ).toInt().coerceAtLeast(1).let { raw ->
        if (spell.isHealing) com.morgana.domain.game.ClassPassive.scale(raw, game.definition.passiveOf(caster.classId).healingPercent).coerceAtLeast(1) else raw
    }
    if (spell.isHealing && power > 0) {
        val lifeId = game.lifeVitalId
        val curLife = updated.vitals[lifeId]
        if (curLife != null) {
            val before = curLife.cur
            updated = updated.copy(vitals = updated.vitals + (lifeId to curLife.heal(power)))
            afterHealed(caster, target, (updated.vitals.getValue(lifeId).cur - before).coerceAtLeast(0))
        }
        out.add(
            WorldSimulationEvent.FloatingTextEmitted(
                mapId = updated.position.mapId,
                tileX = updated.position.tileX,
                tileY = updated.position.tileY,
                text = "+$power",
                category = "HEAL",
                colorHex = "#22C55E"
            )
        )
    }
    if (spell.cleanses && updated.statusEffects.any { it.type.isNegative }) {
        updated = updated.copy(statusEffects = updated.statusEffects.filterNot { it.type.isNegative })
        out.add(
            WorldSimulationEvent.FloatingTextEmitted(
                mapId = updated.position.mapId,
                tileX = updated.position.tileX,
                tileY = updated.position.tileY,
                text = "Cleansed",
                category = "HEAL",
                colorHex = "#38BDF8"
            )
        )
    }
    if (spell.statusEffectType != null && spell.statusDurationTicks > 0) {
        val mod = when (spell.statusEffectType) {
            StatusEffectType.STAT_BUFF -> game.definition.attributes.associate { it.id to spell.statusMagnitude }
            StatusEffectType.STAT_DEBUFF -> game.definition.attributes.associate { it.id to -spell.statusMagnitude }
            else -> emptyMap()
        }
        val effect = ActiveStatusEffect(
            id = "spell-${spell.id}",
            type = spell.statusEffectType,
            sourceEntityId = caster.id,
            magnitude = spell.statusMagnitude,
            attributeModifiers = mod,
            remainingTicks = spell.statusDurationTicks
        )
        val filtered = updated.statusEffects.filterNot { it.id == effect.id } + effect
        updated = updated.copy(statusEffects = filtered)
    }
    if (spell.animationId > 0) {
        out.add(
            WorldSimulationEvent.AnimationTriggered(
                mapId = updated.position.mapId,
                tileX = updated.position.tileX,
                tileY = updated.position.tileY,
                animationId = spell.animationId,
                casterEntityId = caster.id,
                spellId = spell.id
            )
        )
    }
    players[updated.id] = updated
}

internal fun WorldSimulation.applySpellToNpc(
    caster: CharacterState,
    npcTarget: MapNpcInstance,
    spell: SpellDefinition,
    amount: Int,
    out: MutableList<WorldSimulationEvent>
) {
    val list = mapNpcs[npcTarget.mapId] ?: return
    val idx = list.indexOfFirst { it.instanceId == npcTarget.instanceId }
    if (idx < 0) return
    var currentNpc = list[idx]

    if (spell.statusEffectType != null && spell.statusDurationTicks > 0) {
        val eff = ActiveStatusEffect(
            id = "spell-${spell.id}",
            type = spell.statusEffectType,
            sourceEntityId = caster.id,
            magnitude = spell.statusMagnitude,
            remainingTicks = spell.statusDurationTicks
        )
        currentNpc = currentNpc.copy(
            statusEffects = currentNpc.statusEffects.filterNot { it.id == eff.id } + eff
        )
        list[idx] = currentNpc
    }
    if (spell.animationId > 0) {
        out.add(WorldSimulationEvent.AnimationTriggered(currentNpc.mapId, currentNpc.tileX, currentNpc.tileY, spell.animationId, casterEntityId = caster.id, spellId = spell.id))
    }
    applyDamageToNpc(caster, currentNpc, amount, isCrit = false, out = out)
}

internal val FRIENDLY_NPC_BEHAVIORS = setOf(
    NpcBehavior.SHOPKEEPER, NpcBehavior.BANKER, NpcBehavior.GUILD_BANKER, NpcBehavior.QUEST_GIVER, NpcBehavior.FRIENDLY_ROAM
)
