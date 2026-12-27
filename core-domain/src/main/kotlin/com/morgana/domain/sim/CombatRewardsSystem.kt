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


/** Damage resolution, NPC kills, health orbs, XP, and rested XP. */

internal fun WorldSimulation.isHostileNpc(npc: MapNpcInstance): Boolean {
    val def = npcs[npc.npcId] ?: return false
    return npc.isAlive && def.behavior !in FRIENDLY_NPC_BEHAVIORS
}

internal fun WorldSimulation.applyDamageToNpc(
    attacker: CharacterState,
    npc: MapNpcInstance,
    rawDamage: Int,
    isCrit: Boolean,
    out: MutableList<WorldSimulationEvent>
) {
    val npcDef = npcs[npc.npcId] ?: return
    if (!isHostileNpc(npc)) return
    val baseDamage = withClassDamage(attacker, rawDamage)
    val damage = if (game.definition.combat.levelGapDamageScaling) {
        val effLevel = (rolledVariant(npc)?.effectiveLevel(npcDef.level) ?: npcDef.level) + npcLevelShift(npc)
        LevelOffsetRules.scalePlayerDamageToNpc(baseDamage, attacker.level, effLevel)
    } else baseDamage
    val list = mapNpcs[npc.mapId] ?: return
    val idx = list.indexOfFirst { it.instanceId == npc.instanceId }
    if (idx < 0) return

    if (hitOnNpcTakenOver(attacker, npc, npcDef, damage, out)) return

    // Life leech from rolled gear affixes and boons
    if (damage > 0) {
        val leechPct = attacker.equipment.totalLifeLeechPercent(items, game.definition.gearRules) + com.morgana.domain.game.BuildBonuses.lifeLeechPercentBonus(attacker, game.definition)
        if (leechPct > 0) {
            val liveAttacker = players[attacker.id] ?: attacker
            val lifeId = game.lifeVitalId
            val life = liveAttacker.vitals[lifeId]
            if (life != null && life.cur > 0 && life.cur < life.max) {
                val heal = (damage * leechPct / 100).coerceAtLeast(1)
                val healed = liveAttacker.copy(vitals = liveAttacker.vitals + (lifeId to life.heal(heal)))
                players[healed.id] = healed
                out.add(WorldSimulationEvent.CharacterUpdated(healed))
                out.add(WorldSimulationEvent.FloatingTextEmitted(healed.position.mapId, healed.position.tileX, healed.position.tileY, "+$heal", "HEAL", "#22C55E"))
            }
        }
    }
    val lifeId = game.lifeVitalId
    val curLife = npc.vitals[lifeId]?.cur ?: 0
    val newLife = (curLife - damage).coerceAtLeast(0)
    val updatedVitals = npc.vitals + (lifeId to (npc.vitals[lifeId]?.copy(cur = newLife) ?: VitalState(newLife, newLife)))
    // A system may record the hit (a threat table keeps the monster on its target until someone out-threatens them); otherwise it turns on the attacker.
    var updatedNpc = monsterHit(npc.copy(vitals = updatedVitals), attacker, damage)
        ?: npc.copy(vitals = updatedVitals, targetEntityId = attacker.id)

    out.add(
        WorldSimulationEvent.FloatingTextEmitted(
            mapId = npc.mapId,
            tileX = npc.tileX,
            tileY = npc.tileY,
            text = if (isCrit) "-$damage!" else "-$damage",
            category = if (isCrit) "CRIT_DAMAGE" else "DAMAGE",
            colorHex = if (isCrit) "#F97316" else "#EF4444"
        )
    )

    if (!updatedNpc.isAlive(lifeId)) {
        updatedNpc = handleNpcKilled(updatedNpc, npcDef, attacker, out)
    }
    list[idx] = updatedNpc
    out.add(WorldSimulationEvent.NpcUpdated(updatedNpc))
}

/** A slain monster may drop health orbs (a rare or special variant always drops three) where it fell. */
internal fun WorldSimulation.dropHealthOrbs(npc: MapNpcInstance, special: Boolean, out: MutableList<WorldSimulationEvent>) {
    val t = game.definition.gameplayTuning
    if (t.healthOrbChancePercent <= 0 || t.healthOrbHealPercent <= 0) return
    val count = if (special) 3 else if (rng.nextInt(100) < t.healthOrbChancePercent) 1 else 0
    if (count == 0) return
    val ts = maps[npc.mapId]?.tileSize ?: 32
    val list = healthOrbs.getOrPut(npc.mapId) { mutableListOf() }
    repeat(count) {
        list.add(
            com.morgana.domain.entity.HealthOrb(
                id = nextId("orb"), x = npc.bodyX(ts) + ts / 2f + (rng.nextInt(41) - 20), y = npc.bodyY(ts) + ts / 2f + (rng.nextInt(41) - 20),
                expiresAt = currentTick + t.healthOrbLifeTicks, healPercent = t.healthOrbHealPercent
            )
        )
    }
    out.add(WorldSimulationEvent.OrbsChanged(npc.mapId, list.toList()))
}

/** Orbs fade, drift towards a hurt player nearby and heal them when reached. */
internal fun WorldSimulation.tickHealthOrbs(out: MutableList<WorldSimulationEvent>) {
    for ((mapId, list) in healthOrbs) {
        if (list.isEmpty()) continue
        val lifeId = game.lifeVitalId
        var changed = false
        val iter = list.listIterator()
        while (iter.hasNext()) {
            val orb = iter.next()
            if (currentTick >= orb.expiresAt) { iter.remove(); changed = true; continue }
            val ts = maps[mapId]?.tileSize ?: 32
            // Only a player who is hurt picks an orb up (or draws it in); a healthy one walks over it and leaves it.
            // A hurt player on this map, or just across a border (their position shifted into this map's pixels for the distance only).
            fun shifted(p: com.morgana.domain.entity.CharacterState): Pair<Float, Float> {
                val s = pixelShiftToMap(p, mapId) ?: (0f to 0f)
                return p.position.pixelX + s.first + ts / 2f to p.position.pixelY + s.second + ts / 2f
            }
            val hurt = players.values.filter { p ->
                isOnOrNearMap(p, mapId) && p.isAlive(lifeId) && (p.vitals[lifeId]?.let { it.cur < it.max } ?: false)
            }.minByOrNull { p -> shifted(p).let { kotlin.math.hypot((it.first - orb.x).toDouble(), (it.second - orb.y).toDouble()) } } ?: continue
            val dx = shifted(hurt).first - orb.x
            val dy = shifted(hurt).second - orb.y
            val dist = kotlin.math.hypot(dx.toDouble(), dy.toDouble()).toFloat()
            if (dist <= 24f) {
                val life = hurt.vitals[lifeId] ?: continue
                val amount = (life.max * orb.healPercent / 100).coerceAtLeast(1)
                val healed = hurt.copy(vitals = hurt.vitals + (lifeId to life.heal(amount)))
                players[healed.id] = healed
                out.add(WorldSimulationEvent.FloatingTextEmitted(mapId, hurt.position.tileX, hurt.position.tileY, "+$amount", "HEAL", "#22C55E"))
                out.add(WorldSimulationEvent.CharacterUpdated(healed))
                iter.remove()
                changed = true
            } else if (dist <= 110f) {
                iter.set(orb.copy(x = orb.x + dx / dist * 6f, y = orb.y + dy / dist * 6f))
                changed = true
            }
        }
        if (changed) out.add(WorldSimulationEvent.OrbsChanged(mapId, list.toList()))
    }
}

internal fun WorldSimulation.handleNpcKilled(
    npc: MapNpcInstance,
    npcDef: NpcDefinition,
    killedBy: CharacterState?,
    out: MutableList<WorldSimulationEvent>
): MapNpcInstance {
    val map = maps[npc.mapId]
    // A boss with a lockout rewards only the players on the map who are not already saved to it.
    val lockout = monsterKillLockout(npcDef)
    val worldNow = effectiveWorldTick()
    val fighters = if (lockout > 0) players.values.filter { isOnOrNearMap(it, npc.mapId) } else emptyList()
    val unsaved = fighters.filter { (it.encounterLockouts[npcDef.id] ?: 0L) <= worldNow }
    val killer = if (lockout > 0) (killedBy?.takeIf { k -> unsaved.any { it.id == k.id } } ?: unsaved.firstOrNull()) else killedBy
    val slotRespawn = map?.npcSpawns?.firstOrNull { it.slotIndex == npc.spawnSlotIndex }?.respawnTicks ?: game.definition.combat.defaultNpcRespawnTicks
    val lifeId = game.lifeVitalId
    val deadVitals = npc.vitals + (lifeId to (npc.vitals[lifeId]?.copy(cur = 0) ?: VitalState(0, 0)))
    val deadNpc = npc.copy(
        vitals = deadVitals,
        targetEntityId = null,
        threat = emptyMap(),
        statusEffects = emptyList(),
        // A spawn with respawnTicks 0 never comes back (generated dungeon floors), nor does a Guild War gate until the war starts or ends; otherwise at least one tick later.
        respawnAtTick = if (slotRespawn <= 0 || npc.spawnSlotIndex < 0 || npcDef.guildWarRole == "GATE") 0L else currentTick + max(1, slotRespawn)
    )

    val variant = npcVariant(npc)
    val rolled = rolledVariant(npc)
    val effectiveNpcLevel = (rolled?.effectiveLevel(npcDef.level) ?: npcDef.level) + npcLevelShift(npc)
    dropHealthOrbs(npc, rolled != null, out)

    // Roll loot drops
    val groundList = mapGroundItems.getOrPut(npc.mapId) { mutableListOf() }
    var droppedAny = false
    val playedDropSounds = mutableSetOf<String>()
    val broadcastDropIds = mutableSetOf<Int>()
    val dropPasses = if (lockout > 0 && killer == null) 0 else 1 + (variant?.bonusDropRolls ?: 0).coerceAtLeast(0)
    // Magic find on the killer's gear raises every drop chance by that percent (none: the multiplier, and every roll, stay as they were).
    val magicFind = killer?.equipment?.totalMagicFindPercent(items, game.definition.gearRules) ?: 0
    val dropRateMult = ((variant?.dropRatePercent ?: 100) * (100 + magicFind) / 100).coerceAtLeast(1)
    repeat(dropPasses) {
        for (drop in npcDef.drops) {
            // Whole basis points keep the original roll (so older replays are unchanged); only per-million drops use the finer one.
            val hit = if (drop.chancePerMillion > 0) rng.rollPerMillion(drop.chancePerMillion.toLong() * dropRateMult / 100L)
            else rng.rollBasisPoints(((drop.chanceBasisPoints.toLong() * dropRateMult) / 100L).toInt().coerceIn(0, 10_000))
            if (hit) {
                val qty = rng.nextIntInclusive(drop.minAmount, drop.maxAmount)
                if (qty > 0) {
                    fun lay(stack: ItemStack) = groundList.add(
                        MapGroundItem(
                            instanceId = nextId("item"),
                            mapId = npc.mapId,
                            tileX = npc.tileX,
                            tileY = npc.tileY,
                            stack = stack,
                            ownerCharacterId = killer?.id,
                            ownerProtectedUntilTick = currentTick + game.definition.combat.lootOwnerProtectionTicks,
                            despawnAtTick = currentTick + game.definition.combat.groundItemDespawnTicks
                        )
                    )
                    val dropDef = items[drop.itemId]
                    val loot = game.definition.loot
                    if (dropDef != null && loot != null && ItemRoller.canRoll(dropDef)) {
                        // Gear in a game with loot rules: each piece rolls its own rarity and affixes at the monster's level.
                        val maxSockets = game.definition.gearUpgrade?.takeIf { it.enabled }?.maxSockets ?: 0
                        repeat(qty) {
                            val rolled = ItemRoller.roll(dropDef, effectiveNpcLevel, loot, rng)
                            val rolledSockets = ItemRoller.rollDropSockets(rolled, loot, maxSockets, rng)
                            lay(ItemStack(drop.itemId, 1, rolls = rolled, sockets = dropDef.freshSockets().ifEmpty { rolledSockets }))
                        }
                    } else {
                        lay(ItemStack(drop.itemId, qty, sockets = if (qty == 1) dropDef?.freshSockets().orEmpty() else emptyList()))
                    }
                    if (dropDef != null) {
                        if (dropDef.dropSoundId.isNotBlank() && playedDropSounds.add(dropDef.dropSoundId)) {
                            out.add(WorldSimulationEvent.SoundPlayed(killer?.id.orEmpty(), npc.mapId, dropDef.dropSoundId))
                        }
                        if (dropDef.broadcastOnDrop && broadcastDropIds.add(dropDef.id)) {
                            val finder = killer?.name ?: "An adventurer"
                            val mapLabel = map?.name ?: "Map #${npc.mapId}"
                            out.add(
                                WorldSimulationEvent.ChatEmitted(
                                    channel = "BROADCAST",
                                    mapId = 0,
                                    senderId = "SYSTEM",
                                    senderName = "SYSTEM",
                                    targetCharacterId = null,
                                    message = "$finder found a ${dropDef.name} in $mapLabel (${npc.tileX}, ${npc.tileY})!",
                                    showOverheadBubble = false,
                                    colorHex = "#FBBF24"
                                )
                            )
                        }
                    }
                    droppedAny = true
                }
            }
        }
    }
    if (droppedAny) {
        out.add(WorldSimulationEvent.GroundItemsChanged(npc.mapId, groundList.toList()))
    }

    // Award XP (shared across party if killer is in an active party on the same map)
    if (killer != null) {
        val xpReward = ((npcDef.xpReward * (variant?.xpPercent ?: 100)) / 100L).coerceAtLeast(1L)
        awardPartyOrSoloExperience(killer, xpReward, out, npcLevel = effectiveNpcLevel)
        notifyKillReward(killer, xpReward, out)
        chargeXpGauge(killer.id)
        advanceQuestProgress(killer.id, QuestObjectiveType.KILL_NPC, npcDef.id, 1, out)
        if (game.definition.bestiary?.enabled == true) {
            players[killer.id]?.let { live ->
                val counted = live.copy(bestiary = live.bestiary + (npcDef.id to (live.bestiary[npcDef.id] ?: 0) + 1))
                players[live.id] = counted
                out.add(WorldSimulationEvent.CharacterUpdated(counted))
            }
        }
    }

    if (lockout > 0) {
        for (p in unsaved) {
            val live = players[p.id] ?: continue
            val saved = live.copy(encounterLockouts = live.encounterLockouts + (npcDef.id to worldNow + lockout))
            players[p.id] = saved
            out.add(WorldSimulationEvent.CharacterUpdated(saved))
            out.add(tellPlayer(saved, "You are now saved to ${npcDef.name} and cannot be rewarded by it again until the lockout ends.", "INFO"))
        }
        for (p in fighters - unsaved.toSet()) out.add(tellPlayer(p, "You are saved to ${npcDef.name}: no rewards this time.", "WARNING"))
    }
    out.add(WorldSimulationEvent.NpcKilled(npc.instanceId, npc.npcId, npc.mapId, killer?.id))
    if (killer != null) {
        fireCommonEvents(killer.id, CommonEventTrigger.ON_KILL_NPC, out) { it == npcDef.id.toString() }
    }

    return deadNpc
}

internal fun WorldSimulation.awardPartyOrSoloExperience(
    earner: CharacterState,
    baseXp: Long,
    out: MutableList<WorldSimulationEvent>,
    npcLevel: Int? = null
) {
    if (baseXp <= 0L) return
    val scaleByLevel = game.definition.combat.levelOffsetXpScaling && npcLevel != null
    val party = if (modules.isEnabled(OptionalModule.PARTIES)) earner.partyId?.let { parties[it] } else null
    val sameMapMembers = party?.memberCharacterIds
        ?.mapNotNull { players[it] }
        ?.filter { it.isAlive(game.lifeVitalId) && isOnOrNearMap(it, earner.position.mapId) }
        .orEmpty()

    if (party != null && party.shareXp && sameMapMembers.size > 1) {
        val bonusTotal = baseXp * (100 + game.definition.combat.partyXpBonusPercent) / 100
        val splitXp = max(1L, bonusTotal / sameMapMembers.size)
        for (member in sameMapMembers) {
            val xp = if (scaleByLevel) LevelOffsetRules.scaleXp(splitXp, member.level, npcLevel!!) else splitXp
            grantXpToCharacter(member.id, withRestedXp(member.id, withGemXpBonus(member, xp), out), out)
        }
    } else {
        val xp = if (scaleByLevel) LevelOffsetRules.scaleXp(baseXp, earner.level, npcLevel!!) else baseXp
        grantXpToCharacter(earner.id, withRestedXp(earner.id, withGemXpBonus(earner, xp), out), out)
    }
}

/** [xp] plus the percent bonuses from the gems socketed into [player]'s worn gear and from their guild's level. */
internal fun WorldSimulation.withGemXpBonus(player: CharacterState, xp: Long): Long {
    val live = players[player.id] ?: player
    val pct = live.equipment.totalGemXpPercent(items, game.definition.gearRules) +
        (guildLevelPerks(live)?.xpPercent ?: 0)
    return if (pct <= 0) xp else xp * (100 + pct) / 100
}

/**
 * [xp] from a kill plus the rested and catch-up bonuses (see `RestedDefinition`); spends the rested pool by the bonus it paid.
 * Nothing changes without a `rested` section or at the level cap.
 */
internal fun WorldSimulation.withRestedXp(characterId: String, xp: Long, out: MutableList<WorldSimulationEvent>): Long {
    val cfg = game.definition.rested?.takeIf { it.enabled } ?: return xp
    val player = players[characterId] ?: return xp
    if (player.level >= game.definition.progression.maxLevel) return xp
    var bonus = 0L
    if (cfg.catchUpBelowLevel > 0 && cfg.catchUpPercent > 0 && player.level < cfg.catchUpBelowLevel) {
        bonus += xp * cfg.catchUpPercent / 100
    }
    var pool = player.restedXp
    if (pool > 0 && cfg.bonusPercent > 0) {
        val rested = minOf(pool, xp * cfg.bonusPercent / 100)
        bonus += rested
        pool -= rested
        if (pool != player.restedXp) {
            val updated = player.copy(restedXp = pool)
            players[characterId] = updated
            if (pool == 0L) out.add(tellPlayer(updated, "You are no longer rested.", "INFO"))
        }
    }
    return xp + bonus
}

/** Adds the rested XP earned while [character] was away (see `RestedDefinition`); the pool never exceeds its cap. */
internal fun WorldSimulation.withRestedPoolFromAbsence(character: CharacterState): CharacterState {
    val cfg = game.definition.rested?.takeIf { it.enabled } ?: return character
    val now = effectiveWorldTick()
    val seen = character.lastSeenWorldTick
    if (seen <= 0L || now <= seen) return character.copy(lastSeenWorldTick = now)
    val needed = game.xpToNext(character) ?: return character.copy(lastSeenWorldTick = now)
    val cap = needed * cfg.poolCapPercent / 100
    val earned = needed * cfg.poolPercentPerOfflineHour * (now - seen) / (100L * TICKS_PER_HOUR)
    val pool = (character.restedXp + earned).coerceAtMost(cap)
    return character.copy(restedXp = pool, lastSeenWorldTick = now)
}

internal const val TICKS_PER_HOUR = 72_000L

internal fun WorldSimulation.grantXpToCharacter(characterId: String, amount: Long, out: MutableList<WorldSimulationEvent>) {
    val current = players[characterId] ?: return
    val classDef = classes[current.classId]
    val statPointsPerLv = classDef?.statPointsPerLevel ?: 3
    val autoGrowth = classDef?.autoStatGrowthPerLevel.orEmpty()
    val (leveled, levelsGained) = current.gainExperience(game, amount, statPointsPerLv, items, autoGrowth)
    players[characterId] = leveled
    out.add(
        WorldSimulationEvent.FloatingTextEmitted(
            mapId = leveled.position.mapId,
            tileX = leveled.position.tileX,
            tileY = leveled.position.tileY,
            text = "+$amount XP",
            category = "XP_GAIN",
            colorHex = "#38BDF8",
            targetCharacterId = leveled.id
        )
    )
    if (levelsGained > 0) {
        val attrParts = game.definition.attributes.mapNotNull { ad ->
            val before = current.attributes[ad.id] ?: ad.base
            val after = leveled.attributes[ad.id] ?: ad.base
            val delta = after - before
            if (delta > 0) "+$delta ${ad.short}" else null
        }
        val vitalParts = game.definition.vitals.mapNotNull { vd ->
            val before = current.vitals[vd.id]?.max ?: 0
            val after = leveled.vitals[vd.id]?.max ?: 0
            val delta = after - before
            if (delta > 0) "+$delta ${vd.short}" else null
        }
        val statSummary = listOf(attrParts.joinToString(", "), vitalParts.joinToString(", "))
            .filter { it.isNotEmpty() }
            .joinToString(" | ")
        val levelMsg = if (statSummary.isNotEmpty()) {
            "Level up! You are now level ${leveled.level}. ($statSummary)"
        } else {
            "Level up! You are now level ${leveled.level}."
        }
        out.add(
            WorldSimulationEvent.ChatEmitted(
                channel = "SYSTEM", mapId = leveled.position.mapId, senderId = "system", senderName = "System",
                targetCharacterId = leveled.id, message = levelMsg,
                showOverheadBubble = false, notice = "LEVEL"
            )
        )
        out.add(
            WorldSimulationEvent.FloatingTextEmitted(
                mapId = leveled.position.mapId,
                tileX = leveled.position.tileX,
                tileY = leveled.position.tileY,
                text = "LEVEL UP! (${leveled.level})",
                category = "LEVEL_UP",
                colorHex = "#FACC15"
            )
        )
        if (statSummary.isNotEmpty()) {
            out.add(
                WorldSimulationEvent.FloatingTextEmitted(
                    mapId = leveled.position.mapId,
                    tileX = leveled.position.tileX,
                    tileY = leveled.position.tileY + 1,
                    text = statSummary,
                    category = "LEVEL_UP_STATS",
                    colorHex = "#86EFAC",
                    targetCharacterId = leveled.id
                )
            )
        }
        // Announce any action-combat skills newly unlocked at the new level(s).
        val unlockedIds = weaponSets.values
            .filter { it.slot == com.morgana.domain.content.WeaponSetSlot.MAIN && (it.classIds.isEmpty() || leveled.classId in it.classIds) && it.levelReq <= leveled.level }
            .flatMap { it.skillIds }
            .distinct()
        for (skillId in unlockedIds) {
            val skill = actionSkills[skillId] ?: continue
            if (skill.levelReq in (current.level + 1)..leveled.level) {
                out.add(
                    WorldSimulationEvent.ChatEmitted(
                        channel = "SYSTEM", mapId = leveled.position.mapId, senderId = "system", senderName = "System",
                        targetCharacterId = leveled.id, message = "You learned ${skill.name}!",
                        showOverheadBubble = false, notice = "LEVEL"
                    )
                )
                out.add(
                    WorldSimulationEvent.FloatingTextEmitted(
                        mapId = leveled.position.mapId,
                        tileX = leveled.position.tileX,
                        tileY = leveled.position.tileY,
                        text = "LEARNED: ${skill.name}!",
                        category = "LEVEL_UP",
                        colorHex = "#34D399",
                        targetCharacterId = leveled.id
                    )
                )
            }
        }
    }
    out.add(WorldSimulationEvent.CharacterUpdated(leveled))
    if (levelsGained > 0) {
        fireCommonEvents(leveled.id, CommonEventTrigger.ON_LEVEL_UP, out)
    }
}

/** [damage] a character is about to deal, raised or lowered by their class and equipment passives. */
