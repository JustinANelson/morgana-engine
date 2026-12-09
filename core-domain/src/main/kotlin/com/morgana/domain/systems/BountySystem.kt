package com.morgana.domain.systems

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.item.ItemType
import com.morgana.domain.sim.ChatCommandHandler
import com.morgana.domain.sim.GameSystem
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.sim.isOn
import com.morgana.domain.sim.tellPlayer

/**
 * Player bounties: place currency bounties on online players and claim them on PvP kills (`/bounty`).
 */
object BountySystem : ChatCommandHandler, GameSystem {
    override val key: String = OptionalModule.BOUNTIES.configKey

    private fun currencyItemId(sim: WorldSimulation): Int =
        sim.items.values.firstOrNull { it.type == ItemType.CURRENCY }?.id ?: 5

    fun placeBounty(
        sim: WorldSimulation,
        placerId: String,
        targetName: String,
        amount: Int,
        out: MutableList<WorldSimulationEvent>
    ): Boolean {
        val placer = sim.players[placerId] ?: return false
        if (!sim.isOn(this)) return false
        if (amount <= 0) {
            out.add(sim.tellPlayer(placer, "Bounty amount must be greater than zero.", "WARNING"))
            return false
        }
        val target = sim.players.values.firstOrNull { it.name.equals(targetName, ignoreCase = true) }
        if (target == null) {
            out.add(sim.tellPlayer(placer, "Player '$targetName' is not online.", "WARNING"))
            return false
        }
        if (target.id == placer.id) {
            out.add(sim.tellPlayer(placer, "You cannot place a bounty on yourself.", "WARNING"))
            return false
        }
        val curId = currencyItemId(sim)
        val currencyItem = sim.items[curId]
        val available = placer.inventory.totalCountOf(curId)
        if (available < amount) {
            val label = currencyItem?.name ?: "Gold"
            out.add(sim.tellPlayer(placer, "Need $amount $label (you have $available).", "WARNING"))
            return false
        }
        val nextInv = placer.inventory.removeByItemId(curId, amount)
        if (nextInv == null) {
            out.add(sim.tellPlayer(placer, "Could not deduct bounty currency.", "WARNING"))
            return false
        }
        val updatedPlacer = placer.copy(inventory = nextInv)
        sim.players[placerId] = updatedPlacer
        out.add(WorldSimulationEvent.CharacterUpdated(updatedPlacer))

        val total = (sim.bounties[target.id] ?: 0L) + amount.toLong()
        sim.bounties[target.id] = total
        val label = currencyItem?.name ?: "Gold"
        out.add(
            WorldSimulationEvent.ChatEmitted(
                channel = "SYSTEM",
                mapId = placer.position.mapId,
                senderId = "",
                senderName = "Server",
                message = "${placer.name} placed a $amount $label bounty on ${target.name} (total: $total).",
                showOverheadBubble = false,
                notice = "WARNING"
            )
        )
        return true
    }

    fun onPlayerKilled(
        sim: WorldSimulation,
        killerId: String,
        victim: CharacterState,
        out: MutableList<WorldSimulationEvent>
    ) {
        if (!sim.isOn(this) || killerId == victim.id) return
        val reward = sim.bounties.remove(victim.id) ?: return
        if (reward <= 0L) return
        val killer = sim.players[killerId] ?: return
        val curId = currencyItemId(sim)
        val currencyItem = sim.items[curId]
        if (currencyItem != null) {
            val added = killer.inventory.addItem(currencyItem, reward.coerceAtMost(Int.MAX_VALUE.toLong()).toInt())
            val updatedKiller = killer.copy(inventory = added.updatedInventory)
            sim.players[killerId] = updatedKiller
            out.add(WorldSimulationEvent.CharacterUpdated(updatedKiller))
        }
        val label = currencyItem?.name ?: "Gold"
        out.add(
            WorldSimulationEvent.ChatEmitted(
                channel = "SYSTEM",
                mapId = victim.position.mapId,
                senderId = "",
                senderName = "Server",
                message = "${killer.name} claimed the $reward $label bounty on ${victim.name}!",
                showOverheadBubble = false,
                notice = "GOOD"
            )
        )
    }

    override fun handle(
        sim: WorldSimulation,
        player: CharacterState,
        parts: List<String>,
        out: MutableList<WorldSimulationEvent>
    ): Boolean {
        if (parts.firstOrNull()?.lowercase() != "bounty") return false
        if (!sim.isOn(this)) return false
        val sub = parts.getOrNull(1)?.lowercase() ?: "board"
        val label = sim.items[currencyItemId(sim)]?.name ?: "Gold"
        when (sub) {
            "board", "list" -> {
                if (sim.bounties.isEmpty()) {
                    out.add(sim.tellPlayer(player, "The bounty board is currently empty."))
                } else {
                    val entries = sim.bounties.entries
                        .sortedByDescending { it.value }
                        .joinToString(", ") { (id, amt) -> "${sim.players[id]?.name ?: id}: $amt $label" }
                    out.add(sim.tellPlayer(player, "Active bounties: $entries"))
                }
            }
            "check" -> {
                val targetName = parts.getOrNull(2)
                if (targetName.isNullOrBlank()) {
                    out.add(sim.tellPlayer(player, "Usage: /bounty check <player>", "WARNING"))
                } else {
                    val target = sim.players.values.firstOrNull { it.name.equals(targetName, ignoreCase = true) }
                    val amt = target?.let { sim.bounties[it.id] } ?: 0L
                    out.add(sim.tellPlayer(player, "Bounty on ${target?.name ?: targetName}: $amt $label."))
                }
            }
            "set", "place" -> {
                val targetName = parts.getOrNull(2)
                val amount = parts.getOrNull(3)?.toIntOrNull()
                if (targetName.isNullOrBlank() || amount == null) {
                    out.add(sim.tellPlayer(player, "Usage: /bounty set <player> <amount>", "WARNING"))
                } else {
                    placeBounty(sim, player.id, targetName, amount, out)
                }
            }
            else -> out.add(sim.tellPlayer(player, "Usage: /bounty [board | check <player> | set <player> <amount>]", "WARNING"))
        }
        return true
    }
}
