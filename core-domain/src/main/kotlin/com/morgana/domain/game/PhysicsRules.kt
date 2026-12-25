package com.morgana.domain.game

import kotlinx.serialization.Serializable

/**
 * Spatial kinematic physics mode configured in `game.json` (`physics.mode`).
 * - [TOP_DOWN]: default mode; kinematic physics is inert and existing top-down rules apply unchanged.
 * - [SIDE_VIEW]: 2D side-scrolling platformer physics (gravity, coyote time, jump buffering, one-way platforms, ladders).
 * - [BELT_Z]: top-down / belt-scroller horizontal plane plus continuous Z-altitude gravity/juggle/bounce physics.
 */
@Serializable
enum class PhysicsMode {
    TOP_DOWN,
    SIDE_VIEW,
    BELT_Z
}

/**
 * Tunable deterministic kinematic physics parameters (`physics` in `game.json`).
 */
@Serializable
data class PhysicsDefinition(
    val mode: PhysicsMode = PhysicsMode.TOP_DOWN,
    val gravityPxPerSec2: Float = 980f,
    val maxFallSpeedPxPerSec: Float = 520f,
    val jumpVelocityPxPerSec: Float = 340f,
    val maxRunSpeedPxPerSec: Float = 180f,
    val groundAccelPxPerSec2: Float = 1600f,
    val airAccelPxPerSec2: Float = 900f,
    val groundFrictionPxPerSec2: Float = 1800f,
    val coyoteTicks: Int = 3,
    val jumpBufferTicks: Int = 3,
    val maxAirJumps: Int = 0,
    val ladderSpeedPxPerSec: Float = 120f,
    val bouncePercent: Int = 0
)
