package com.morgana.domain.content

import kotlinx.serialization.Serializable

/**
 * Makes an [NpcDefinition] a companion (`companion` on the NPC; behavior `FRIENDLY_ROAM`): an ally a script attaches to a
 * character with `world.set_companions` (up to the game's `maxCompanions`). A companion follows its character across maps and
 * instances, engages the nearest monster near its character, and strikes in melee or from range for `attackDamage` grown by
 * [damagePerOwnerLevelPercent] for each level its character has above the first, so it keeps pace with them. Its damage counts
 * as the character's (threat, experience, loot, quests). Monsters leave it alone. Unlike a pet it is not adopted or levelled:
 * the script decides who comes along.
 */
@Serializable
data class CompanionTraits(
    /** Tiles it lets its character walk away before it follows (1 to 10). */
    val followDistance: Int = 2,
    /** It engages a monster within this many tiles of its character (0 to 16; 0 = it never fights). */
    val engageRangeTiles: Int = 7,
    /** How close it must be to strike: 1 = melee, more = a ranged attack in a straight line of sight (1 to 10). */
    val attackRangeTiles: Int = 1,
    /** Its `attackDamage` grows by this percent for each level its character has above the first (0 to 1000). */
    val damagePerOwnerLevelPercent: Int = 10,
    /** Animation played on the target when it strikes (0 = none). */
    val attackAnimationId: Int = 0,
    /** Beyond this many tiles from its character (and not fighting) it is put back beside them (4 to 40). */
    val regroupTiles: Int = 14,
    /** Whether the companion body spawns on `SAFE_ZONE` maps (false = "meet at the gate" MMO hub mode). */
    val followInSafeZone: Boolean = true,
    /** Optional NPC id of a map resident hidden per-viewer while this companion is active (null = match by name). */
    val hidesNpcId: Int? = null
)
