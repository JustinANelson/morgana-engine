package com.morgana.domain.systems

import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.MapNpcInstance
import com.morgana.domain.game.ClockDefinition
import com.morgana.domain.game.Friendship
import com.morgana.domain.game.GiftTaste
import com.morgana.domain.game.RelationshipsDefinition
import com.morgana.domain.game.VillagerDefinition
import com.morgana.domain.sim.GameSystem
import com.morgana.domain.sim.NpcInteraction
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.sim.systemOn
import com.morgana.domain.sim.tellPlayer

/** What a gift would do, or did: [allowed] false with the [reason]; otherwise its [taste], the [points] it earns and the hearts after it. */
data class GiftOutcome(
    val allowed: Boolean,
    val reason: String = "",
    val taste: GiftTaste = GiftTaste.NEUTRAL,
    val points: Int = 0,
    val birthday: Boolean = false,
    val heartsBefore: Int = 0,
    val heartsAfter: Int = 0
)

/** A character's friendship with one villager as scripts and editors see it. */
data class FriendshipView(
    val npcId: Int,
    val points: Int,
    val hearts: Int,
    val maxHearts: Int,
    val pointsPerHeart: Int,
    val talkedToday: Boolean,
    val giftsToday: Int,
    val giftsThisWeek: Int,
    val giftRefusal: String?,
    val birthdayToday: Boolean
)

/**
 * Relationships (`game.json` `relationships`, [RelationshipsDefinition]): friendship points per character and villager, kept on
 * the character ([CharacterState.friendships]).
 *
 * - **Talking** to a villager ([NpcInteraction]) earns `talkPoints` once per in-game day; the talk is not taken over, so the
 *   villager's greeting, shop or script still follows.
 * - **Gifts** ([giveGift], `world.give_gift` in Lua): one item from the bag, worth the points of the villager's taste for it (times
 *   `birthdayPercent` on its birthday), within `giftsPerDay` and `giftsPerWeek`.
 * - Points stay between 0 and `pointsPerHeart * maxHearts`; nothing is lost by staying away.
 */
object RelationshipSystem : NpcInteraction, GameSystem {
    override val key: String = OptionalModule.RELATIONSHIPS.configKey

    fun rules(sim: WorldSimulation): RelationshipsDefinition? =
        if (sim.systemOn(key)) sim.game.definition.relationships else null

    /** The in-game day number: the clock's, or the world tick in days of the engine's default length without a clock. */
    fun today(sim: WorldSimulation): Long =
        sim.clockNow()?.day ?: (sim.effectiveWorldTick() / ClockDefinition.DEFAULT_DAY_LENGTH_TICKS)

    private fun week(day: Long): Long = day / 7L

    fun villager(sim: WorldSimulation, npcId: Int): VillagerDefinition? = rules(sim)?.villager(npcId)

    fun view(sim: WorldSimulation, characterId: String, npcId: Int): FriendshipView? {
        val r = rules(sim) ?: return null
        val v = r.villager(npcId) ?: return null
        val player = sim.players[characterId] ?: return null
        val f = player.friendships[npcId] ?: Friendship()
        val day = today(sim)
        return FriendshipView(
            npcId = npcId, points = f.points, hearts = r.heartsFor(f.points), maxHearts = r.maxHearts, pointsPerHeart = r.pointsPerHeart,
            talkedToday = f.talkedOn(day), giftsToday = f.giftsOn(day), giftsThisWeek = f.giftsInWeek(week(day)),
            giftRefusal = giftLimitRefusal(r, f, day, sim.npcs[npcId]?.name ?: "They"), birthdayToday = v.isBirthday(sim.clockNow())
        )
    }

    private fun giftLimitRefusal(r: RelationshipsDefinition, f: Friendship, day: Long, name: String): String? = when {
        r.giftsPerDay <= 0 -> "$name does not take gifts."
        f.giftsOn(day) >= r.giftsPerDay -> "You have already given $name a gift today."
        r.giftsPerWeek > 0 && f.giftsInWeek(week(day)) >= r.giftsPerWeek -> "You have already given $name ${r.giftsPerWeek} gifts this week."
        else -> null
    }

    /** What giving [itemId] to [npcId] would do now, without doing it. */
    fun previewGift(sim: WorldSimulation, characterId: String, npcId: Int, itemId: Int): GiftOutcome {
        val r = rules(sim) ?: return GiftOutcome(false, "Nobody here takes gifts.")
        val v = r.villager(npcId) ?: return GiftOutcome(false, "${sim.npcs[npcId]?.name ?: "They"} does not take gifts.")
        val player = sim.players[characterId] ?: return GiftOutcome(false, "You are not here.")
        val item = sim.items[itemId] ?: return GiftOutcome(false, "There is no such item.")
        if (player.inventory.slots.none { it != null && it.itemId == itemId && it.amount > 0 }) return GiftOutcome(false, "You are not carrying ${item.name}.")
        val f = player.friendships[npcId] ?: Friendship()
        val day = today(sim)
        val name = sim.npcs[npcId]?.name ?: "They"
        giftLimitRefusal(r, f, day, name)?.let { return GiftOutcome(false, it) }
        val taste = v.tasteOf(itemId)
        val birthday = v.isBirthday(sim.clockNow())
        val base = r.tastePoints.of(taste)
        val points = if (birthday) (base.toLong() * r.birthdayPercent / 100L).toInt() else base
        val before = r.heartsFor(f.points)
        val after = r.heartsFor((f.points + points).coerceIn(0, r.maxPoints))
        return GiftOutcome(true, "", taste, points, birthday, before, after)
    }

    /** Gives one [itemId] from [characterId]'s bag to villager [npcId]; returns what happened. */
    fun giveGift(sim: WorldSimulation, characterId: String, npcId: Int, itemId: Int, out: MutableList<WorldSimulationEvent>): GiftOutcome {
        val outcome = previewGift(sim, characterId, npcId, itemId)
        val player = sim.players[characterId] ?: return outcome
        if (!outcome.allowed) {
            out.add(sim.tellPlayer(player, outcome.reason, "WARNING"))
            return outcome
        }
        val inventory = player.inventory.removeByItemId(itemId, 1) ?: return outcome.copy(allowed = false, reason = "You are not carrying that.")
        val day = today(sim)
        val f = player.friendships[npcId] ?: Friendship()
        val wk = week(day)
        val counted = f.copy(
            giftDay = day, giftsToday = f.giftsOn(day) + 1,
            giftWeek = wk, giftsThisWeek = f.giftsInWeek(wk) + 1
        )
        sim.players[characterId] = player.copy(inventory = inventory)
        out.add(WorldSimulationEvent.CharacterUpdated(sim.players.getValue(characterId)))
        changePoints(sim, characterId, npcId, outcome.points, counted, out)
        return outcome
    }

    /** Adds [delta] points (negative takes away) of friendship with [npcId], for quests and scripts; false when [npcId] is not a villager. */
    fun addPoints(sim: WorldSimulation, characterId: String, npcId: Int, delta: Int, out: MutableList<WorldSimulationEvent>): Boolean {
        val r = rules(sim) ?: return false
        if (r.villager(npcId) == null) return false
        val player = sim.players[characterId] ?: return false
        changePoints(sim, characterId, npcId, delta, player.friendships[npcId] ?: Friendship(), out)
        return true
    }

    private fun changePoints(sim: WorldSimulation, characterId: String, npcId: Int, delta: Int, base: Friendship, out: MutableList<WorldSimulationEvent>) {
        val r = rules(sim) ?: return
        val player = sim.players[characterId] ?: return
        val before = r.heartsFor(base.points)
        val points = (base.points.toLong() + delta).coerceIn(0L, r.maxPoints.toLong()).toInt()
        val updated = player.copy(friendships = player.friendships + (npcId to base.copy(points = points)))
        sim.players[characterId] = updated
        out.add(WorldSimulationEvent.CharacterUpdated(updated))
        val after = r.heartsFor(points)
        val name = sim.npcs[npcId]?.name ?: "your neighbour"
        if (after > before) out.add(sim.tellPlayer(updated, "Your friendship with $name grew to $after ${if (after == 1) "heart" else "hearts"}.", "GOOD"))
        else if (after < before) out.add(sim.tellPlayer(updated, "Your friendship with $name fell to $after ${if (after == 1) "heart" else "hearts"}.", "WARNING"))
    }

    // --- NpcInteraction: the day's first talk counts

    override fun talk(sim: WorldSimulation, player: CharacterState, npc: MapNpcInstance, def: NpcDefinition, out: MutableList<WorldSimulationEvent>): Boolean {
        val r = rules(sim) ?: return false
        if (r.villager(def.id) == null || r.talkPoints == 0) return false
        val day = today(sim)
        val f = player.friendships[def.id] ?: Friendship()
        if (f.talkedOn(day)) return false
        changePoints(sim, player.id, def.id, r.talkPoints, f.copy(talkedDay = day), out)
        if (r.talkPoints > 0) out.add(WorldSimulationEvent.FloatingTextEmitted(npc.mapId, npc.tileX, npc.tileY, "+${r.talkPoints} friendship", "HEAL", "#F472B6", targetCharacterId = player.id))
        return false
    }
}
