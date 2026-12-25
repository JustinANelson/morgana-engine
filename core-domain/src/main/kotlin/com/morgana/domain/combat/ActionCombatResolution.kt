package com.morgana.domain.combat

import com.morgana.domain.sim.bodyAtTileThrough
import com.morgana.domain.sim.hostileNpcsInReach
import com.morgana.domain.sim.walkableThrough
import com.morgana.domain.sim.shiftPosition
import com.morgana.domain.content.ActionSkillDefinition
import com.morgana.domain.content.HitReaction
import com.morgana.domain.content.InputTokens
import com.morgana.domain.content.SkillArmorType
import com.morgana.domain.content.SkillDamageKind
import com.morgana.domain.content.SkillHit
import com.morgana.domain.content.SkillHitbox
import com.morgana.domain.content.WeaponSetDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.MapNpcInstance
import com.morgana.domain.entity.MapProjectile
import com.morgana.domain.item.EquipmentSlot
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.sim.afterSkillHit
import com.morgana.domain.sim.applyDamageToNpc
import com.morgana.domain.sim.npcBodyCenterPixels
import com.morgana.domain.sim.npcHitRadiusBonus
import com.morgana.domain.sim.tellPlayer
import com.morgana.domain.sim.isHostileNpc
import com.morgana.domain.sim.onActionCombatHitLanded
import com.morgana.domain.sim.rollOffHandStrike
import com.morgana.domain.sim.skillMasteryDamageMultiplierPercent
import com.morgana.domain.sim.weaponProficiencyDamageMultiplierPercent
import com.morgana.domain.spatial.Direction
import com.morgana.domain.stats.ActiveStatusEffect
import com.morgana.domain.stats.StatusEffectType
import com.morgana.domain.stats.VitalState


internal fun ActionCombatModule.evalHitboxes(sim: WorldSimulation, player: CharacterState, state: ActionState, skill: ActionSkillDefinition, u: Int, out: MutableList<WorldSimulationEvent>): ActionState {
    var st = state
    val map = sim.maps[player.position.mapId] ?: return st
    val ts = map.tileSize
    val cx = player.position.pixelX + ts / 2.0
    val cy = player.position.pixelY + ts / 2.0
    var bestStop = 0
    skill.hitboxes.forEachIndexed { index, hb ->
        if (u < hb.fromTick || u > hb.toTick) return@forEachIndexed
        val projectile = hb.projectile
        if (projectile != null) {
            val key = "p$index"
            if (key !in st.hits && u == hb.fromTick) {
                spawnProjectile(sim, player, st, hb, out)
                st = st.copy(hits = st.hits + key)
            }
            return@forEachIndexed
        }
        val targetRadius = sim.game.definition.gameplayTuning.actionTargetRadiusPixels
        // A ground-targeted hitbox is centred on the aimed point (clamped to range), or 60% of range ahead when
        // tapped without a target (matching skillEffect); others sit on the character.
        val ground = hb.groundTarget
        var ox = cx
        var oy = cy
        var shape = hb
        if (ground) {
            var gx = if (st.aimSet) st.aimX - cx else st.fx * hb.maxRangePixels * 0.6
            var gy = if (st.aimSet) st.aimY - cy else st.fy * hb.maxRangePixels * 0.6
            val dist = StrictMath.sqrt(gx * gx + gy * gy)
            if (hb.maxRangePixels > 0 && dist > hb.maxRangePixels && dist > 1e-6) {
                gx = gx / dist * hb.maxRangePixels
                gy = gy / dist * hb.maxRangePixels
            }
            ox = cx + gx
            oy = cy + gy
            shape = hb.copy(forwardPixels = 0, sidePixels = 0)
        }
        val originTileX = if (ground) (ox / ts).toInt() else player.position.tileX
        val originTileY = if (ground) (oy / ts).toInt() else player.position.tileY
        val reach = ActionCombatRules.reachTiles(shape, ts, targetRadius)
        // The monsters in reach, including those across a map border in a seamless world, at where they stand on this map.
        val candidates = sim.hostileNpcsInReach(player.position.mapId, originTileX, originTileY, reach)
        for (reachNpc in candidates) {
            val npc = reachNpc.npc
            val key = "${hb.hitGroup}:${npc.instanceId}"
            val count = st.groupCounts[hb.hitGroup] ?: 0
            if (key in st.hits || (hb.maxTargets > 0 && count >= hb.maxTargets)) continue
            val (ncx, ncy) = sim.npcBodyCenterPixels(npc, ts)
            val npcRadius = targetRadius + sim.npcHitRadiusBonus(npc, ts).toInt()
            if (!ActionCombatRules.inShape(shape, ox, oy, st.fx, st.fy, (ncx + reachNpc.shiftTilesX * ts).toDouble(), (ncy + reachNpc.shiftTilesY * ts).toDouble(), npcRadius)) continue
            st = st.copy(hits = st.hits + key, groupCounts = st.groupCounts + (hb.hitGroup to count + 1), hit = true)
            val attacker = sim.players[player.id] ?: player
            // Pulls and pushes work in the monster's own map, so the attacker is shown to them where they would stand on it.
            val geometry = if (reachNpc.shiftTilesX == 0 && reachNpc.shiftTilesY == 0) attacker
                else attacker.copy(position = shiftPosition(attacker.position, -reachNpc.shiftTilesX, -reachNpc.shiftTilesY, ts))
            val result = hitNpc(sim, attacker, npc, hb.hit, st, out, geometry)
            if (result.crit) st = armOnCrit(sim, player, st, out)
            if (result.crit && hb.hit.critElectrifies && !st.electrified) {
                // A critical hit electrifies the rest of the skill: a flash crackles over the area it is hitting.
                st = st.copy(electrified = true)
                out.add(WorldSimulationEvent.SkillEffect(player.position.mapId, player.position.tileX, player.position.tileY, "electrify", ox.toFloat(), oy.toFloat(), ox.toFloat(), oy.toFloat(), hb.radiusPixels.toFloat(), 0, 12))
            }
            bestStop = maxOf(bestStop, hb.hit.hitStopTicks)
        }
        if (sim.game.definition.combat.areaSkillsHitPlayers && map.moral.pvpEnabled) {
            val struck = hitPlayersInArea(sim, player, st, hb, shape, ox, oy, ts, out)
            if (struck !== st) { st = struck; bestStop = maxOf(bestStop, hb.hit.hitStopTicks) }
        }
        if (sim.game.definition.worldObjects != null) {
            val structures = sim.worldObjectsOn(player.position.mapId).filter { obj ->
                val kind = sim.game.definition.worldObjects?.kind(obj.kind) ?: return@filter false
                if (!kind.attackable) return@filter false
                kind.footprintTiles(obj.tileX, obj.tileY).any { t ->
                    StrictMath.abs(t.x - originTileX) <= reach && StrictMath.abs(t.y - originTileY) <= reach
                }
            }.sortedBy { it.id }
            for (obj in structures) {
                val kind = sim.game.definition.worldObjects?.kind(obj.kind) ?: continue
                val key = "${hb.hitGroup}:${obj.id}"
                val count = st.groupCounts[hb.hitGroup] ?: 0
                if (key in st.hits || (hb.maxTargets > 0 && count >= hb.maxTargets)) continue
                val hitTile = kind.footprintTiles(obj.tileX, obj.tileY).any { t ->
                    ActionCombatRules.inShape(shape, ox, oy, st.fx, st.fy, t.x * ts + ts / 2.0, t.y * ts + ts / 2.0, targetRadius)
                }
                if (!hitTile) continue
                st = st.copy(hits = st.hits + key, groupCounts = st.groupCounts + (hb.hitGroup to count + 1), hit = true)
                val (damage, _) = damageOf(sim, sim.players[player.id] ?: player, null, hb.hit)
                com.morgana.domain.systems.WorldStateSystem.strike(sim, sim.players[player.id] ?: player, obj, damage, out)
                bestStop = maxOf(bestStop, hb.hit.hitStopTicks)
            }
        }
    }
    return if (bestStop > 0) st.copy(freeze = st.freeze + bestStop) else st
}

internal fun ActionCombatModule.weaponDamage(sim: WorldSimulation, player: CharacterState): Long {
    val broken = sim.game.definition.gearRules
    val weapon = player.equipment.getActive(EquipmentSlot.WEAPON, broken)
    return (player.equipment.weaponBaseDamage(weapon, sim.items, broken) + player.equipment.rolledAttackDamage(sim.items, broken) + com.morgana.domain.game.BuildBonuses.attackDamageBonus(player, sim.game.definition)).toLong()
}

internal fun ActionCombatModule.damageOf(sim: WorldSimulation, player: CharacterState, npc: MapNpcInstance?, hit: SkillHit, skillId: Int = 0): Pair<Int, Boolean> =
    damageOf(sim, player, defenderAttributes(sim, npc), hit, skillId)

/** Rolls [hit]'s critical chance and works out its damage on a target with [defender]'s attributes. */
internal fun ActionCombatModule.damageOf(sim: WorldSimulation, player: CharacterState, defender: Map<String, Int>, hit: SkillHit, skillId: Int): Pair<Int, Boolean> {
    if (hit.damagePercent <= 0) return 0 to false
    val attrs = player.effectiveAttributes(sim.game, sim.items)
    val eqPassives = com.morgana.domain.game.EquipmentPassiveBonuses.resolve(player, sim.game.definition, sim.items)
    // Each skill has its own chance: the agility-based one scaled by the skill, plus its flat bonus, plus gear and build.
    val critBp = (sim.game.critChanceBp(attrs).toInt() * hit.critScalePercent / 100 + player.equipment.totalCritBonusBp(sim.items, sim.game.definition.gearRules) +
        com.morgana.domain.game.BuildBonuses.critChanceBpBonus(player, sim.game.definition) + eqPassives.critChanceBpBonus + hit.critBonusBp).coerceIn(0, 10_000)
    val crit = sim.rng.rollBasisPoints(critBp)
    return skillHitDamage(sim, player, defender, hit, skillId, crit) to crit
}

/** What [hit] does to a target with [defender]'s attributes, once its critical roll is known. */
internal fun ActionCombatModule.skillHitDamage(
    sim: WorldSimulation, player: CharacterState, defender: Map<String, Int>, hit: SkillHit, skillId: Int, crit: Boolean
): Int {
    if (hit.damagePercent <= 0) return 0
    val attrs = player.effectiveAttributes(sim.game, sim.items)
    val weapon = weaponDamage(sim, player)
    val raw = when (hit.damageKind) {
        SkillDamageKind.MELEE -> sim.game.meleeDamage(attrs, defender, weapon, 0L, crit)
        SkillDamageKind.RANGED -> sim.game.rangedDamage(attrs, defender, weapon, 0L, 0L, crit)
        SkillDamageKind.SPELL -> sim.game.spellOutput(attrs, defender, weapon, true, false)
    }
    val weaponType = player.equipment.getActive(EquipmentSlot.WEAPON, sim.game.definition.gearRules)?.let { sim.items[it.itemId]?.weaponType }.orEmpty()
    val profMult = sim.weaponProficiencyDamageMultiplierPercent(player, weaponType)
    val skillMult = sim.skillMasteryDamageMultiplierPercent(player, skillId)
    return (raw * hit.damagePercent / 100L * profMult / 100L * skillMult / 100L).toInt().coerceAtLeast(1)
}

/** The damage [proj] does to a target with [defender]'s attributes: worked out now if the shot carries its hit, else fixed when it was fired. */
internal fun WorldSimulation.landedShotDamage(attacker: CharacterState, proj: MapProjectile, defender: Map<String, Int>): Int {
    val hit = proj.hit ?: return proj.damage
    return (combat as? ActionCombatModule)?.skillHitDamage(this, attacker, defender, hit, proj.actionSkillId, proj.crit)?.coerceAtLeast(1) ?: proj.damage
}

/** [landedShotDamage] on a monster. */
internal fun WorldSimulation.landedShotDamage(attacker: CharacterState, proj: MapProjectile, npc: MapNpcInstance): Int =
    (combat as? ActionCombatModule)?.let { landedShotDamage(attacker, proj, it.defenderAttributes(this, npc)) } ?: proj.damage

internal fun ActionCombatModule.defenderAttributes(sim: WorldSimulation, npc: MapNpcInstance?): Map<String, Int> {
    val def = npc?.let { sim.npcs[it.npcId] }
    return sim.game.definition.attributes.associate { a -> a.id to (def?.attributes?.get(a.id) ?: a.base) }
}

/**
 * A critical hit by a character whose weapon set transforms a skill on crits arms the transformation (when it is not already
 * armed, and not while the transformed skill itself is the one being used, so it cannot re-arm itself).
 */
internal fun ActionCombatModule.armOnCrit(sim: WorldSimulation, player: CharacterState, st: ActionState, out: MutableList<WorldSimulationEvent>): ActionState {
    val set = sim.weaponSets[st.setId] ?: return st
    val now = sim.currentTick
    if (!set.empowerOnCrit || set.empowerSkillId == 0 || set.empoweredSkillId == 0 || st.empoweredUntil > now || st.skillId == set.empoweredSkillId) return st
    val baseReq = sim.actionSkills[set.empowerSkillId]?.levelReq ?: 1
    val upgReq = sim.actionSkills[set.empoweredSkillId]?.levelReq ?: 1
    if (player.level < baseReq || player.level < upgReq) return st
    // One roll per use of a skill, and none while the last transformation is still cooling off.
    if (now < st.armReadyAt || st.armRolledFor == st.start) return st
    val rolled = st.copy(armRolledFor = st.start)
    if (set.empowerChancePercent < 100 && sim.rng.nextInt(100) >= set.empowerChancePercent) return rolled
    val ts = sim.maps[player.position.mapId]?.tileSize ?: 32
    val cx = (player.position.pixelX + ts / 2.0).toFloat()
    val cy = (player.position.pixelY + ts / 2.0).toFloat()
    out.add(WorldSimulationEvent.SkillEffect(player.position.mapId, player.position.tileX, player.position.tileY, "empower_burst", cx, cy, cx, cy, 70f, 0, 10, player.id))
    val name = sim.actionSkills[set.empoweredSkillId]?.name ?: "Upgrade"
    out.add(WorldSimulationEvent.FloatingTextEmitted(player.position.mapId, player.position.tileX, player.position.tileY, "$name ready!", "SPELL", "#FBBF24"))
    out.add(WorldSimulationEvent.MomentumChanged(player.id, 0, set.empowerTicks))
    return rolled.copy(empoweredUntil = now + set.empowerTicks)
}

/** A crit by a free-flight arrow (resolved outside the character's own tick) arms the transformation the same way. */
internal fun ActionCombatModule.projectileCritImpl(sim: WorldSimulation, player: CharacterState, out: MutableList<WorldSimulationEvent>) {
    val st = sim.actionStates[player.id] ?: return
    val armed = armOnCrit(sim, player, st, out)
    if (armed !== st) sim.actionStates[player.id] = armed
}

/** What landing one hit did: whether it was a critical hit and whether it was electrical. */
internal data class HitResult(val crit: Boolean, val electric: Boolean)

internal fun ActionCombatModule.hitNpc(
    sim: WorldSimulation, player: CharacterState, npc: MapNpcInstance, hit: SkillHit, st: ActionState, out: MutableList<WorldSimulationEvent>,
    /** The attacker with their position in the monster's own map coordinates (differs only across a map border); used for pulls and pushes. */
    geometry: CharacterState = player
): HitResult {
    val (damage, crit) = damageOf(sim, player, npc, hit, st.skillId)
    val result = landHit(sim, player, npc, hit, st, out, geometry, damage, crit)
    // The observers (scripts) hear of the hit once its damage, reaction and knockback are in place.
    if (damage > 0) {
        val after = sim.mapNpcs[npc.mapId]?.firstOrNull { it.instanceId == npc.instanceId }
        sim.afterSkillHit(player.id, com.morgana.domain.script.ScriptSkillHit(
            st.skillId, hit.reaction.name, npc.mapId, npc.instanceId, npc.npcId, after?.tileX ?: npc.tileX, after?.tileY ?: npc.tileY,
            damage, crit, killed = after?.isAlive != true
        ), out)
    }
    return result
}

internal fun ActionCombatModule.landHit(
    sim: WorldSimulation, player: CharacterState, npc: MapNpcInstance, hit: SkillHit, st: ActionState, out: MutableList<WorldSimulationEvent>,
    geometry: CharacterState, damage: Int, crit: Boolean
): HitResult {
    val electric = hit.electric || (hit.critElectrifies && (crit || st.electrified))
    val result = HitResult(crit, electric)
    if (damage > 0) {
        sim.applyDamageToNpc(player, npc, damage, crit, out)
        sim.onActionCombatHitLanded(player.id, st.skillId, out, target = npc)
    }
    if (damage > 0 && hit.chainTargets > 0 && hit.chainRadiusPixels > 0) chainLightning(sim, player, npc, damage * hit.chainDamagePercent / 100, hit, out)
    // Dual-wielding works under action combat as it does under realtime: each landed melee hit may be followed by a second
    // strike from the off-hand weapon. No random number is drawn unless a usable off-hand weapon is worn.
    if (damage > 0 && hit.damageKind == SkillDamageKind.MELEE) {
        val attacker = sim.players[player.id] ?: player
        sim.rollOffHandStrike(player.id, attacker.effectiveAttributes(sim.game, sim.items), defenderAttributes(sim, npc), 0L)?.let { offDamage ->
            sim.mapNpcs[npc.mapId]?.firstOrNull { it.instanceId == npc.instanceId && it.isAlive }?.let { alive ->
                sim.applyDamageToNpc(sim.players[player.id] ?: player, alive, offDamage, false, out)
            }
        }
    }
    val list = sim.mapNpcs[npc.mapId] ?: return result
    val idx = list.indexOfFirst { it.instanceId == npc.instanceId }
    if (idx < 0) return result
    var live = list[idx]
    if (!live.isAlive) return result
    val effects = ArrayList<ActiveStatusEffect>()
    if (electric) {
        // An electrical hit stuns, with its own bright hit effect on the monster.
        effects += ActiveStatusEffect("action-shock", StatusEffectType.STUN, player.id, 0, emptyMap(), hit.stunTicks.coerceAtLeast(1))
        val ts = sim.maps[npc.mapId]?.tileSize ?: 32
        val sx = (live.bodyX(ts) + ts / 2.0).toFloat()
        val sy = (live.bodyY(ts) + ts / 2.0).toFloat()
        out.add(WorldSimulationEvent.SkillEffect(npc.mapId, live.tileX, live.tileY, "shock", sx, sy, sx, sy, 0f, 0, hit.stunTicks.coerceAtLeast(1)))
    }
    if (hit.reaction != HitReaction.NONE && hit.reactionTicks > 0) {
        effects += ActiveStatusEffect("action-react", StatusEffectType.STUN, player.id, 0, emptyMap(), hit.reactionTicks)
    }
    val status = hit.statusEffectType
    if (status != null && hit.statusDurationTicks > 0) {
        effects += ActiveStatusEffect("action-status-${status.name}", status, player.id, hit.statusMagnitude, emptyMap(), hit.statusDurationTicks)
    }
    if (effects.isNotEmpty()) live = live.copy(statusEffects = live.statusEffects.filterNot { e -> effects.any { it.id == e.id } } + effects)
    val npcCanMove = (sim.npcs[live.npcId]?.moveSpeedTicks ?: 1) > 0
    if (npcCanMove && hit.knockbackPixels > 0) live = knockedBack(sim, live, st, hit.knockbackPixels, if (hit.knockbackRadial) geometry else null)
    if (npcCanMove && hit.pullPixels > 0) live = pulledToward(sim, live, geometry, hit.pullPixels)
    if (live != list[idx]) {
        list[idx] = live
        out.add(WorldSimulationEvent.NpcUpdated(live))
    }
    return result
}

/** Chain lightning: strikes the nearest other hostile monsters around [from], each for [damage], and flashes a yellow notice on each. */
internal fun ActionCombatModule.chainLightning(sim: WorldSimulation, player: CharacterState, from: MapNpcInstance, damage: Int, hit: SkillHit, out: MutableList<WorldSimulationEvent>) {
    val map = sim.maps[from.mapId] ?: return
    val ts = map.tileSize
    val fx = from.bodyX(ts) + ts / 2.0
    val fy = from.bodyY(ts) + ts / 2.0
    val reach = hit.chainRadiusPixels.toDouble()
    val others = (sim.mapNpcs[from.mapId] ?: emptyList<MapNpcInstance>())
        .filter { it.instanceId != from.instanceId && it.isAlive && sim.isHostileNpc(it) }
        .map { it to StrictMath.hypot(it.bodyX(ts) + ts / 2.0 - fx, it.bodyY(ts) + ts / 2.0 - fy) }
        .filter { it.second <= reach }
        .sortedWith(compareBy({ it.second }, { it.first.instanceId }))
        .take(hit.chainTargets)
    for ((other, _) in others) {
        val live = sim.mapNpcs[from.mapId]?.firstOrNull { it.instanceId == other.instanceId && it.isAlive } ?: continue
        sim.applyDamageToNpc(sim.players[player.id] ?: player, live, damage.coerceAtLeast(1), false, out)
        // The bolt stuns whoever it strikes.
        val victims = sim.mapNpcs[from.mapId]
        val vi = victims?.indexOfFirst { it.instanceId == live.instanceId } ?: -1
        if (victims != null && vi >= 0 && victims[vi].isAlive) {
            val v = victims[vi]
            val stunned = v.copy(statusEffects = v.statusEffects.filterNot { it.id == "action-shock" } +
                ActiveStatusEffect("action-shock", StatusEffectType.STUN, player.id, 0, emptyMap(), hit.stunTicks.coerceAtLeast(1)))
            victims[vi] = stunned
            out.add(WorldSimulationEvent.NpcUpdated(stunned))
            val vx = (v.bodyX(ts) + ts / 2.0).toFloat()
            val vy = (v.bodyY(ts) + ts / 2.0).toFloat()
            out.add(WorldSimulationEvent.SkillEffect(from.mapId, v.tileX, v.tileY, "shock", vx, vy, vx, vy, 0f, 0, hit.stunTicks.coerceAtLeast(1)))
        }
        out.add(WorldSimulationEvent.FloatingTextEmitted(mapId = from.mapId, tileX = live.tileX, tileY = live.tileY, text = "Shock!", category = "SPELL", colorHex = "#FACC15"))
        out.add(
            WorldSimulationEvent.SkillEffect(
                from.mapId, from.tileX, from.tileY, "bolt", fx.toFloat(), fy.toFloat(),
                (live.bodyX(ts) + ts / 2.0).toFloat(), (live.bodyY(ts) + ts / 2.0).toFloat(), 0f, 0, 6
            )
        )
    }
}

/** Drags a monster up to [pixels] towards [attacker], a tile at a time, stopping beside them (never onto their tile or another body). */
internal fun ActionCombatModule.pulledToward(sim: WorldSimulation, npc: MapNpcInstance, attacker: CharacterState, pixels: Int): MapNpcInstance {
    val map = sim.maps[npc.mapId] ?: return npc
    val ts = map.tileSize
    var moved = npc
    repeat(maxOf(1, pixels / ts)) {
        val dx = attacker.position.tileX - moved.tileX
        val dy = attacker.position.tileY - moved.tileY
        if (StrictMath.abs(dx) <= 1 && StrictMath.abs(dy) <= 1) return moved
        val dir = ActionCombatRules.nearestDirection(dx.toDouble(), dy.toDouble())
        val to = com.morgana.domain.spatial.TileCoord(moved.tileX + dir.dx, moved.tileY + dir.dy)
        val occupied = (sim.mapNpcs[npc.mapId] ?: emptyList<MapNpcInstance>()).any { it.isAlive && it.instanceId != moved.instanceId && it.tileX == to.x && it.tileY == to.y } ||
            sim.players.values.any { it.position.mapId == npc.mapId && it.position.tileX == to.x && it.position.tileY == to.y }
        if (!occupied && map.isInBounds(to) && map.canTraverse(com.morgana.domain.spatial.TileCoord(moved.tileX, moved.tileY), to, dir, isNpc = true)) {
            moved = moved.copy(tileX = to.x, tileY = to.y)
        } else return moved
    }
    return moved
}

/** Pushes a monster away along the skill's aim, one tile per 32 px (at least one), stopping at a wall or another body. */
internal fun ActionCombatModule.knockedBack(sim: WorldSimulation, npc: MapNpcInstance, st: ActionState, pixels: Int, awayFrom: CharacterState? = null): MapNpcInstance {
    val map = sim.maps[npc.mapId] ?: return npc
    val ts = map.tileSize
    // Radial: straight away from the attacker; otherwise along the skill's aim.
    val dir = if (awayFrom != null) {
        ActionCombatRules.nearestDirection(npc.bodyX(ts) - awayFrom.position.pixelX.toDouble(), npc.bodyY(ts) - awayFrom.position.pixelY.toDouble())
    } else ActionCombatRules.nearestDirection(st.fx, st.fy)
    var moved = npc
    repeat(maxOf(1, pixels / map.tileSize)) {
        val to = com.morgana.domain.spatial.TileCoord(moved.tileX + dir.dx, moved.tileY + dir.dy)
        val occupied = (sim.mapNpcs[npc.mapId] ?: emptyList<MapNpcInstance>()).any { it.isAlive && it.instanceId != moved.instanceId && it.tileX == to.x && it.tileY == to.y } ||
            sim.players.values.any { it.position.mapId == npc.mapId && it.position.tileX == to.x && it.position.tileY == to.y }
        if (!occupied && map.isInBounds(to) && map.canTraverse(com.morgana.domain.spatial.TileCoord(moved.tileX, moved.tileY), to, dir, isNpc = true)) {
            moved = moved.copy(tileX = to.x, tileY = to.y)
        } else return moved
    }
    return moved
}

internal fun ActionCombatModule.spawnProjectile(sim: WorldSimulation, player: CharacterState, st: ActionState, hb: SkillHitbox, out: MutableList<WorldSimulationEvent>) {
    if (!sim.modules.isEnabled(OptionalModule.PROJECTILES)) return
    val p = hb.projectile ?: return
    val dir = ActionCombatRules.nearestDirection(st.fx, st.fy)
    val (damage, projectileCrit) = damageOf(sim, player, null, hb.hit, st.skillId)
    val tiles = maxOf(2, p.rangePixels / 32)
    if (p.freeAngle) {
        // Flies along the exact aim: a position in pixels that moves every tick, so it hits what it passes at any angle.
        val ts = sim.maps[player.position.mapId]?.tileSize ?: 32
        val speed = maxOf(1, p.speedPixelsPerTick).toDouble()
        // A fan: turn the aim by the projectile's offset, so one skill can fire arrows at several angles.
        val rad = Math.toRadians(p.angleOffsetDegrees.toDouble())
        val dirX = st.fx * StrictMath.cos(rad) - st.fy * StrictMath.sin(rad)
        val dirY = st.fx * StrictMath.sin(rad) + st.fy * StrictMath.cos(rad)
        val startX = player.position.pixelX + ts / 2.0 + dirX * 14.0
        val startY = player.position.pixelY + ts / 2.0 + dirY * 14.0
        val free = MapProjectile(
            projectileId = sim.nextId("aproj"), sourceEntityId = player.id, isFromPlayer = true, mapId = player.position.mapId,
            currentTileX = (startX / ts).toInt(), currentTileY = (startY / ts).toInt(), direction = dir, remainingTiles = tiles,
            spriteId = maxOf(1, p.spriteId), damage = maxOf(1, damage), ticksPerTile = 1,
            nextStepTick = sim.currentTick + 1L, pierce = p.pierce,
            free = true, px = startX.toFloat(), py = startY.toFloat(),
            vx = (dirX * speed).toFloat(), vy = (dirY * speed).toFloat(), remainingPixels = p.rangePixels.toFloat(), crit = projectileCrit,
            actionSkillId = st.skillId,
            hit = hb.hit.takeIf { sim.game.definition.combat.projectilesUseTargetDefence && it.damagePercent > 0 }
        )
        val freeList = sim.mapProjectiles.getOrPut(player.position.mapId) { mutableListOf() }
        freeList.add(free)
        out.add(WorldSimulationEvent.ProjectilesChanged(player.position.mapId, freeList.toList()))
        return
    }
    val proj = MapProjectile(
        projectileId = sim.nextId("aproj"), sourceEntityId = player.id, isFromPlayer = true, mapId = player.position.mapId,
        currentTileX = player.position.tileX, currentTileY = player.position.tileY, direction = dir, remainingTiles = tiles,
        spriteId = maxOf(1, p.spriteId), damage = maxOf(1, damage), ticksPerTile = maxOf(1, 32 / maxOf(1, p.speedPixelsPerTick)),
        nextStepTick = sim.currentTick + 1L, pierce = p.pierce
    )
    val list = sim.mapProjectiles.getOrPut(player.position.mapId) { mutableListOf() }
    list.add(proj)
    out.add(WorldSimulationEvent.ProjectilesChanged(player.position.mapId, list.toList()))
}

// ---- movement ----

/** Spreads each move window's displacement evenly over its ticks and applies the ticks that passed since the last call. */
internal fun ActionCombatModule.applyMoves(sim: WorldSimulation, charId: String, st: ActionState, skill: ActionSkillDefinition, last: Int, out: MutableList<WorldSimulationEvent>) {
    if (skill.moves.isEmpty()) return
    val set = sim.weaponSets[st.setId]
    if (set != null && (
            set.entries.any { it.input.equals("LMB", ignoreCase = true) && it.skillId == skill.id } ||
            set.edges.any { it.input.equals("LMB", ignoreCase = true) && it.toSkillId == skill.id }
        )
    ) {
        return
    }
    var dx = 0.0
    var dy = 0.0
    val mover = sim.players[charId]
    val moverTile = sim.maps[mover?.position?.mapId ?: 0]?.tileSize ?: 32
    for (m in skill.moves) {
        val from = maxOf(m.fromTick, st.movedTo + 1)
        val to = minOf(m.toTick, last)
        if (to < from) continue
        val span = (m.toTick - m.fromTick + 1).toDouble()
        val ticks = (to - from + 1).toDouble()
        if (m.toAim && st.leapSet && mover != null) {
            // A leap closes the remaining distance to its landing point in the ticks left, so it arrives exactly on time.
            val frac = ticks / (m.toTick - from + 1).toDouble()
            dx += (st.leapX - (mover.position.pixelX + moverTile / 2.0)) * frac
            dy += (st.leapY - (mover.position.pixelY + moverTile / 2.0)) * frac
            continue
        }
        val forward = m.forwardPixels * ticks / span
        val side = m.sidePixels * ticks / span
        dx += st.fx * forward + (-st.fy) * side
        dy += st.fy * forward + st.fx * side
    }
    if (dx == 0.0 && dy == 0.0) return
    val player = sim.players[charId] ?: return
    if (player.statusEffects.any { it.type == StatusEffectType.ROOT }) return
    val map = sim.maps[player.position.mapId] ?: return
    val half = map.tileSize / 2.0
    // A fast move (a rush or a leap) goes in short sub-steps, each checked, so it can neither skip a thin wall nor pass through a body.
    val steps = maxOf(1, StrictMath.ceil(StrictMath.sqrt(dx * dx + dy * dy) / 20.0).toInt())
    val dir = ActionCombatRules.nearestDirection(dx, dy)
    var cur = player
    for (k in 1..steps) {
        val newX = cur.position.pixelX + (dx / steps).toFloat()
        val newY = cur.position.pixelY + (dy / steps).toFloat()
        // In a seamless world a tile beyond the edge is a real tile of the map next door (the player is handed over at the end of the tick).
        val seamless = sim.layout.isPlaced(map.id)
        val toTile = if (seamless) com.morgana.domain.spatial.TileCoord(StrictMath.floor((newX + half) / map.tileSize).toInt(), StrictMath.floor((newY + half) / map.tileSize).toInt())
            else com.morgana.domain.spatial.TileCoord(((newX + half) / map.tileSize).toInt().coerceAtLeast(0), ((newY + half) / map.tileSize).toInt().coerceAtLeast(0))
        val from = cur.position.tileCoord
        if (toTile != from) {
            // A leap goes over bodies (it lands among the monsters it spins at); walls still stop it.
            val blockedByBody = skill.moves.none { it.toAim } && sim.bodyAtTileThrough(map, toTile.x, toTile.y, includePlayers = false)
            if (blockedByBody || !sim.walkableThrough(map, from, toTile, dir, isNpc = false)) break
        }
        cur = cur.copy(position = cur.position.withPixels(newX, newY, map.tileSize))
    }
    if (cur === player) return
    sim.players[charId] = cur
    out.add(WorldSimulationEvent.PlayerMoved(cur, map.id, map.id))
    out.add(WorldSimulationEvent.CharacterUpdated(cur))
}

// ---- defence (called by the engine when a monster or a boss zone damages a player) ----

/**
 * What a hit of [damage] from ([sourceX], [sourceY]) in tile coordinates does to [player]: nothing while an `INVULNERABLE`
 * window is open, less while a guard faces it (the guard pays its block cost per hit and breaks when it cannot), else all of it.
 */
internal fun ActionCombatModule.incomingDamageImpl(sim: WorldSimulation, player: CharacterState, sourceTileX: Int, sourceTileY: Int, damage: Int, out: MutableList<WorldSimulationEvent>): Int {
    val st = sim.actionStates[player.id] ?: return damage
    val skill = sim.actionSkills[st.skillId] ?: return damage
    val t = (sim.currentTick - st.start).toInt()
    if (ActionCombatRules.hasArmor(skill, t, SkillArmorType.INVULNERABLE)) {
        out.add(WorldSimulationEvent.FloatingTextEmitted(player.position.mapId, player.position.tileX, player.position.tileY, "Dodge!", "MISS_DODGE", "#38BDF8"))
        chargeMomentum(sim, player, st, out)
        return 0
    }
    val guard = skill.guard ?: return damage
    val active = t >= skill.startupTicks && (t < skill.startupTicks + skill.activeTicks || st.holdUntil > sim.currentTick)
    if (!active) return damage
    val ts = sim.maps[player.position.mapId]?.tileSize ?: 32
    val inArc = ActionCombatRules.inGuardArc(
        guard.arcDegrees, player.position.pixelX + ts / 2.0, player.position.pixelY + ts / 2.0, st.fx, st.fy, sourceTileX * ts + ts / 2.0, sourceTileY * ts + ts / 2.0
    )
    if (!inArc) return damage
    var paid = player
    for ((vital, amount) in guard.blockCosts) {
        val v = paid.vitals[vital]
        if (v == null || v.cur < amount) {
            sim.actionStates[player.id] = st.copy(skillId = 0, holdUntil = 0L)
            out.add(WorldSimulationEvent.FloatingTextEmitted(player.position.mapId, player.position.tileX, player.position.tileY, "Guard broken!", "MISS_DODGE", "#F97316"))
            return damage
        }
        paid = paid.copy(vitals = paid.vitals + (vital to VitalState(v.cur - amount, v.max)))
    }
    if (paid !== player) {
        sim.players[player.id] = paid
        out.add(WorldSimulationEvent.CharacterUpdated(paid))
    }
    out.add(WorldSimulationEvent.FloatingTextEmitted(player.position.mapId, player.position.tileX, player.position.tileY, "Blocked", "MISS_DODGE", "#94A3B8"))
    return (damage.toLong() * (100 - guard.damageReductionPercent) / 100).toInt()
}

/**
 * A dodge that took a blow feeds the momentum meter (once per dodge, however many blows it dodged). A full meter empowers the
 * character: the upgraded skill replaces its plain skill until the time is up, and a burst and a banner announce it.
 */
internal fun ActionCombatModule.chargeMomentum(sim: WorldSimulation, player: CharacterState, st: ActionState, out: MutableList<WorldSimulationEvent>) {
    val set = sim.weaponSets[st.setId] ?: return
    val now = sim.currentTick
    if (set.empowerSkillId == 0 || set.empoweredSkillId == 0 || st.empoweredUntil > now || st.momentumFrom == st.start) return
    val baseReq = sim.actionSkills[set.empowerSkillId]?.levelReq ?: 1
    val upgReq = sim.actionSkills[set.empoweredSkillId]?.levelReq ?: 1
    if (player.level < baseReq || player.level < upgReq) return
    val ts = sim.maps[player.position.mapId]?.tileSize ?: 32
    val cx = (player.position.pixelX + ts / 2.0).toFloat()
    val cy = (player.position.pixelY + ts / 2.0).toFloat()
    var meter = st.momentum + set.momentumPerDodge
    var until = 0L
    if (meter >= 100) {
        meter = 0
        until = now + set.empowerTicks
        out.add(WorldSimulationEvent.SkillEffect(player.position.mapId, player.position.tileX, player.position.tileY, "empower_burst", cx, cy, cx, cy, 90f, 0, 14))
        out.add(WorldSimulationEvent.FloatingTextEmitted(player.position.mapId, player.position.tileX, player.position.tileY, "EMPOWERED!", "SPELL", "#FBBF24"))
    } else {
        out.add(WorldSimulationEvent.SkillEffect(player.position.mapId, player.position.tileX, player.position.tileY, "empower_pulse", cx, cy, cx, cy, 36f, 0, 6))
    }
    sim.actionStates[player.id] = st.copy(momentum = meter, momentumExpires = now + 240L, momentumFrom = st.start, empoweredUntil = until)
    out.add(WorldSimulationEvent.MomentumChanged(player.id, meter, if (until > 0L) set.empowerTicks else 0))
}
