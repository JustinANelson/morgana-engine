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


/** PvP damage, death penalties, respawn/revive, module notices, and off-hand strikes. */

internal fun WorldSimulation.withClassDamage(attacker: CharacterState, damage: Int): Int {
    val eqDmgPct = com.morgana.domain.game.EquipmentPassiveBonuses.resolve(attacker, game.definition, items).attackDamagePercent
    val totalPct = game.definition.passiveOf(attacker.classId).damagePercent + eqDmgPct
    return com.morgana.domain.game.ClassPassive.scale(damage, totalPct).coerceAtLeast(if (damage > 0) 1 else 0)
}

/**
 * A projectile's [damage] once it lands on a player. The shot's damage was worked out when it was loosed, before anyone stood in
 * its way, so the target's armour comes off here: half of it, as the game's melee and ranged formulas take it.
 */
internal fun WorldSimulation.projectileDamageOn(target: CharacterState, damage: Int): Int =
    (damage - armorOf(target) / 2).coerceAtLeast(1)

/** The armour a character's gear gives, with class and equipment passives applied. */
internal fun WorldSimulation.armorOf(player: CharacterState): Int {
    val eqArmorBonus = com.morgana.domain.game.EquipmentPassiveBonuses.resolve(player, game.definition, items).armorDefenseBonus
    return com.morgana.domain.game.ClassPassive.scale(
        player.equipment.totalArmorDefense(items, game.definition.gearRules) + eqArmorBonus,
        game.definition.passiveOf(player.classId).armorPercent
    )
}

internal fun WorldSimulation.applyPvpDamage(
    attacker: CharacterState,
    defender: CharacterState,
    rawDamage: Int,
    isCrit: Boolean,
    out: MutableList<WorldSimulationEvent>
) {
    val classDamage = withClassDamage(attacker, rawDamage)
    val pvpPercent = game.definition.combat.pvpDamagePercent
    val damage = if (pvpPercent == 100 || classDamage <= 0) classDamage else (classDamage.toLong() * pvpPercent / 100).toInt().coerceAtLeast(1)
    val map = maps[defender.position.mapId] ?: return
    if (!map.moral.pvpEnabled) return
    if (!canAttackPlayer(attacker, defender)) return
    lastPvpCombatTick[attacker.id] = currentTick
    lastPvpCombatTick[defender.id] = currentTick

    val lifeId = game.lifeVitalId
    val curLife = defender.vitals[lifeId]?.cur ?: 0
    val newLife = (curLife - damage).coerceAtLeast(0)
    var updatedAttacker = attacker
    var updatedDefender = defender.copy(vitals = defender.vitals + (lifeId to (defender.vitals[lifeId]?.copy(cur = newLife) ?: VitalState(newLife, newLife))))

    out.add(
        WorldSimulationEvent.FloatingTextEmitted(
            mapId = defender.position.mapId,
            tileX = defender.position.tileX,
            tileY = defender.position.tileY,
            text = if (isCrit) "-$damage!" else "-$damage",
            category = if (isCrit) "CRIT_DAMAGE" else "DAMAGE",
            colorHex = if (isCrit) "#F97316" else "#EF4444"
        )
    )

    updatedDefender = afterStruck(updatedDefender, out)
    if (updatedDefender.isAlive(lifeId) && updatedDefender.reflectPercent > 0) {
        updatedAttacker = reflectOntoPlayer(updatedAttacker, updatedDefender, damage, out)
    }
    if (!updatedDefender.isAlive(lifeId)) {
        val pkRules = game.definition.combat.pk
        val defenderIsInnocent = !defender.isRoguePk && (pkRules == null || defender.pkPoints < pkRules.redNameThreshold)
        if (map.moral == MapMoral.OPEN_PVP && defenderIsInnocent) {
            updatedAttacker = updatedAttacker.copy(
                pkPoints = updatedAttacker.pkPoints + (pkRules?.pointsPerKill ?: 1),
                isRoguePk = true
            )
            players[updatedAttacker.id] = updatedAttacker
            out.add(WorldSimulationEvent.CharacterUpdated(updatedAttacker))
        }
        updatedDefender = handlePlayerDeath(updatedDefender, map, out, attacker.id)
    }

    players[updatedDefender.id] = updatedDefender
    out.add(WorldSimulationEvent.CharacterUpdated(updatedDefender))
}

internal fun WorldSimulation.handlePlayerDeath(
    player: CharacterState,
    map: MapDefinition?,
    out: MutableList<WorldSimulationEvent>,
    killerPlayerId: String? = null
): CharacterState {
    // Falling in an arena match costs nothing: the player leaves the fight with full life (see ArenaSystem).
    arbitratedDeath(player, out)?.let { return it }
    if (killerPlayerId != null && killerPlayerId != player.id && modules.isEnabled(OptionalModule.BOUNTIES)) {
        com.morgana.domain.systems.BountySystem.onPlayerKilled(this, killerPlayerId, player, out)
    }
    val oldMapId = player.position.mapId
    interruptActivities(player.id, out)
    var currentInv = player.inventory
    var currentEquip = player.equipment
    val pkRules = game.definition.combat.pk
    val isBlackName = pkRules != null && player.pkPoints >= pkRules.blackNameThreshold
    val isRedName = pkRules != null && player.pkPoints >= pkRules.redNameThreshold

    // Drop non-bound inventory items if map moral is OPEN_PVP (Drop-on-Death)
    if (map != null && map.moral.dropItemsOnDeath) {
        val groundList = mapGroundItems.getOrPut(map.id) { mutableListOf() }
        var dropped = false
        val keptSlots = currentInv.slots.map { stack ->
            if (stack != null && items[stack.itemId]?.boundOnPickup != true) {
                groundList.add(
                    MapGroundItem(
                        instanceId = nextId("drop"),
                        mapId = map.id,
                        tileX = player.position.tileX,
                        tileY = player.position.tileY,
                        stack = stack,
                        despawnAtTick = currentTick + game.definition.combat.groundItemDespawnTicks
                    )
                )
                dropped = true
                null
            } else {
                stack
            }
        }
        if (dropped) {
            currentInv = currentInv.copy(slots = keptSlots)
            out.add(WorldSimulationEvent.GroundItemsChanged(map.id, groundList.toList()))
        }
    }

    // Red/Black names risk dropping equipped non-bound gear on death
    if (pkRules != null && (isRedName || isBlackName) && map != null) {
        val equipDropBp = if (isBlackName) pkRules.blackEquipDropChanceBp else pkRules.redEquipDropChanceBp
        if (equipDropBp > 0 && currentEquip.equipped.isNotEmpty()) {
            val groundList = mapGroundItems.getOrPut(map.id) { mutableListOf() }
            val keptEquip = currentEquip.equipped.toMutableMap()
            var droppedEquip = false
            for ((slot, stack) in currentEquip.equipped) {
                if (items[stack.itemId]?.boundOnPickup == true) continue
                if (rng.rollBasisPoints(equipDropBp)) {
                    groundList.add(
                        MapGroundItem(
                            instanceId = nextId("drop"),
                            mapId = map.id,
                            tileX = player.position.tileX,
                            tileY = player.position.tileY,
                            stack = stack,
                            despawnAtTick = currentTick + game.definition.combat.groundItemDespawnTicks
                        )
                    )
                    keptEquip.remove(slot)
                    droppedEquip = true
                }
            }
            if (droppedEquip) {
                currentEquip = com.morgana.domain.item.EquipmentLoadout(keptEquip)
                out.add(WorldSimulationEvent.GroundItemsChanged(map.id, groundList.toList()))
            }
        }
    }

    // The cost of dying in a game that sets one: worn gear loses durability. The death notice states it.
    val ghostCfg = game.definition.ghost?.takeIf { it.enabled }
    var wearNotice = ""
    val wearPoints = ghostCfg?.deathWearPoints ?: 0
    if (wearPoints > 0 && game.definition.durability?.enabled == true && currentEquip.equipped.isNotEmpty()) {
        currentEquip = currentEquip.copy(
            equipped = currentEquip.equipped.mapValues { (_, st) -> st.copy(durability = (st.durability - wearPoints).coerceAtLeast(0)) }
        )
        wearNotice = " Your worn gear lost $wearPoints durability."
    }

    val classDef = classes[player.classId]
    val sentToJail = pkRules != null && (isRedName || isBlackName) && pkRules.jailMapId > 0 && maps.containsKey(pkRules.jailMapId)
    val respawnMapId = when {
        sentToJail -> pkRules.jailMapId
        map?.moral?.safeRespawnInPlace == true -> oldMapId
        else -> classDef?.startMapId ?: 1
    }
    val destMap = maps[respawnMapId] ?: map
    val respawnX = when {
        sentToJail -> pkRules.jailX
        map?.moral?.safeRespawnInPlace == true -> player.position.tileX
        else -> classDef?.startX ?: 12
    }
    val respawnY = when {
        sentToJail -> pkRules.jailY
        map?.moral?.safeRespawnInPlace == true -> player.position.tileY
        else -> classDef?.startY ?: 9
    }
    if (sentToJail) {
        out.add(
            WorldSimulationEvent.ChatEmitted(
                channel = "SYSTEM",
                mapId = respawnMapId,
                senderId = "server",
                senderName = "System",
                message = "Your PK crimes landed you in PK Jail!",
                targetCharacterId = player.id
            )
        )
    }

    // With a `ghost` section the dead stay where they fell as a ghost; arenas and the PK jail still respawn at once.
    if (game.definition.ghost?.enabled == true && !sentToJail && map?.moral?.safeRespawnInPlace != true) {
        val lifeId = game.lifeVitalId
        val ghost = player.copy(
            inventory = currentInv,
            equipment = currentEquip,
            statusEffects = emptyList(),
            castingSpellId = null,
            castFinishTick = 0L,
            castTotalTicks = 0,
            castTargetEntityId = null,
            castTargetTileX = 0,
            castTargetTileY = 0,
            vitals = player.vitals + (lifeId to (player.vitals[lifeId]?.copy(cur = 0) ?: VitalState(0, 1))),
            isGhost = true,
            ghostSinceTick = currentTick
        )
        out.add(WorldSimulationEvent.PlayerDied(player.id, oldMapId))
        val selfRevive = if ((ghostCfg?.selfReviveAfterTicks ?: 0) > 0) {
            " Type /revive after ${ghostCfg!!.selfReviveAfterTicks / game.definition.tickRateHz} seconds to get back up where you fell."
        } else ""
        out.add(tellPlayer(ghost, "You have died.$wearNotice$selfRevive Find a healer to revive you, or type /release to return to town.", "WARN"))
        return ghost
    }

    val respawned = respawnedAt(
        player.copy(inventory = currentInv, equipment = currentEquip),
        respawnMapId, respawnX, respawnY, destMap
    )
    out.add(WorldSimulationEvent.PlayerDied(player.id, oldMapId))
    out.add(WorldSimulationEvent.PlayerMoved(respawned, oldMapId, respawned.position.mapId))
    players[respawned.id] = respawned
    fireCommonEvents(respawned.id, CommonEventTrigger.ON_DEATH, out)
    return players[respawned.id] ?: respawned
}

/** [player] standing at the given tile of [destMap] with full vitals and no spell, effects or ghost state (a respawn). */
internal fun WorldSimulation.respawnedAt(player: CharacterState, mapId: Int, tileX: Int, tileY: Int, destMap: MapDefinition?): CharacterState =
    player.copy(
        statusEffects = emptyList(),
        castingSpellId = null,
        castFinishTick = 0L,
        castTotalTicks = 0,
        castTargetEntityId = null,
        castTargetTileX = 0,
        castTargetTileY = 0,
        isGhost = false,
        ghostSinceTick = 0L,
        position = WorldPosition.fromTile(
            mapId = mapId,
            tileX = tileX.coerceIn(0, (destMap?.width ?: 24) - 1),
            tileY = tileY.coerceIn(0, (destMap?.height ?: 18) - 1),
            direction = Direction.DOWN,
            tileSize = destMap?.tileSize ?: WorldPosition.DEFAULT_TILE_SIZE
        )
    ).recalculateVitals(game, items, refill = true)

/** `/revive`: a ghost who has waited long enough gets back up where they fell with part of their life (see `GhostDefinition`). */
internal fun WorldSimulation.selfReviveImpl(characterId: String): List<WorldSimulationEvent> {
    val ghost = players[characterId]?.takeIf { it.isGhost } ?: return emptyList()
    val cfg = game.definition.ghost?.takeIf { it.enabled && it.selfReviveAfterTicks > 0 }
        ?: return listOf(tellPlayer(ghost, "You need a healer, or /release to go home.", "WARN"))
    val left = cfg.selfReviveAfterTicks - (currentTick - ghost.ghostSinceTick)
    if (left > 0) return listOf(tellPlayer(ghost, "You can get up in ${(left + game.definition.tickRateHz - 1) / game.definition.tickRateHz} seconds.", "INFO"))
    val out = mutableListOf<WorldSimulationEvent>()
    reviveGhost(ghost, cfg.selfRevivePercent, out)
    return out
}

/** Sends a ghost home: full life at their class's starting tile (`/release`, the auto-release timer and login as a ghost). */
internal fun WorldSimulation.releaseGhostImpl(characterId: String): List<WorldSimulationEvent> {
    val ghost = players[characterId]?.takeIf { it.isGhost } ?: return emptyList()
    val classDef = classes[ghost.classId]
    val mapId = classDef?.startMapId ?: 1
    val home = respawnedAt(ghost, mapId, classDef?.startX ?: 12, classDef?.startY ?: 9, maps[mapId])
    players[characterId] = home
    return listOf(
        WorldSimulationEvent.PlayerMoved(home, ghost.position.mapId, home.position.mapId),
        WorldSimulationEvent.CharacterUpdated(home)
    )
}

/** Brings the ghost [target] back on the spot with [percent] of their life (at least 1). */
internal fun WorldSimulation.reviveGhost(target: CharacterState, percent: Int, out: MutableList<WorldSimulationEvent>) {
    val lifeId = game.lifeVitalId
    val life = target.vitals[lifeId] ?: return
    val hp = (life.max.toLong() * percent.coerceIn(1, 100) / 100L).toInt().coerceIn(1, life.max.coerceAtLeast(1))
    val revived = target.copy(
        isGhost = false,
        ghostSinceTick = 0L,
        vitals = target.vitals + (lifeId to life.copy(cur = hp))
    )
    players[revived.id] = revived
    out.add(WorldSimulationEvent.FloatingTextEmitted(revived.position.mapId, revived.position.tileX, revived.position.tileY, "Revived", "HEAL", "#22C55E"))
    out.add(WorldSimulationEvent.CharacterUpdated(revived))
}

/** Floating text shown over a player whose action was refused because the server switched a module off. */
internal fun moduleDisabledNotice(player: CharacterState, module: OptionalModule): WorldSimulationEvent =
    WorldSimulationEvent.FloatingTextEmitted(
        mapId = player.position.mapId,
        tileX = player.position.tileX,
        tileY = player.position.tileY,
        text = "${module.displayName} disabled",
        category = "MISS_DODGE",
        colorHex = "#94A3B8"
    )

/**
 * Kill bonuses for [characterId]: adds `xpGauge.gainPerKill` to the gauge vital and extends the running status effect of
 * every spell with `killExtendTicks`.
 */
internal fun WorldSimulation.chargeXpGauge(characterId: String) {
    val current = players[characterId] ?: return
    var updated = current
    game.definition.xpGauge?.takeIf { it.enabled }?.let { gauge ->
        val vital = updated.vitals[gauge.vitalId]
        if (vital != null && gauge.gainPerKill > 0) {
            updated = updated.copy(vitals = updated.vitals + (gauge.vitalId to vital.copy(cur = (vital.cur + gauge.gainPerKill).coerceAtMost(vital.max))))
        }
    }
    if (updated.statusEffects.isNotEmpty()) {
        val extended = updated.statusEffects.map { effect ->
            val spellId = effect.id.removePrefix("spell-").takeIf { effect.id.startsWith("spell-") }?.toIntOrNull()
            val extra = spellId?.let { spells[it]?.killExtendTicks } ?: 0
            if (extra > 0) effect.copy(remainingTicks = effect.remainingTicks + extra) else effect
        }
        if (extended != updated.statusEffects) updated = updated.copy(statusEffects = extended)
    }
    if (updated != current) players[characterId] = updated
}

/**
 * Dual-wielding: after a landed melee hit, rolls the off-hand weapon's strike chance and returns the damage of that second
 * strike (a normal non-critical hit with the off-hand weapon scaled by `dualWield.damagePercent` and that weapon's
 * proficiency), or null when [characterId] has no off-hand weapon, may not dual-wield, or the roll fails. No RNG is drawn
 * unless a usable off-hand weapon is worn, so games without dual-wielding replay exactly as before.
 */
internal fun WorldSimulation.rollOffHandStrike(
    characterId: String,
    attackerAttrs: Map<String, Int>,
    defenderAttrs: Map<String, Int>,
    armor: Long
): Int? {
    val dw = game.definition.dualWield ?: return null
    val player = players[characterId] ?: return null
    if (!dw.allows(player.classId)) return null
    val offStack = player.equipment.getActiveOffHandWeapon(items, game.definition.gearRules) ?: return null
    val offDef = items[offStack.itemId] ?: return null
    if (!rng.rollBasisPoints(dw.strikeChancePercent * 100)) return null
    val raw = game.meleeDamage(
        attacker = attackerAttrs,
        defender = defenderAttrs,
        weapon = player.equipment.weaponDamageOf(offStack, items, game.definition.gearRules).toLong(),
        armor = armor,
        crit = false
    )
    val profMult = weaponProficiencyDamageMultiplierPercent(player, offDef.weaponType)
    return (raw * dw.damagePercent / 100L * profMult / 100L).toInt().coerceAtLeast(1)
}
