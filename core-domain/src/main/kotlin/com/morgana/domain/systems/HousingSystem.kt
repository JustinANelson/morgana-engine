package com.morgana.domain.systems

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.HomeAccessPolicy
import com.morgana.domain.entity.HomeObjectRecord
import com.morgana.domain.entity.OwnedHome
import com.morgana.domain.entity.WorldObject
import com.morgana.domain.game.WorldObjectKind
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.sim.ChatCommandHandler
import com.morgana.domain.sim.GameSystem
import com.morgana.domain.sim.MapInstance
import com.morgana.domain.sim.MapInstances
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.sim.WorldObjectChange
import com.morgana.domain.sim.WorldObjectGate
import com.morgana.domain.sim.WorldObjectObserver
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.sim.closeInstance
import com.morgana.domain.sim.isOn
import com.morgana.domain.sim.outsidePosition
import com.morgana.domain.sim.tellPlayer
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.TileCoord
import com.morgana.domain.spatial.WorldPosition

/**
 * Persisted per-owner home interiors (ADR 0015 C): a character owns an [OwnedHome] record (tier, access policy,
 * explicit invitees, and placed objects) that is hydrated into an instanced copy of the tier's template map on entry,
 * saved whenever indoor objects change, and preserved across instance closes, server restarts, and tier upgrades.
 */
object HousingSystem : GameSystem, WorldObjectGate, WorldObjectObserver, ChatCommandHandler {
    override val key: String = OptionalModule.HOUSING.configKey

    private const val HOME_KEY_PREFIX = "home:"

    /** Guards [onWorldObject] while hydrating or migrating objects so we don't recursively overwrite [OwnedHome.objects]. */
    private val hydratingMapIds = HashSet<Int>()

    fun homeOwnerKey(ownerId: String): String = HOME_KEY_PREFIX + ownerId

    /** The owner character id if [mapId] is an open home interior instance, or null. */
    fun homeOwnerOf(sim: WorldSimulation, mapId: Int): String? {
        val inst = sim.instances[mapId] ?: return null
        if (!inst.ownerKey.startsWith(HOME_KEY_PREFIX)) return null
        return inst.ownerKey.removePrefix(HOME_KEY_PREFIX)
    }

    /** Creates or returns [ownerId]'s [OwnedHome] record, using `game.json` `housing.defaultAccess`. */
    fun ensureHome(sim: WorldSimulation, ownerId: String, tier: Int = 1): OwnedHome? {
        val housing = sim.game.definition.housing?.takeIf { it.enabled } ?: return null
        sim.homes[ownerId]?.let { return it }
        val chosenTier = housing.tier(tier)?.tier ?: housing.tiers.minByOrNull { it.tier }?.tier ?: tier
        val created = OwnedHome(
            ownerId = ownerId,
            tier = chosenTier,
            access = housing.defaultAccess
        )
        sim.homes[ownerId] = created
        sim.dirtyHomeOwners += ownerId
        return created
    }

    /** Whether [visitor] is allowed to enter [ownerId]'s home under its current access policy. */
    fun canEnter(sim: WorldSimulation, visitor: CharacterState, ownerId: String): Boolean {
        if (visitor.id == ownerId) return true
        val home = sim.homes[ownerId] ?: return false
        return when (home.access) {
            HomeAccessPolicy.OWNER_ONLY -> false
            HomeAccessPolicy.PUBLIC -> true
            HomeAccessPolicy.FRIENDS ->
                visitor.id in home.invitedIds || TerritorySystem.isAllowedByOwner(sim, ownerId, visitor.id)
        }
    }

    /** Warps [visitor] into [ownerId]'s persisted home interior, opening & hydrating its instance if needed. */
    fun enterHome(
        sim: WorldSimulation,
        visitor: CharacterState,
        ownerId: String,
        out: MutableList<WorldSimulationEvent>
    ): Pair<Boolean, String?> {
        if (!sim.isOn(this)) return false to "Housing is switched off."
        val housing = sim.game.definition.housing?.takeIf { it.enabled } ?: return false to "Housing is not enabled."
        val home = sim.homes[ownerId] ?: return false to "No house has been built yet."
        if (!canEnter(sim, visitor, ownerId)) return false to "That house is locked."
        val tierDef = housing.tier(home.tier) ?: return false to "House tier ${home.tier} is not configured."
        val template = sim.maps[tierDef.templateMapId] ?: return false to "House interior map ${tierDef.templateMapId} is missing."

        val key = homeOwnerKey(ownerId)
        val existing = sim.instances.values.firstOrNull { it.ownerKey == key && it.templateMapId == tierDef.templateMapId }
        val instanceId = if (existing != null) {
            sim.instances[existing.mapId] = existing.copy(memberIds = existing.memberIds + visitor.id, emptySinceTick = null)
            existing.mapId
        } else {
            if (sim.instances.size >= sim.instanceSettings.maxInstances) {
                return false to "${template.name} is full right now. Try again in a minute."
            }
            val id = sim.nextInstanceId++
            val copy = template.copy(id = id)
            sim.registerMap(copy)
            sim.instances[id] = MapInstance(
                mapId = id,
                templateMapId = template.id,
                ownerKey = key,
                createdTick = sim.effectiveWorldTick(),
                memberIds = setOf(visitor.id),
                entryX = tierDef.entryX,
                entryY = tierDef.entryY
            )
            hydrateObjects(sim, copy, ownerId, home.objects, tierDef.entryX, tierDef.entryY + 1)
            id
        }

        val destMap = sim.maps[instanceId] ?: return false to "Could not open house interior."
        val x = tierDef.entryX.coerceIn(0, destMap.width - 1)
        val y = tierDef.entryY.coerceIn(0, destMap.height - 1)
        val oldMap = visitor.position.mapId
        val fromInstance = MapInstances.isInstanceId(oldMap)
        val instanceReturn = if (fromInstance) visitor.instanceReturn else visitor.position
        val moved = visitor.copy(
            position = WorldPosition.fromTile(destMap.id, x, y, Direction.UP, destMap.tileSize),
            instanceReturn = instanceReturn
        )
        sim.players[visitor.id] = moved
        out.add(WorldSimulationEvent.PlayerMoved(moved, oldMap, moved.position.mapId))
        out.add(WorldSimulationEvent.CharacterUpdated(moved))
        return true to null
    }

    /** Leaves a home interior back to where [player] entered from (or their class start). */
    fun leaveHome(sim: WorldSimulation, player: CharacterState, out: MutableList<WorldSimulationEvent>): Boolean {
        if (homeOwnerOf(sim, player.position.mapId) == null) return false
        val oldMap = player.position.mapId
        val outside = sim.outsidePosition(player)
        val moved = player.copy(position = outside, instanceReturn = null)
        sim.players[player.id] = moved
        out.add(WorldSimulationEvent.PlayerMoved(moved, oldMap, moved.position.mapId))
        out.add(WorldSimulationEvent.CharacterUpdated(moved))
        return true
    }

    /** Updates [ownerId]'s home access policy and ejects any visitors who are no longer permitted. */
    fun setAccess(
        sim: WorldSimulation,
        ownerId: String,
        policy: HomeAccessPolicy,
        out: MutableList<WorldSimulationEvent>
    ): Boolean {
        val home = sim.homes[ownerId] ?: return false
        if (home.access == policy) return true
        sim.homes[ownerId] = home.copy(access = policy)
        sim.dirtyHomeOwners += ownerId
        ejectUnauthorized(sim, ownerId, out)
        return true
    }

    fun invite(sim: WorldSimulation, ownerId: String, targetId: String): Boolean {
        val home = sim.homes[ownerId] ?: return false
        if (targetId == ownerId || targetId in home.invitedIds) return false
        sim.homes[ownerId] = home.copy(invitedIds = home.invitedIds + targetId)
        sim.dirtyHomeOwners += ownerId
        return true
    }

    fun uninvite(
        sim: WorldSimulation,
        ownerId: String,
        targetId: String,
        out: MutableList<WorldSimulationEvent>
    ): Boolean {
        val home = sim.homes[ownerId] ?: return false
        if (targetId !in home.invitedIds) return false
        sim.homes[ownerId] = home.copy(invitedIds = home.invitedIds - targetId)
        sim.dirtyHomeOwners += ownerId
        ejectUnauthorized(sim, ownerId, out)
        return true
    }

    /**
     * Upgrades [ownerId]'s home to [newTier], keeping all placed objects that still fit inside the new tier's
     * template map and migrating any players currently inside the old open instance to the new one.
     */
    fun upgradeHome(
        sim: WorldSimulation,
        ownerId: String,
        newTier: Int,
        out: MutableList<WorldSimulationEvent>
    ): Pair<Boolean, String?> {
        if (!sim.isOn(this)) return false to "Housing is switched off."
        val housing = sim.game.definition.housing?.takeIf { it.enabled } ?: return false to "Housing is not enabled."
        val home = sim.homes[ownerId] ?: return false to "No house has been built yet."
        if (newTier <= home.tier) return false to "House is already at tier ${home.tier}."
        val tierDef = housing.tier(newTier) ?: return false to "House tier $newTier is not configured."
        val template = sim.maps[tierDef.templateMapId] ?: return false to "House interior map ${tierDef.templateMapId} is missing."

        val kept = home.objects.filter { fitsOnTemplate(sim, template, it) }
        sim.homes[ownerId] = home.copy(tier = newTier, objects = kept)
        sim.dirtyHomeOwners += ownerId

        val key = homeOwnerKey(ownerId)
        val open = sim.instances.values.firstOrNull { it.ownerKey == key }
        if (open != null) {
            val newId = sim.nextInstanceId++
            val copy = template.copy(id = newId)
            sim.registerMap(copy)
            sim.instances[newId] = MapInstance(
                mapId = newId,
                templateMapId = template.id,
                ownerKey = key,
                createdTick = sim.effectiveWorldTick(),
                memberIds = open.memberIds,
                entryX = tierDef.entryX,
                entryY = tierDef.entryY
            )
            hydrateObjects(sim, copy, ownerId, kept, tierDef.entryX, tierDef.entryY + 1)
            val x = tierDef.entryX.coerceIn(0, copy.width - 1)
            val y = tierDef.entryY.coerceIn(0, copy.height - 1)
            val occupants = sim.players.values.filter { it.position.mapId == open.mapId }.toList()
            for (occ in occupants) {
                val moved = occ.copy(position = WorldPosition.fromTile(newId, x, y, occ.position.direction, copy.tileSize))
                sim.players[occ.id] = moved
                out.add(WorldSimulationEvent.PlayerMoved(moved, open.mapId, newId))
                out.add(WorldSimulationEvent.CharacterUpdated(moved))
                out.add(sim.tellPlayer(moved, "Your house has been upgraded to ${tierDef.name}!", "INFO"))
            }
            sim.closeInstance(open.mapId)
            out.add(WorldSimulationEvent.InstanceClosed(open.mapId, open.templateMapId))
        }
        return true to null
    }

    private fun fitsOnTemplate(sim: WorldSimulation, template: MapDefinition, rec: HomeObjectRecord): Boolean {
        val tile = TileCoord(rec.tileX, rec.tileY)
        if (!template.isInBounds(tile)) return false
        if (template.getCell(tile)?.isBlocked == true) return false
        return sim.game.definition.worldObjects?.kind(rec.kind) != null
    }

    private fun hydrateObjects(
        sim: WorldSimulation,
        copy: MapDefinition,
        ownerId: String,
        records: List<HomeObjectRecord>,
        exitX: Int? = null,
        exitY: Int? = null
    ) {
        val woDef = sim.game.definition.worldObjects ?: return
        hydratingMapIds += copy.id
        try {
            if (exitX != null && exitY != null) {
                val exitKind = woDef.kind("home_exit")
                val exitTile = TileCoord(exitX, exitY)
                if (exitKind != null && copy.isInBounds(exitTile) && copy.getCell(exitTile)?.isBlocked != true && sim.worldObjectAt(copy.id, exitX, exitY) == null) {
                    sim.storeWorldObject(
                        WorldObject(
                            id = sim.nextId("obj"),
                            kind = "home_exit",
                            mapId = copy.id,
                            tileX = exitX,
                            tileY = exitY,
                            ownerCharacterId = null,
                            hp = exitKind.maxHp,
                            createdAtTick = sim.effectiveWorldTick()
                        )
                    )
                }
            }
            for (rec in records) {
                val kind = woDef.kind(rec.kind) ?: continue
                if (!fitsOnTemplate(sim, copy, rec)) continue
                if (sim.worldObjectAt(copy.id, rec.tileX, rec.tileY) != null) continue
                val obj = WorldObject(
                    id = sim.nextId("obj"),
                    kind = rec.kind,
                    mapId = copy.id,
                    tileX = rec.tileX,
                    tileY = rec.tileY,
                    ownerCharacterId = ownerId,
                    hp = kind.maxHp,
                    createdAtTick = sim.effectiveWorldTick(),
                    data = rec.data.toSortedMap()
                )
                sim.storeWorldObject(obj)
            }
        } finally {
            hydratingMapIds -= copy.id
        }
    }

    private fun ejectUnauthorized(sim: WorldSimulation, ownerId: String, out: MutableList<WorldSimulationEvent>) {
        val key = homeOwnerKey(ownerId)
        val open = sim.instances.values.firstOrNull { it.ownerKey == key } ?: return
        val inside = sim.players.values.filter { it.position.mapId == open.mapId }.toList()
        for (visitor in inside) {
            if (canEnter(sim, visitor, ownerId)) continue
            val outside = sim.outsidePosition(visitor)
            val moved = visitor.copy(position = outside, instanceReturn = null)
            sim.players[visitor.id] = moved
            out.add(WorldSimulationEvent.PlayerMoved(moved, open.mapId, outside.mapId))
            out.add(WorldSimulationEvent.CharacterUpdated(moved))
            out.add(sim.tellPlayer(moved, "The homeowner changed access permissions, so you stepped outside.", "WARNING"))
        }
    }

    // ---- WorldObjectGate --------------------------------------------------------------------------------------------------------

    override fun refusal(
        sim: WorldSimulation,
        kind: WorldObjectKind,
        mapId: Int,
        tileX: Int,
        tileY: Int,
        ownerCharacterId: String?
    ): String? {
        val housing = sim.game.definition.housing?.takeIf { it.enabled } ?: return null
        val ownerId = homeOwnerOf(sim, mapId)
        if (ownerId == null) {
            if (ownerCharacterId != null && kind.id in housing.furnitureKinds) {
                return "Place furniture inside your house."
            }
            return null
        }
        if (ownerCharacterId != null && ownerCharacterId != ownerId) {
            return "Only the homeowner can decorate here."
        }
        if (ownerCharacterId != null && housing.furnitureKinds.isNotEmpty() && kind.id !in housing.furnitureKinds) {
            return "You cannot place that indoors."
        }
        if (ownerCharacterId != null) {
            val home = sim.homes[ownerId]
            val cap = home?.let { housing.tier(it.tier)?.maxObjects } ?: return null
            val currentCount = sim.worldObjectsOn(mapId).count { it.ownerCharacterId != null }
            if (currentCount >= cap) {
                return "This home is full ($currentCount/$cap). Upgrade to place more."
            }
        }
        return null
    }

    // ---- WorldObjectObserver ----------------------------------------------------------------------------------------------------

    override fun onWorldObject(
        sim: WorldSimulation,
        obj: WorldObject,
        change: WorldObjectChange,
        reason: String,
        out: MutableList<WorldSimulationEvent>
    ) {
        if (obj.mapId in hydratingMapIds) return
        val ownerId = homeOwnerOf(sim, obj.mapId) ?: return
        val home = sim.homes[ownerId] ?: return
        val records = sim.worldObjectsOn(obj.mapId)
            .filter { it.ownerCharacterId != null }
            .sortedWith(compareBy({ it.tileY }, { it.tileX }, { it.kind }, { it.id }))
            .map { HomeObjectRecord(kind = it.kind, tileX = it.tileX, tileY = it.tileY, data = it.data) }
        sim.homes[ownerId] = home.copy(objects = records)
        sim.dirtyHomeOwners += ownerId
    }

    // ---- /house -----------------------------------------------------------------------------------------------------------------

    override fun handle(
        sim: WorldSimulation,
        player: CharacterState,
        parts: List<String>,
        out: MutableList<WorldSimulationEvent>
    ): Boolean {
        if (parts.firstOrNull()?.lowercase() != "house") return false
        fun say(text: String, kind: String = "INFO") = out.add(sim.tellPlayer(player, text, kind))
        val housing = sim.game.definition.housing?.takeIf { it.enabled }
        if (housing == null) {
            say("Housing is not enabled here.", "WARNING")
            return true
        }
        when (parts.getOrNull(1)?.lowercase()) {
            null, "", "info", "status" -> {
                val home = sim.homes[player.id]
                if (home == null) {
                    say("You have not built a house yet. Visit Bram's Workshop to get started.")
                    return true
                }
                val tierName = housing.tier(home.tier)?.name ?: "Tier ${home.tier}"
                val cap = housing.tier(home.tier)?.maxObjects ?: 0
                say("$tierName (Tier ${home.tier}) — Access: ${home.access.name}, Furniture: ${home.objects.size}/$cap, Invites: ${home.invitedIds.size}")
            }
            "access" -> {
                val home = sim.homes[player.id]
                if (home == null) { say("You do not own a house yet.", "WARNING"); return true }
                val policy = when (parts.getOrNull(2)?.lowercase()) {
                    "owner", "owner_only", "private" -> HomeAccessPolicy.OWNER_ONLY
                    "friends", "friend" -> HomeAccessPolicy.FRIENDS
                    "public", "open" -> HomeAccessPolicy.PUBLIC
                    else -> {
                        say("Usage: /house access <owner|friends|public>", "WARNING")
                        return true
                    }
                }
                setAccess(sim, player.id, policy, out)
                say("House access set to ${policy.name}.")
            }
            "invite", "uninvite" -> {
                val home = sim.homes[player.id]
                if (home == null) { say("You do not own a house yet.", "WARNING"); return true }
                val targetName = parts.getOrNull(2).orEmpty()
                val target = sim.players.values.firstOrNull { it.name.equals(targetName, ignoreCase = true) }
                if (target == null) {
                    say("Name a player who is online: /house ${parts[1].lowercase()} <name>", "WARNING")
                    return true
                }
                if (parts[1].lowercase() == "invite") {
                    if (target.id == player.id) { say("You already own this house.", "WARNING"); return true }
                    invite(sim, player.id, target.id)
                    say("${target.name} is now invited to your house.")
                } else {
                    uninvite(sim, player.id, target.id, out)
                    say("${target.name} was removed from your house invite list.")
                }
            }
            "leave" -> {
                if (!leaveHome(sim, player, out)) {
                    say("You are not inside a house.", "WARNING")
                }
            }
            else -> say("Usage: /house [info] | access <owner|friends|public> | invite <name> | uninvite <name> | leave", "WARNING")
        }
        return true
    }
}
