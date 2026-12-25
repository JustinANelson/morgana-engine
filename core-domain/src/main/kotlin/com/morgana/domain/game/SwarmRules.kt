package com.morgana.domain.game

import kotlinx.serialization.Serializable

/**
 * Optional configuration for lightweight swarm/horde entities (`swarm` section in `game.json`).
 * Keeps simulation pure, deterministic, and bounded for bullet-heaven / Vampire Survivors / horde modes.
 */
@Serializable
data class SwarmRulesDefinition(
    val enabled: Boolean = false,
    val maxEntitiesPerMap: Int = 512,
    val contactDamageCooldownTicks: Int = 10,
    val separationRadiusTiles: Float = 0.6f,
    val defaultSpeedTilesPerSec: Float = 3.0f
)
