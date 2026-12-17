package com.morgana.domain.game

import com.morgana.domain.entity.HomeAccessPolicy
import kotlinx.serialization.Serializable

/** One upgrade tier of a persisted home interior (`game.json` `housing.tiers`). */
@Serializable
data class HousingTierDefinition(
    val tier: Int,
    val name: String,
    val templateMapId: Int,
    val entryX: Int,
    val entryY: Int,
    val maxObjects: Int = 20
)

/**
 * The `housing` section of `game.json`: persisted per-owner interior instances with upgrade tiers, access policies,
 * and indoor furniture rules. Needs `worldObjects` (`worldState`) and `instancing`.
 */
@Serializable
data class HousingDefinition(
    val enabled: Boolean = true,
    val defaultAccess: HomeAccessPolicy = HomeAccessPolicy.FRIENDS,
    val furnitureKinds: List<String> = emptyList(),
    val tiers: List<HousingTierDefinition> = emptyList()
) {
    fun tier(level: Int): HousingTierDefinition? = tiers.firstOrNull { it.tier == level }

    companion object {
        const val MAX_TIERS = 20
        const val MAX_OBJECTS = 500
    }
}
