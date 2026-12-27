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
import com.morgana.domain.sim.armorOf
import com.morgana.domain.sim.afterSkillHit
import com.morgana.domain.sim.applyDamageToNpc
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

/**
 * Action combat: the player fights with timed skills chained into combos instead of one attack button.
 *
 * What a character can do comes from the game's `weapon_sets` (the combo graph) and `action_skills` (timelines with hitboxes,
 * armour windows, dashes and guards). A key press arrives as an input token (`LMB`, `SHIFT+RMB`, `BACK+SPACE`, see
 * [InputTokens]) through `c_action` `input`; the plain attack counts as `LMB`. Everything else (monsters, spells, projectiles in
 * flight, regeneration, status effects) is the realtime module's, which this one wraps: monsters still fight as they do in any
 * game, and the player's moves are the skills.
 *
 * The skill's aim is fixed when it starts: the facing, or the cursor if the client sends `aimX` and `aimY` (world pixels).
 * Rules per tick (all integer ticks, one `StrictMath` cosine, the simulation's seeded random only): a hit-stop freezes the timeline,
 * hitboxes hit each target once per hit group, an edge is taken inside its window (an early press is buffered), `requiresHit`
 * edges need a connect, a guard holds until released or timed out, a dash moves the character with collision, an
 * `INVULNERABLE` window dodges every hit and a `SUPER_ARMOR` window shrugs off stun and root.
 *
 * Replays: the state lives in `WorldSimulation.actionStates` and is part of the state hash.
 */
class ActionCombatModule(private val base: CombatModule = RealtimeCombatModule()) : CombatModule {
    override val id: String get() = ID

    override fun tickProjectiles(sim: WorldSimulation, out: MutableList<WorldSimulationEvent>) = base.tickProjectiles(sim, out)

    override fun tickPlayers(sim: WorldSimulation, out: MutableList<WorldSimulationEvent>) {
        base.tickPlayers(sim, out)
        for (charId in sim.actionStates.keys.toList()) step(sim, charId, out)
    }

    override fun onPlayerAttack(sim: WorldSimulation, characterId: String): List<WorldSimulationEvent> = input(sim, characterId, "LMB", null)

    override fun onPlayerCastSpell(
        sim: WorldSimulation,
        characterId: String,
        spellId: Int,
        targetEntityId: String?,
        targetTileX: Int,
        targetTileY: Int
    ): List<WorldSimulationEvent> = base.onPlayerCastSpell(sim, characterId, spellId, targetEntityId, targetTileX, targetTileY)

    override fun handleAction(sim: WorldSimulation, characterId: String, actionId: String, params: Map<String, String>): CombatActionResult =
        when (actionId.lowercase()) {
            "input" -> {
                val token = params["token"]?.let { InputTokens.canonical(it) }
                val aimX = params["aimX"]?.toDoubleOrNull()?.takeIf { it.isFinite() && StrictMath.abs(it) < 1.0e7 }
                val aimY = params["aimY"]?.toDoubleOrNull()?.takeIf { it.isFinite() && StrictMath.abs(it) < 1.0e7 }
                CombatActionResult(true, if (token == null) emptyList() else input(sim, characterId, token, if (aimX != null && aimY != null) aimX to aimY else null))
            }
            "release" -> {
                release(sim, characterId)
                CombatActionResult(true)
            }
            "attack" -> CombatActionResult(true, onPlayerAttack(sim, characterId))
            "skill" -> {
                val skillId = params["skillId"]?.toIntOrNull() ?: 0
                val aimX = params["aimX"]?.toDoubleOrNull()?.takeIf { it.isFinite() && StrictMath.abs(it) < 1.0e7 }
                val aimY = params["aimY"]?.toDoubleOrNull()?.takeIf { it.isFinite() && StrictMath.abs(it) < 1.0e7 }
                CombatActionResult(true, itemSkill(sim, characterId, skillId, if (aimX != null && aimY != null) aimX to aimY else null))
            }
            else -> base.handleAction(sim, characterId, actionId, params)
        }

    // ---- input ----

    private fun input(sim: WorldSimulation, charId: String, token: String, aim: Pair<Double, Double>?): List<WorldSimulationEvent> {
        val player = sim.players[charId] ?: return emptyList()
        if (!player.isAlive(sim.game.lifeVitalId) || player.isGhost || player.statusEffects.any { it.preventsActions }) return emptyList()
        val out = mutableListOf<WorldSimulationEvent>()
        val state = sim.actionStates[charId] ?: ActionState()
        val next = handleInput(sim, player, state, token, aim, fromBuffer = false, out)
        if (next != null) sim.actionStates[charId] = next
        return out
    }

    /**
     * Starts [skillId] when the character's worn gear grants it (`ItemDefinition.grantedActionSkillIds`) or they have learned it
     * from gear, from neutral or once the running skill reaches its cancel point. Each use of a granted skill not yet learned
     * counts toward the highest `skillLearnUses` among the worn items that grant it; reaching it keeps the skill for good.
     */
    private fun itemSkill(sim: WorldSimulation, charId: String, skillId: Int, aim: Pair<Double, Double>?): List<WorldSimulationEvent> {
        val player = sim.players[charId] ?: return emptyList()
        if (!player.isAlive(sim.game.lifeVitalId) || player.isGhost || player.statusEffects.any { it.preventsActions }) return emptyList()
        val granting = ActionCombatRules.itemsGrantingSkill(sim.items, player, skillId)
        if (granting.isEmpty() && skillId !in player.learnedItemSkillIds) return emptyList()
        val state = sim.actionStates[charId] ?: ActionState()
        if (state.skillId != 0) {
            val running = sim.actionSkills[state.skillId]
            if (running != null && (sim.currentTick - state.start).toInt() < ActionCombatRules.cancelTick(running)) return emptyList()
        }
        if (state.setId == 0 || sim.weaponSets[state.setId] == null) {
            val wt = player.equipment.equipped[EquipmentSlot.WEAPON]?.itemId?.let { sim.items[it]?.weaponType }.orEmpty()
            val chosen = ActionCombatRules.chooseSet(sim.weaponSets, player.classId, player.level, wt) ?: return emptyList()
            if (state.setId != chosen.id) sim.actionStates[charId] = state.copy(setId = chosen.id, skillId = 0, hit = false)
        }
        val out = mutableListOf<WorldSimulationEvent>()
        val next = startSkill(sim, player, sim.actionStates[charId] ?: state, skillId, aim, out) ?: return out
        sim.actionStates[charId] = next
        val learnAt = granting.maxOfOrNull { it.skillLearnUses } ?: 0
        if (learnAt > 0 && skillId !in player.learnedItemSkillIds) {
            val current = sim.players[charId] ?: return out
            val uses = (current.itemSkillUses[skillId] ?: 0) + 1
            if (uses >= learnAt) {
                val learned = current.copy(learnedItemSkillIds = current.learnedItemSkillIds + skillId, itemSkillUses = current.itemSkillUses - skillId)
                sim.players[charId] = learned
                out.add(WorldSimulationEvent.CharacterUpdated(learned))
                val name = sim.actionSkills[skillId]?.name ?: "a skill"
                out.add(sim.tellPlayer(current, "Learned $name! You can use it without the gear now.", "GOOD"))
                out.add(WorldSimulationEvent.FloatingTextEmitted(
                    mapId = current.position.mapId, tileX = current.position.tileX, tileY = current.position.tileY,
                    text = "Learned: $name", category = "LEVEL_UP", colorHex = "#FBBF24"
                ))
            } else {
                sim.players[charId] = current.copy(itemSkillUses = current.itemSkillUses + (skillId to uses))
                if (uses == 1 || uses % 5 == 0 || uses == learnAt - 1) {
                    val name = sim.actionSkills[skillId]?.name ?: "skill"
                    out.add(sim.tellPlayer(current, "Skill mastery: $name ($uses/$learnAt uses).", "INFO"))
                    out.add(WorldSimulationEvent.FloatingTextEmitted(
                        mapId = current.position.mapId, tileX = current.position.tileX, tileY = current.position.tileY,
                        text = "$name $uses/$learnAt", category = "SCRIPT", colorHex = "#67E8F9"
                    ))
                }
            }
        }
        return out
    }

    private fun release(sim: WorldSimulation, charId: String) {
        val st = sim.actionStates[charId] ?: return
        if (st.holdUntil > sim.currentTick) sim.actionStates[charId] = st.copy(holdUntil = sim.currentTick)
    }

    /** Acts on [token]; returns the new state when a skill started or the press was buffered, null when nothing changed. */
    private fun handleInput(
        sim: WorldSimulation, player: CharacterState, st: ActionState, token: String, aim: Pair<Double, Double>?,
        fromBuffer: Boolean, out: MutableList<WorldSimulationEvent>
    ): ActionState? {
        val now = sim.currentTick
        val equippedWeaponType = player.equipment.equipped[com.morgana.domain.item.EquipmentSlot.WEAPON]
            ?.itemId?.let { sim.items[it]?.weaponType }.orEmpty()
        var set: WeaponSetDefinition? = sim.weaponSets[st.setId]?.takeIf {
            it.slot == com.morgana.domain.content.WeaponSetSlot.MAIN &&
                it.levelReq <= player.level &&
                (it.classIds.isEmpty() || player.classId in it.classIds)
        }
        var state = st
        val prevSkillFinished = state.skillId == 0 || (sim.actionSkills[state.skillId]?.let { (now - state.start).toInt() >= ActionCombatRules.skillLength(it) } ?: true)
        val needWeaponSwitch = set != null && prevSkillFinished && equippedWeaponType.isNotBlank() &&
            set.weaponTypes.none { it.equals(equippedWeaponType, ignoreCase = true) }
        if (set == null || needWeaponSwitch) {
            val chosen = ActionCombatRules.chooseSet(sim.weaponSets, player.classId, player.level, equippedWeaponType)
            if (chosen != null) {
                set = chosen
                if (state.setId != chosen.id) state = state.copy(setId = chosen.id, skillId = 0, hit = false)
            } else if (set == null) {
                return null
            }
        }
        if (state.skillId != 0) {
            val skill = sim.actionSkills[state.skillId]
            if (skill != null) {
                val t = (now - state.start).toInt()
                val cancel = ActionCombatRules.cancelTick(skill)
                val edge = ActionCombatRules.findEdge(set, state.skillId, token, state.hit)
                if (edge != null && t >= cancel && t <= cancel + edge.windowTicks) return startSkill(sim, player, state, edge.toSkillId, aim, out)
                val any = ActionCombatRules.findEdge(set, state.skillId, token, null)
                // Holding the attack button sends its follow-up over and over: that must not push out another skill already queued.
                val queued = state.bufferedToken?.let { ActionCombatRules.findEntry(set, it)?.skillId }
                val keepsQueued = queued != null && queued != ActionCombatRules.findEntry(set, token)?.skillId &&
                    now - state.bufferedAt <= set.inputBufferTicks
                if (any != null && t < cancel && cancel - t <= set.inputBufferTicks && !fromBuffer) {
                    if (keepsQueued && token.equals(set.entries.firstOrNull()?.input, ignoreCase = true)) return if (state != st) state else null
                    return state.copy(
                        bufferedToken = token, bufferedAt = now,
                        bufferedAimX = aim?.first ?: 0.0, bufferedAimY = aim?.second ?: 0.0, bufferedAimSet = aim != null
                    )
                }
                val length = ActionCombatRules.skillLength(skill)
                if (t < length) {
                    // Any other entry skill (e.g. a ranged skill or dodge) can cancel out of recovery frames (t >= cancel)
                    // or buffer cleanly when pressed slightly early, instead of being silently dropped.
                    val entry = if (any == null) ActionCombatRules.findEntry(set, token) else null
                    if (entry != null) {
                        val upgraded = set.empowerSkillId != 0 && set.empoweredSkillId != 0 && entry.skillId == set.empowerSkillId && state.empoweredUntil > now
                        val targetSkillId = if (upgraded) set.empoweredSkillId else entry.skillId
                        val isDifferentSkill = targetSkillId != state.skillId
                        if (isDifferentSkill && t >= cancel) {
                            return startEntry(sim, player, set, state, entry, aim, out) ?: if (state != st) state else null
                        }
                        val readyTick = if (isDifferentSkill) cancel else length
                        if (t < readyTick && readyTick - t <= set.inputBufferTicks && !fromBuffer) {
                            val hasDifferentBuffered = state.bufferedToken != null &&
                                ActionCombatRules.findEntry(set, state.bufferedToken)?.skillId != state.skillId
                            if (isDifferentSkill || !hasDifferentBuffered) {
                                return state.copy(
                                    bufferedToken = token, bufferedAt = now,
                                    bufferedAimX = aim?.first ?: 0.0, bufferedAimY = aim?.second ?: 0.0, bufferedAimSet = aim != null
                                )
                            }
                        }
                    }
                    return if (state != st) state else null
                }
            }
        }
        val entry = ActionCombatRules.findEntry(set, token)
        if (entry != null) {
            return startEntry(sim, player, set, state, entry, aim, out)
        }
        if ((token.equals("F", ignoreCase = true) || token.equals("ULT", ignoreCase = true)) &&
            player.equippedUltimateSkillId > 0 &&
            player.equippedUltimateSkillId in player.learnedUltimateSkillIds
        ) {
            return startSkill(sim, player, state, player.equippedUltimateSkillId, aim, out)
        }
        return if (state != st) state else null
    }

    private fun startEntry(
        sim: WorldSimulation,
        player: CharacterState,
        set: WeaponSetDefinition,
        state: ActionState,
        entry: com.morgana.domain.content.ComboEntry,
        aim: Pair<Double, Double>?,
        out: MutableList<WorldSimulationEvent>
    ): ActionState? {
        val now = sim.currentTick
        // An empowered character's upgraded skill replaces the plain one.
        val upgraded = set.empowerSkillId != 0 && set.empoweredSkillId != 0 && entry.skillId == set.empowerSkillId && state.empoweredUntil > now
        val started = startSkill(sim, player, state, if (upgraded) set.empoweredSkillId else entry.skillId, aim, out)
        if (upgraded && set.empowerOnCrit && started != null) {
            // A crit-armed transformation is spent when it is cast.
            out.add(WorldSimulationEvent.MomentumChanged(player.id, 0, 0))
            return started.copy(empoweredUntil = 0L, armReadyAt = now + set.empowerCooldownTicks)
        }
        return started
    }

    private fun startSkill(
        sim: WorldSimulation, player: CharacterState, st: ActionState, skillId: Int, aim: Pair<Double, Double>?, out: MutableList<WorldSimulationEvent>
    ): ActionState? {
        val skill = sim.actionSkills[skillId] ?: return null
        val now = sim.currentTick
        if (skill.levelReq > player.level) return null
        if (skill.weaponProficiencyLevelReq > 0 && sim.game.definition.weaponProficiency?.enabled == true) {
            val equippedWt = player.equipment.getActive(EquipmentSlot.WEAPON, sim.game.definition.gearRules)
                ?.let { sim.items[it.itemId]?.weaponType }
                .orEmpty()
            if (equippedWt.isBlank() || player.weaponProficiencyLevel(equippedWt) < skill.weaponProficiencyLevelReq) {
                return null
            }
        }
        val readyAt = st.cooldowns[skillId] ?: 0L
        if (now < readyAt) {
            out.add(WorldSimulationEvent.ActionSkillCooldownStarted(player.id, skillId, (readyAt - now).toInt()))
            return null
        }
        for ((vital, amount) in skill.costs) {
            if ((player.vitals[vital]?.cur ?: 0) < amount) {
                out.add(notice(player, "Not enough $vital"))
                return null
            }
        }
        var updated = player
        for (vital in skill.costs.keys.sorted()) {
            val v = updated.vitals[vital] ?: continue
            updated = updated.copy(vitals = updated.vitals + (vital to v.copy(cur = (v.cur - skill.costs.getValue(vital)).coerceAtLeast(0))))
        }
        val tileSize = sim.maps[player.position.mapId]?.tileSize ?: 32
        val cx = player.position.pixelX + tileSize / 2.0
        val cy = player.position.pixelY + tileSize / 2.0
        val vector = aim?.let { ActionCombatRules.aimVector(cx, cy, it.first, it.second) } ?: ActionCombatRules.facingVector(player.position.direction)
        val facing = ActionCombatRules.nearestDirection(vector.first, vector.second)
        if (facing != updated.position.direction || updated != player) {
            updated = updated.copy(position = updated.position.copy(direction = facing))
            sim.players[player.id] = updated
            out.add(WorldSimulationEvent.CharacterUpdated(updated))
        }
        if (skill.animationId > 0) {
            val ground = skill.hitboxes.firstOrNull { it.groundTarget }
            val (animTileX, animTileY) = if (ground != null) {
                var gx = (aim?.first ?: (cx + vector.first * ground.maxRangePixels * 0.6)) - cx
                var gy = (aim?.second ?: (cy + vector.second * ground.maxRangePixels * 0.6)) - cy
                val dist = StrictMath.sqrt(gx * gx + gy * gy)
                if (ground.maxRangePixels > 0 && dist > ground.maxRangePixels && dist > 1e-6) {
                    gx = gx / dist * ground.maxRangePixels
                    gy = gy / dist * ground.maxRangePixels
                }
                ((cx + gx) / tileSize).toInt() to ((cy + gy) / tileSize).toInt()
            } else {
                updated.position.tileX to updated.position.tileY
            }
            out.add(WorldSimulationEvent.AnimationTriggered(updated.position.mapId, animTileX, animTileY, skill.animationId))
        }
        for (name in skill.effect.split(',').map { it.trim() }.filter { it.isNotEmpty() }) out.add(skillEffect(sim, updated, skill, name, cx, cy, vector, aim, tileSize))
        val guard = skill.guard
        // A leap lands on the aimed point, held within the move's range of where the skill began.
        val leapMove = skill.moves.firstOrNull { it.toAim }
        var leapX = 0.0
        var leapY = 0.0
        if (leapMove != null) {
            var lx = aim?.let { it.first - cx } ?: (vector.first * leapMove.maxPixels * 0.5)
            var ly = aim?.let { it.second - cy } ?: (vector.second * leapMove.maxPixels * 0.5)
            val len = StrictMath.sqrt(lx * lx + ly * ly)
            if (leapMove.maxPixels > 0 && len > leapMove.maxPixels && len > 1e-6) {
                lx = lx / len * leapMove.maxPixels
                ly = ly / len * leapMove.maxPixels
            } else if (len < leapMove.minPixels) {
                // Too close to be a jump: go the minimum distance the same way (the facing when the aim is right on top of us).
                val ux = if (len > 1e-6) lx / len else vector.first
                val uy = if (len > 1e-6) ly / len else vector.second
                lx = ux * leapMove.minPixels
                ly = uy * leapMove.minPixels
            }
            leapX = cx + lx
            leapY = cy + ly
        }
        if (skill.cooldownTicks > 0) {
            out.add(WorldSimulationEvent.ActionSkillCooldownStarted(player.id, skillId, skill.cooldownTicks))
        }
        return st.copy(
            leapX = leapX, leapY = leapY, leapSet = leapMove != null, electrified = false,
            skillId = skillId, start = now, done = -1, hit = false, hits = emptySet(), groupCounts = emptyMap(), freeze = 0,
            fx = vector.first, fy = vector.second, bufferedToken = null, bufferedAt = 0L, bufferedAimX = 0.0, bufferedAimY = 0.0, bufferedAimSet = false, movedTo = -1,
            aimX = aim?.first ?: 0.0, aimY = aim?.second ?: 0.0, aimSet = aim != null,
            holdUntil = if (guard != null && guard.maxHoldTicks > 0) now + skill.startupTicks + guard.maxHoldTicks else 0L,
            cooldowns = if (skill.cooldownTicks > 0) st.cooldowns + (skillId to now + skill.cooldownTicks) else st.cooldowns
        )
    }

    /** The built-in visual for a skill that is starting: where it goes (the ground point, the leap, or the dash's end) and its timing. */
    private fun skillEffect(
        sim: WorldSimulation, player: CharacterState, skill: ActionSkillDefinition, effectName: String, cx: Double, cy: Double,
        vector: Pair<Double, Double>, aim: Pair<Double, Double>?, tileSize: Int
    ): WorldSimulationEvent.SkillEffect {
        var toX = cx
        var toY = cy
        val ground = skill.hitboxes.firstOrNull { it.groundTarget }
        val leap = skill.moves.firstOrNull { it.toAim }
        if (ground != null) {
            var gx = (aim?.first ?: (cx + vector.first * ground.maxRangePixels * 0.6)) - cx
            var gy = (aim?.second ?: (cy + vector.second * ground.maxRangePixels * 0.6)) - cy
            val dist = StrictMath.sqrt(gx * gx + gy * gy)
            if (ground.maxRangePixels > 0 && dist > ground.maxRangePixels && dist > 1e-6) {
                gx = gx / dist * ground.maxRangePixels
                gy = gy / dist * ground.maxRangePixels
            }
            toX = cx + gx
            toY = cy + gy
        } else if (leap != null) {
            var lx = aim?.let { it.first - cx } ?: (vector.first * leap.maxPixels * 0.5)
            var ly = aim?.let { it.second - cy } ?: (vector.second * leap.maxPixels * 0.5)
            val len = StrictMath.sqrt(lx * lx + ly * ly)
            if (leap.maxPixels > 0 && len > leap.maxPixels && len > 1e-6) { lx = lx / len * leap.maxPixels; ly = ly / len * leap.maxPixels }
            else if (len < leap.minPixels) {
                val ux = if (len > 1e-6) lx / len else vector.first
                val uy = if (len > 1e-6) ly / len else vector.second
                lx = ux * leap.minPixels
                ly = uy * leap.minPixels
            }
            toX = cx + lx
            toY = cy + ly
        } else {
            val forward = skill.moves.sumOf { it.forwardPixels }.toDouble()
            toX = cx + vector.first * forward
            toY = cy + vector.second * forward
        }
        val first = skill.hitboxes.minOfOrNull { it.fromTick } ?: 0
        val last = skill.hitboxes.maxOfOrNull { it.toTick } ?: first
        val radius = skill.hitboxes.maxOfOrNull { it.radiusPixels } ?: 0
        return WorldSimulationEvent.SkillEffect(
            mapId = player.position.mapId, tileX = player.position.tileX, tileY = player.position.tileY, effect = effectName,
            fromX = cx.toFloat(), fromY = cy.toFloat(), toX = toX.toFloat(), toY = toY.toFloat(), radius = radius.toFloat(),
            delayTicks = first, spanTicks = (last - first).coerceAtLeast(1), sourceId = player.id
        )
    }

    // ---- the tick ----

    private fun step(sim: WorldSimulation, charId: String, out: MutableList<WorldSimulationEvent>) {
        val now = sim.currentTick
        val player = sim.players[charId]
        val stored = sim.actionStates[charId]
        if (player == null || stored == null) { sim.actionStates.remove(charId); return }
        var st: ActionState = stored
        if (!player.isAlive(sim.game.lifeVitalId) || player.isGhost) { sim.actionStates.remove(charId); return }
        // Momentum fades if it is not fed, and an empowerment ends when its time is up.
        if (st.empoweredUntil != 0L && now >= st.empoweredUntil) {
            st = st.copy(empoweredUntil = 0L, armReadyAt = now + (sim.weaponSets[st.setId]?.empowerCooldownTicks ?: 0))
            out.add(WorldSimulationEvent.MomentumChanged(charId, st.momentum, 0))
        }
        if (st.momentum > 0 && now >= st.momentumExpires) {
            st = st.copy(momentum = 0)
            out.add(WorldSimulationEvent.MomentumChanged(charId, 0, if (st.empoweredUntil > now) (st.empoweredUntil - now).toInt() else 0))
        }
        val skill = sim.actionSkills[st.skillId]
        if (st.skillId != 0 && skill == null) st = st.copy(skillId = 0)
        if (skill == null || st.skillId == 0) { finish(sim, charId, st); return }

        var current = player
        val t0 = (now - st.start).toInt()
        // A stun ends the skill unless a super-armour or invulnerable window is shrugging it off;
        // a root only prevents dash/leap movement (in applyMoves), not attacking or firing ranged skills.
        if (current.statusEffects.any { it.type == StatusEffectType.STUN }) {
            if (ActionCombatRules.hasArmor(skill, t0, SkillArmorType.SUPER_ARMOR) || ActionCombatRules.hasArmor(skill, t0, SkillArmorType.INVULNERABLE)) {
                current = current.copy(statusEffects = current.statusEffects.filterNot { it.type == StatusEffectType.STUN || it.type == StatusEffectType.ROOT })
                sim.players[charId] = current
                out.add(WorldSimulationEvent.CharacterUpdated(current))
            } else {
                sim.actionStates[charId] = st.copy(skillId = 0, bufferedToken = null, bufferedAt = 0L, bufferedAimSet = false, holdUntil = 0L)
                return
            }
        } else if (current.statusEffects.any { it.type == StatusEffectType.ROOT } &&
            (ActionCombatRules.hasArmor(skill, t0, SkillArmorType.SUPER_ARMOR) || ActionCombatRules.hasArmor(skill, t0, SkillArmorType.INVULNERABLE))
        ) {
            current = current.copy(statusEffects = current.statusEffects.filterNot { it.type == StatusEffectType.ROOT })
            sim.players[charId] = current
            out.add(WorldSimulationEvent.CharacterUpdated(current))
        }

        if (st.freeze > 0) {
            sim.actionStates[charId] = st.copy(freeze = st.freeze - 1, start = st.start + 1)
            return
        }
        // A held guard keeps its timeline at the end of the start-up while the key is down (until released or timed out); the guard is up the whole time.
        val holding = skill.guard != null && st.holdUntil > now && t0 >= skill.startupTicks
        if (holding) {
            st = st.copy(start = now - skill.startupTicks) // the timeline waits at the end of the start-up
        }
        val length = ActionCombatRules.skillLength(skill)
        val t = (now - st.start).toInt()
        val last = minOf(t, length)
        for (u in st.done + 1..last) st = evalHitboxes(sim, current, st, skill, u, out)
        st = st.copy(done = maxOf(st.done, last))
        applyMoves(sim, charId, st, skill, last, out)
        st = st.copy(movedTo = maxOf(st.movedTo, last))

        val buffered = st.bufferedToken
        if (buffered != null) {
            val set = sim.weaponSets[st.setId]
            val sameSkillEntry = set != null &&
                ActionCombatRules.findEdge(set, st.skillId, buffered, null) == null &&
                ActionCombatRules.findEntry(set, buffered)?.skillId == st.skillId
            val readyTick = if (sameSkillEntry) length else ActionCombatRules.cancelTick(skill)
            if (set == null || now - st.bufferedAt > set.inputBufferTicks) {
                st = st.copy(bufferedToken = null, bufferedAt = 0L, bufferedAimX = 0.0, bufferedAimY = 0.0, bufferedAimSet = false)
            } else if (t >= readyTick) {
                val bufAim = if (st.bufferedAimSet) st.bufferedAimX to st.bufferedAimY else null
                st = st.copy(bufferedToken = null, bufferedAt = 0L, bufferedAimX = 0.0, bufferedAimY = 0.0, bufferedAimSet = false)
                val live = sim.players[charId] ?: current
                st = handleInput(sim, live, st, buffered, bufAim, fromBuffer = true, out) ?: st
            }
        }
        if (st.skillId == skill.id && t > length + sim.game.definition.gameplayTuning.actionComboGraceTicks) st = st.copy(skillId = 0, hit = false)
        finish(sim, charId, st)
    }

    /** Stores [st], or forgets the character once nothing is left to remember. */
    internal fun finish(sim: WorldSimulation, charId: String, st: ActionState) {
        val now = sim.currentTick
        val cooldowns = st.cooldowns.filterValues { it > now }
        if (st.skillId == 0 && cooldowns.isEmpty() && st.momentum == 0 && st.empoweredUntil <= now) sim.actionStates.remove(charId)
        else sim.actionStates[charId] = st.copy(cooldowns = cooldowns)
    }

    // ---- hitboxes ----

    /** A crit by a free-flight arrow (resolved outside the character's own tick) arms the transformation the same way. */
    fun projectileCrit(sim: WorldSimulation, player: CharacterState, out: MutableList<WorldSimulationEvent>) =
        projectileCritImpl(sim, player, out)

    /**
     * What a hit of [damage] from ([sourceX], [sourceY]) in tile coordinates does to [player]: nothing while an INVULNERABLE
     * window is open, less while a guard faces it (the guard pays its block cost per hit and breaks when it cannot), else all of it.
     */
    fun incomingDamage(sim: WorldSimulation, player: CharacterState, sourceTileX: Int, sourceTileY: Int, damage: Int, out: MutableList<WorldSimulationEvent>): Int =
        incomingDamageImpl(sim, player, sourceTileX, sourceTileY, damage, out)

    internal fun notice(player: CharacterState, text: String) =
        WorldSimulationEvent.FloatingTextEmitted(player.position.mapId, player.position.tileX, player.position.tileY, text, "MISS_DODGE", "#94A3B8")

    companion object {
        const val ID = "action"
    }
}

/**
 * The damage a player takes from a monster, a boss zone or a monster's projectile after action-combat defence: an `INVULNERABLE`
 * window takes none, a guard takes less. Other combat modules leave [damage] alone.
 */
internal fun WorldSimulation.actionCrit(player: CharacterState, out: MutableList<WorldSimulationEvent>) {
    (combat as? ActionCombatModule)?.projectileCrit(this, player, out)
}

internal fun WorldSimulation.actionDefence(player: CharacterState, sourceTileX: Int, sourceTileY: Int, damage: Int, out: MutableList<WorldSimulationEvent>, fromMonster: Boolean = true): Int {
    val met = if (fromMonster) armoured(player, damage) else damage
    return shielded(player, (combat as? ActionCombatModule)?.incomingDamage(this, player, sourceTileX, sourceTileY, met, out) ?: met)
}

/** A monster's hit of [damage] after the game's `combat.damageTaken` formula: the player's gear and attributes against it. */
private fun WorldSimulation.armoured(player: CharacterState, damage: Int): Int {
    if (damage <= 0 || !game.hasDamageTaken) return damage
    return game.damageTaken(player.effectiveAttributes(game, items), damage.toLong(), armorOf(player).toLong()).coerceAtMost(Int.MAX_VALUE.toLong()).toInt()
}

/** [damage] after the character's `SHIELD` status effect, in a game whose `tuning.shieldStatusBlocksPercent` is on. */
internal fun WorldSimulation.shielded(player: CharacterState, damage: Int): Int {
    if (damage <= 0 || !game.definition.gameplayTuning.shieldStatusBlocksPercent) return damage
    val percent = player.statusEffects.filter { it.type == com.morgana.domain.stats.StatusEffectType.SHIELD }.maxOfOrNull { it.magnitude }?.coerceIn(0, 90) ?: 0
    return (damage.toLong() * (100 - percent) / 100).toInt().coerceAtLeast(1)
}
