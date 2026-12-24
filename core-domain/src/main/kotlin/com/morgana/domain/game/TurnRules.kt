package com.morgana.domain.game

import kotlinx.serialization.Serializable

/**
 * Optional deterministic turn/phase engine rules (`turns` in `game.json`).
 * Disabled by default so real-time games and replays stay unchanged.
 */
@Serializable
data class TurnRulesDefinition(
    val enabled: Boolean = false,
    val turnDurationTicks: Int = 200,
    val phases: List<String> = listOf("player", "enemy"),
    val blockActionsOffTurn: Boolean = true,
    val autoAdvance: Boolean = false
)

/**
 * Colored tile highlight overlay sent from the server/Lua to a client for tactical
 * movement ranges, attack ranges, AoE previews, or placement indicators.
 */
@Serializable
data class TileHighlight(
    val x: Int,
    val y: Int,
    val colorHex: String = "#38bdf8",
    val alpha: Float = 0.35f,
    val label: String = ""
)

/**
 * Active turn/phase state for a single map. Not persisted; hashed when non-empty.
 */
@Serializable
data class TurnState(
    val mapId: Int,
    val round: Int = 1,
    val phaseIndex: Int = 0,
    val phase: String = "player",
    val activeParticipantId: String = "",
    val participants: List<String> = emptyList(),
    val ticksRemaining: Int = 0
)
