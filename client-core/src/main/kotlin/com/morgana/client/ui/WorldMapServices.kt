package com.morgana.client.ui

import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.protocol.WorldMapDetailEntry
import kotlin.math.abs

/**
 * Pure model of the Services directory: the NPCs a player goes to for something (shops, banks, trainers, innkeepers, quest
 * and work-order boards), found from the spawn points of the maps they have explored. It is the vendor finder behind
 * Menu > Services, and the dots for these NPCs on the world map cards.
 */
object WorldMapServices {
    enum class Kind(val label: String) { SHOP("Shop"), BANK("Bank"), SERVICE("Service") }

    data class Service(
        val npcId: Int,
        val name: String,
        /** The NPC's title ("Blacksmith", "Treasury Vault"): what they do, in the game's own words. */
        val title: String,
        val kind: Kind,
        val mapId: Int,
        val x: Int,
        val y: Int
    ) {
        /** One line for a list or a hover caption. */
        val caption: String get() = if (title.isBlank()) name else "$name - $title"
    }

    /** A shop, a bank, or anything that opens an event (a quest giver, an innkeeper, a board). Monsters and fixtures are not services. */
    fun isService(def: NpcDefinition?): Boolean =
        def != null && !WorldMapMarkers.isEnemy(def) &&
            (def.shopId > 0 || def.eventId > 0 || def.behavior == NpcBehavior.SHOPKEEPER ||
                def.behavior == NpcBehavior.BANKER || def.behavior == NpcBehavior.GUILD_BANKER)

    fun kindOf(def: NpcDefinition): Kind = when {
        def.behavior == NpcBehavior.BANKER || def.behavior == NpcBehavior.GUILD_BANKER -> Kind.BANK
        def.shopId > 0 || def.behavior == NpcBehavior.SHOPKEEPER -> Kind.SHOP
        else -> Kind.SERVICE
    }

    /**
     * Every service on the explored ground, where [isVisible] (map id, tile x, tile y) says whether that tile has been seen.
     * Unordered; see [ordered].
     */
    fun services(
        details: Collection<WorldMapDetailEntry>,
        npcsById: Map<Int, NpcDefinition>,
        isVisible: (Int, Int, Int) -> Boolean = { _, _, _ -> true }
    ): List<Service> {
        val out = ArrayList<Service>()
        for (d in details) {
            for (s in d.spawns) {
                val def = npcsById[s.npcId]
                if (!isService(def) || !isVisible(d.mapId, s.x, s.y)) continue
                out += Service(def!!.id, def.name, def.title, kindOf(def), d.mapId, s.x, s.y)
            }
        }
        return out
    }

    /**
     * [list] ordered for the directory: the player's own map first, then the others by id; within a map the nearest first (tiles,
     * counting a diagonal step as two) when [fromX]/[fromY] are known, then shops before banks before other services, then by name.
     */
    fun ordered(list: List<Service>, playerMapId: Int?, fromX: Int?, fromY: Int?): List<Service> =
        list.sortedWith(
            compareBy<Service>({ if (it.mapId == playerMapId) 0 else 1 }, { it.mapId }, { distance(it, playerMapId, fromX, fromY) }, { it.kind.ordinal }, { it.name })
        )

    /** Walking distance in tiles (|dx| + |dy|) to [s] from the player, or [Int.MAX_VALUE] when it is on another map or the position is unknown. */
    fun distance(s: Service, playerMapId: Int?, fromX: Int?, fromY: Int?): Int =
        if (playerMapId == s.mapId && fromX != null && fromY != null) abs(s.x - fromX) + abs(s.y - fromY) else Int.MAX_VALUE
}
