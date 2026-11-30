package com.morgana.domain.systems

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.GuildDocument
import com.morgana.domain.event.EventCommand
import com.morgana.domain.game.GuildDonationsDefinition
import com.morgana.domain.game.GuildLevelDefinition
import com.morgana.domain.sim.EventCommandHandler
import com.morgana.domain.sim.GameSystem
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.sim.tellPlayer
import com.morgana.domain.sim.warningNotice

/*
 * Guild donations: a member sinks crafting materials into their guild with the `guild_donate` event step instead of
 * selling them to a shop. Each unit is worth contribution points (see GuildDonationsDefinition.pointsFor); the guild's
 * lifetime total sets its level, whose perks every member enjoys, and the member's own total pays personal reward items
 * and ranks them on the guild's contributor list (`guild_contributions`). Donated items are destroyed: this is a sink.
 */
object GuildDonationSystem : EventCommandHandler, GameSystem {
    override val key: String = OptionalModule.GUILD_DONATIONS.configKey

    override fun handle(sim: WorldSimulation, characterId: String, cmd: EventCommand, out: MutableList<WorldSimulationEvent>): Boolean = when (cmd) {
        is EventCommand.GuildDonate -> { sim.donateToGuild(characterId, cmd.itemId, cmd.amount, out); true }
        EventCommand.GuildContributions -> { sim.reportGuildContributions(characterId, out); true }
        else -> false
    }
}

private fun WorldSimulation.donationRules(): GuildDonationsDefinition? = game.definition.guildDonations?.takeIf { it.enabled }

/** The guild [player] belongs to, or null with a notice in [out]. */
private fun WorldSimulation.donorGuild(player: CharacterState, out: MutableList<WorldSimulationEvent>): GuildDocument? {
    val guild = player.guildId?.let { guilds[it] }
    if (guild == null || player.id !in guild.memberRanks) {
        out.add(warningNotice(player, "Only guild members can donate to a guild."))
        return null
    }
    return guild
}

internal fun WorldSimulation.donateToGuild(characterId: String, itemId: Int, amount: Int, out: MutableList<WorldSimulationEvent>) {
    val rules = donationRules() ?: return
    val player = players[characterId] ?: return
    val guild = donorGuild(player, out) ?: return

    var inv = player.inventory
    var points = 0L
    val given = linkedMapOf<String, Int>()
    var budget = if (itemId > 0 && amount > 0) amount else Int.MAX_VALUE
    for (index in 0 until inv.maxSlots) {
        if (budget <= 0) break
        val stack = inv.getSlot(index) ?: continue
        if (itemId > 0 && stack.itemId != itemId) continue
        val def = items[stack.itemId] ?: continue
        val each = rules.pointsFor(def)
        if (each <= 0) continue
        val qty = minOf(stack.amount, budget)
        val (after, moved) = inv.removeFromSlot(index, qty) ?: continue
        inv = after
        budget -= moved.amount
        points += each.toLong() * moved.amount
        given[def.name] = (given[def.name] ?: 0) + moved.amount
    }
    if (points <= 0L) {
        out.add(warningNotice(player, if (itemId > 0) "The guild does not accept that." else "You carry nothing the guild accepts."))
        return
    }

    val oldLevel = rules.levelFor(guild.contributionPoints)
    val oldMine = guild.memberContributions[player.id] ?: 0L
    val mine = oldMine + points
    val total = guild.contributionPoints + points
    val updatedGuild = guild.copy(
        contributionPoints = total,
        memberContributions = guild.memberContributions + (player.id to mine),
        contributorNames = guild.contributorNames + (player.id to player.name)
    )
    guilds[guild.id] = updatedGuild

    // Personal reward: one item per pointsPerReward lifetime points, paid for each threshold this donation crossed.
    var updatedPlayer = player.copy(inventory = inv)
    val rewardDef = items[rules.rewardItemId]
    if (rewardDef != null && rules.pointsPerReward > 0) {
        val earned = (mine / rules.pointsPerReward - oldMine / rules.pointsPerReward).toInt()
        if (earned > 0) {
            val res = updatedPlayer.inventory.addItem(rewardDef, earned)
            updatedPlayer = updatedPlayer.copy(inventory = res.updatedInventory)
            if (res.overflowAmount > 0) out.add(warningNotice(updatedPlayer, "Your bag is full: ${res.overflowAmount} x ${rewardDef.name} could not be given."))
            out.add(tellPlayer(updatedPlayer, "The guild rewards you with $earned x ${rewardDef.name}.", "GOOD"))
        }
    }
    players[player.id] = updatedPlayer
    out.add(WorldSimulationEvent.CharacterUpdated(updatedPlayer))
    out.add(WorldSimulationEvent.GuildBankChanged(guild.id))

    val summary = given.entries.joinToString(", ") { "${it.value} x ${it.key}" }
    out.add(tellPlayer(updatedPlayer, "Donated $summary to ${guild.name} for $points contribution (your total: $mine).", "GOOD"))

    val newLevel = rules.levelFor(total)
    if (newLevel > oldLevel) {
        val lv = rules.level(newLevel)
        val title = lv?.name?.takeIf { it.isNotBlank() }?.let { " ($it)" }.orEmpty()
        val perks = lv?.let { perkText(it) }.orEmpty()
        for (memberId in updatedGuild.memberRanks.keys) {
            val member = players[memberId] ?: continue
            out.add(tellPlayer(member, "${guild.name} reached guild level $newLevel$title thanks to ${player.name}'s donation! $perks".trim(), "GOOD"))
        }
    }
}

private fun perkText(lv: GuildLevelDefinition): String {
    val parts = buildList {
        if (lv.xpPercent > 0) add("+${lv.xpPercent}% kill XP")
        if (lv.masteryPercent > 0) add("+${lv.masteryPercent}% mastery")
    }
    return if (parts.isEmpty()) "" else "Perks: ${parts.joinToString(", ")}."
}

internal fun WorldSimulation.reportGuildContributions(characterId: String, out: MutableList<WorldSimulationEvent>) {
    val rules = donationRules() ?: return
    val player = players[characterId] ?: return
    val guild = donorGuild(player, out) ?: return
    val level = rules.levelFor(guild.contributionPoints)
    val next = rules.level(level + 1)
    val progress = if (next == null) "max level" else "${guild.contributionPoints} / ${next.points} to level ${level + 1}"
    out.add(tellPlayer(player, "${guild.name}: guild level $level ($progress). ${rules.level(level)?.let { perkText(it) }.orEmpty()}".trim(), "INFO"))
    val top = guild.memberContributions.filterKeys { it in guild.memberRanks }.entries
        .sortedWith(compareByDescending<Map.Entry<String, Long>> { it.value }.thenBy { it.key })
        .take(rules.leaderboardSize.coerceAtLeast(1))
    if (top.isEmpty()) {
        out.add(tellPlayer(player, "No one has donated yet.", "INFO"))
        return
    }
    top.forEachIndexed { i, (id, pts) ->
        val name = players[id]?.name ?: guild.contributorNames[id] ?: id.take(8)
        out.add(tellPlayer(player, "${i + 1}. $name: $pts", "INFO"))
    }
    val mine = guild.memberContributions[player.id] ?: 0L
    out.add(tellPlayer(player, "Your contribution: $mine.", "INFO"))
}
