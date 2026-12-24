package com.morgana.domain.systems

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.TurnRulesDefinition
import com.morgana.domain.game.TurnState
import com.morgana.domain.sim.ActionGate
import com.morgana.domain.sim.ChatCommandHandler
import com.morgana.domain.sim.GameSystem
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.sim.PlayerActivity
import com.morgana.domain.sim.TickParticipant
import com.morgana.domain.sim.TickStage
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.sim.isOn
import com.morgana.domain.sim.tellPlayer

/**
 * Deterministic turn/phase engine (ADR 0018 system): tracks per-map round, named phase,
 * active participant order, turn timer, action gating off-turn, and `/turn` / `/endturn`.
 */
object TurnSystem : GameSystem, TickParticipant, ActionGate, ChatCommandHandler {
    override val key: String = OptionalModule.TURN_ENGINE.configKey
    override val stage: TickStage = TickStage.AFTER_NPCS

    private fun rules(sim: WorldSimulation): TurnRulesDefinition? =
        sim.game.definition.turns?.takeIf { it.enabled && it.phases.isNotEmpty() }

    override fun blocks(sim: WorldSimulation, characterId: String, activity: PlayerActivity): Boolean {
        if (activity != PlayerActivity.MOVE && activity != PlayerActivity.ATTACK && activity != PlayerActivity.CAST) return false
        val r = rules(sim) ?: return false
        if (!r.blockActionsOffTurn) return false
        val player = sim.players[characterId] ?: return false
        val state = sim.turnStates[player.position.mapId] ?: return false
        return if (state.activeParticipantId.isNotEmpty()) {
            state.activeParticipantId != characterId
        } else {
            state.phase != r.phases.first()
        }
    }

    override fun onTick(sim: WorldSimulation, out: MutableList<WorldSimulationEvent>) {
        if (sim.turnStates.isEmpty()) return
        val r = rules(sim) ?: return
        val mapIds = sim.turnStates.keys.sorted()
        for (mapId in mapIds) {
            val state = sim.turnStates[mapId] ?: continue
            if (state.ticksRemaining > 0) {
                val next = state.copy(ticksRemaining = state.ticksRemaining - 1)
                sim.turnStates[mapId] = next
                if (next.ticksRemaining <= 0 && r.autoAdvance) {
                    advanceTurn(sim, mapId, out)
                }
            }
        }
    }

    override fun handle(
        sim: WorldSimulation,
        player: CharacterState,
        parts: List<String>,
        out: MutableList<WorldSimulationEvent>
    ): Boolean {
        val cmd = parts.firstOrNull()?.lowercase() ?: return false
        if (cmd != "turn" && cmd != "endturn") return false
        if (!sim.isOn(this)) return false
        val r = rules(sim)
        if (r == null) {
            out.add(sim.tellPlayer(player, "Turns are not enabled in this game.", "WARNING"))
            return true
        }
        val mapId = player.position.mapId
        val state = sim.turnStates[mapId]
        if (cmd == "turn") {
            if (state == null) {
                out.add(sim.tellPlayer(player, "No active turn sequence on this map."))
            } else {
                val who = state.activeParticipantId.ifEmpty { state.phase }
                val secs = (state.ticksRemaining + 19) / 20
                out.add(sim.tellPlayer(player, "Round ${state.round} | Phase: ${state.phase} | Active: $who (${secs}s)"))
            }
            return true
        }
        if (state == null) {
            out.add(sim.tellPlayer(player, "No active turn sequence on this map.", "WARNING"))
            return true
        }
        val allowed = if (state.activeParticipantId.isNotEmpty()) {
            state.activeParticipantId == player.id
        } else {
            state.phase == r.phases.first()
        }
        if (!allowed) {
            out.add(sim.tellPlayer(player, "It is not your turn.", "WARNING"))
            return true
        }
        advanceTurn(sim, mapId, out)
        return true
    }

    fun startTurns(
        sim: WorldSimulation,
        mapId: Int,
        participants: List<String> = emptyList(),
        startPhase: String = "",
        out: MutableList<WorldSimulationEvent> = mutableListOf()
    ): TurnState? {
        if (!sim.isOn(this)) return null
        val r = rules(sim) ?: return null
        val clean = participants.filter { it.isNotBlank() }.distinct()
        val pIdx = if (startPhase.isNotBlank()) r.phases.indexOf(startPhase).coerceAtLeast(0) else 0
        val state = TurnState(
            mapId = mapId,
            round = 1,
            phaseIndex = pIdx,
            phase = r.phases[pIdx],
            activeParticipantId = clean.firstOrNull().orEmpty(),
            participants = clean,
            ticksRemaining = r.turnDurationTicks.coerceAtLeast(10)
        )
        sim.turnStates[mapId] = state
        out.add(WorldSimulationEvent.TurnStateChanged(mapId, state))
        return state
    }

    fun advanceTurn(
        sim: WorldSimulation,
        mapId: Int,
        out: MutableList<WorldSimulationEvent> = mutableListOf()
    ): TurnState? {
        if (!sim.isOn(this)) return null
        val r = rules(sim) ?: return null
        val cur = sim.turnStates[mapId] ?: return null
        var nextRound = cur.round
        var nextPhaseIdx = cur.phaseIndex
        var nextActive = cur.activeParticipantId

        if (cur.participants.isNotEmpty()) {
            val curIdx = cur.participants.indexOf(cur.activeParticipantId)
            if (curIdx >= 0 && curIdx + 1 < cur.participants.size) {
                nextActive = cur.participants[curIdx + 1]
            } else {
                nextActive = cur.participants.first()
                nextPhaseIdx = (cur.phaseIndex + 1) % r.phases.size
                if (nextPhaseIdx == 0) nextRound += 1
            }
        } else {
            nextActive = ""
            nextPhaseIdx = (cur.phaseIndex + 1) % r.phases.size
            if (nextPhaseIdx == 0) nextRound += 1
        }
        val next = cur.copy(
            round = nextRound,
            phaseIndex = nextPhaseIdx,
            phase = r.phases[nextPhaseIdx],
            activeParticipantId = nextActive,
            ticksRemaining = r.turnDurationTicks.coerceAtLeast(10)
        )
        sim.turnStates[mapId] = next
        out.add(WorldSimulationEvent.TurnStateChanged(mapId, next))
        return next
    }

    fun endTurns(
        sim: WorldSimulation,
        mapId: Int,
        out: MutableList<WorldSimulationEvent> = mutableListOf()
    ): Boolean {
        val removed = sim.turnStates.remove(mapId) ?: return false
        out.add(WorldSimulationEvent.TurnStateChanged(removed.mapId, null))
        return true
    }
}
