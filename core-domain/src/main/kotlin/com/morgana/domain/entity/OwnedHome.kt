package com.morgana.domain.entity

import kotlinx.serialization.Serializable

/** Who may enter a character's persisted home interior. */
@Serializable
enum class HomeAccessPolicy {
    OWNER_ONLY,
    FRIENDS,
    PUBLIC
}

/** One persisted furniture or interior object inside an [OwnedHome]. */
@Serializable
data class HomeObjectRecord(
    val kind: String,
    val tileX: Int,
    val tileY: Int,
    val data: Map<String, String> = emptyMap()
)

/**
 * A character's persisted home interior: its upgrade tier, visitor access policy, explicit invitees, and placed objects.
 * Saved per owner (`homes/<ownerId>.json`) and hydrated whenever the owner's private interior instance is opened.
 */
@Serializable
data class OwnedHome(
    val ownerId: String,
    val tier: Int = 1,
    val access: HomeAccessPolicy = HomeAccessPolicy.FRIENDS,
    val invitedIds: Set<String> = emptySet(),
    val objects: List<HomeObjectRecord> = emptyList()
)
