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
                if (any != null && t < cancel && cancel - t <= set.inputBufferTicks && !fromBuffer) {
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
        if (skill.animationId > 0) out.add(WorldSimulationEvent.AnimationTriggered(updated.position.mapId, updated.position.tileX, updated.position.tileY, skill.animationId))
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
        if (st.skillId == skill.id && t > length + ActionCombatRules.COMBO_GRACE) st = st.copy(skillId = 0, hit = false)
        finish(sim, charId, st)
    }

    /** Stores [st], or forgets the character once nothing is left to remember. */
    private fun finish(sim: WorldSimulation, charId: String, st: ActionState) {
        val now = sim.currentTick
        val cooldowns = st.cooldowns.filterValues { it > now }
        if (st.skillId == 0 && cooldowns.isEmpty() && st.momentum == 0 && st.empoweredUntil <= now) sim.actionStates.remove(charId)
        else sim.actionStates[charId] = st.copy(cooldowns = cooldowns)
    }

    // ---- hitboxes ----

    private fun evalHitboxes(sim: WorldSimulation, player: CharacterState, state: ActionState, skill: ActionSkillDefinition, u: Int, out: MutableList<WorldSimulationEvent>): ActionState {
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
                if (!ActionCombatRules.inShape(shape, ox, oy, st.fx, st.fy, npc.bodyX(ts) + reachNpc.shiftTilesX * ts + ts / 2.0, npc.bodyY(ts) + reachNpc.shiftTilesY * ts + ts / 2.0, targetRadius)) continue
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
            if (sim.game.definition.worldObjects != null) {
                val structures = sim.worldObjectsOn(player.position.mapId).filter {
                    StrictMath.abs(it.tileX - originTileX) <= reach && StrictMath.abs(it.tileY - originTileY) <= reach &&
                        sim.game.definition.worldObjects?.kind(it.kind)?.attackable == true
                }.sortedBy { it.id }
                for (obj in structures) {
                    val key = "${hb.hitGroup}:${obj.id}"
                    val count = st.groupCounts[hb.hitGroup] ?: 0
                    if (key in st.hits || (hb.maxTargets > 0 && count >= hb.maxTargets)) continue
                    if (!ActionCombatRules.inShape(shape, ox, oy, st.fx, st.fy, obj.tileX * ts + ts / 2.0, obj.tileY * ts + ts / 2.0, targetRadius)) continue
                    st = st.copy(hits = st.hits + key, groupCounts = st.groupCounts + (hb.hitGroup to count + 1), hit = true)
                    val (damage, _) = damageOf(sim, sim.players[player.id] ?: player, null, hb.hit)
                    com.morgana.domain.systems.WorldStateSystem.strike(sim, sim.players[player.id] ?: player, obj, damage, out)
                    bestStop = maxOf(bestStop, hb.hit.hitStopTicks)
                }
            }
        }
        return if (bestStop > 0) st.copy(freeze = st.freeze + bestStop) else st
    }

    private fun weaponDamage(sim: WorldSimulation, player: CharacterState): Long {
        val broken = sim.game.definition.gearRules
        val weapon = player.equipment.getActive(EquipmentSlot.WEAPON, broken)
        return (player.equipment.weaponBaseDamage(weapon, sim.items, broken) + player.equipment.rolledAttackDamage(sim.items, broken) + com.morgana.domain.game.BuildBonuses.attackDamageBonus(player, sim.game.definition)).toLong()
    }

    private fun damageOf(sim: WorldSimulation, player: CharacterState, npc: MapNpcInstance?, hit: SkillHit, skillId: Int = 0): Pair<Int, Boolean> {
        if (hit.damagePercent <= 0) return 0 to false
        val attrs = player.effectiveAttributes(sim.game, sim.items)
        val defender = defenderAttributes(sim, npc)
        val eqPassives = com.morgana.domain.game.EquipmentPassiveBonuses.resolve(player, sim.game.definition, sim.items)
        // Each skill has its own chance: the agility-based one scaled by the skill, plus its flat bonus, plus gear and build.
        val critBp = (sim.game.critChanceBp(attrs).toInt() * hit.critScalePercent / 100 + player.equipment.totalCritBonusBp(sim.items, sim.game.definition.gearRules) +
            com.morgana.domain.game.BuildBonuses.critChanceBpBonus(player, sim.game.definition) + eqPassives.critChanceBpBonus + hit.critBonusBp).coerceIn(0, 10_000)
        val crit = sim.rng.rollBasisPoints(critBp)
        val weapon = weaponDamage(sim, player)
        val raw = when (hit.damageKind) {
            SkillDamageKind.MELEE -> sim.game.meleeDamage(attrs, defender, weapon, 0L, crit)
            SkillDamageKind.RANGED -> sim.game.rangedDamage(attrs, defender, weapon, 0L, 0L, crit)
            SkillDamageKind.SPELL -> sim.game.spellOutput(attrs, defender, weapon, true, false)
        }
        val weaponType = player.equipment.getActive(EquipmentSlot.WEAPON, sim.game.definition.gearRules)?.let { sim.items[it.itemId]?.weaponType }.orEmpty()
        val profMult = sim.weaponProficiencyDamageMultiplierPercent(player, weaponType)
        val skillMult = sim.skillMasteryDamageMultiplierPercent(player, skillId)
        return (raw * hit.damagePercent / 100L * profMult / 100L * skillMult / 100L).toInt().coerceAtLeast(1) to crit
    }

    private fun defenderAttributes(sim: WorldSimulation, npc: MapNpcInstance?): Map<String, Int> {
        val def = npc?.let { sim.npcs[it.npcId] }
        return sim.game.definition.attributes.associate { a -> a.id to (def?.attributes?.get(a.id) ?: a.base) }
    }

    /**
     * A critical hit by a character whose weapon set transforms a skill on crits arms the transformation (when it is not already
     * armed, and not while the transformed skill itself is the one being used, so it cannot re-arm itself).
     */
    private fun armOnCrit(sim: WorldSimulation, player: CharacterState, st: ActionState, out: MutableList<WorldSimulationEvent>): ActionState {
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
    fun projectileCrit(sim: WorldSimulation, player: CharacterState, out: MutableList<WorldSimulationEvent>) {
        val st = sim.actionStates[player.id] ?: return
        val armed = armOnCrit(sim, player, st, out)
        if (armed !== st) sim.actionStates[player.id] = armed
    }

    /** What landing one hit did: whether it was a critical hit and whether it was electrical. */
    private data class HitResult(val crit: Boolean, val electric: Boolean)

    private fun hitNpc(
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

    private fun landHit(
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
    private fun chainLightning(sim: WorldSimulation, player: CharacterState, from: MapNpcInstance, damage: Int, hit: SkillHit, out: MutableList<WorldSimulationEvent>) {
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
    private fun pulledToward(sim: WorldSimulation, npc: MapNpcInstance, attacker: CharacterState, pixels: Int): MapNpcInstance {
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
    private fun knockedBack(sim: WorldSimulation, npc: MapNpcInstance, st: ActionState, pixels: Int, awayFrom: CharacterState? = null): MapNpcInstance {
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

    private fun spawnProjectile(sim: WorldSimulation, player: CharacterState, st: ActionState, hb: SkillHitbox, out: MutableList<WorldSimulationEvent>) {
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
                actionSkillId = st.skillId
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
    private fun applyMoves(sim: WorldSimulation, charId: String, st: ActionState, skill: ActionSkillDefinition, last: Int, out: MutableList<WorldSimulationEvent>) {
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
    fun incomingDamage(sim: WorldSimulation, player: CharacterState, sourceTileX: Int, sourceTileY: Int, damage: Int, out: MutableList<WorldSimulationEvent>): Int {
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
    private fun chargeMomentum(sim: WorldSimulation, player: CharacterState, st: ActionState, out: MutableList<WorldSimulationEvent>) {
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

    private fun notice(player: CharacterState, text: String) =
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

internal fun WorldSimulation.actionDefence(player: CharacterState, sourceTileX: Int, sourceTileY: Int, damage: Int, out: MutableList<WorldSimulationEvent>): Int =
    (combat as? ActionCombatModule)?.incomingDamage(this, player, sourceTileX, sourceTileY, damage, out) ?: damage
