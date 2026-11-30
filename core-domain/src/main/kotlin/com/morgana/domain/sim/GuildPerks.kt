package com.morgana.domain.sim

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.GuildLevelDefinition

/**
 * The perks of [player]'s guild level (see `GuildDonationsDefinition`), or null when they have no guild, the game has no
 * `guildDonations` or the system is switched off. Kept in the kernel so combat and mastery can read it without reaching
 * into the systems package.
 */
internal fun WorldSimulation.guildLevelPerks(player: CharacterState): GuildLevelDefinition? {
    val rules = game.definition.guildDonations?.takeIf { it.enabled } ?: return null
    if (!modules.isEnabled(OptionalModule.GUILD_DONATIONS)) return null
    val guild = player.guildId?.let { guilds[it] } ?: return null
    return rules.level(rules.levelFor(guild.contributionPoints))
}
