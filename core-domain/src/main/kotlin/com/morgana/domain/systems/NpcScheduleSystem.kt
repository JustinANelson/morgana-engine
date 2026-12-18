package com.morgana.domain.systems

import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.entity.MapNpcInstance
import com.morgana.domain.stats.VitalState
import com.morgana.domain.game.NpcSchedulesDefinition
import com.morgana.domain.game.NpcStop
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.script.ScriptTileQueries
import com.morgana.domain.sim.GameSystem
import com.morgana.domain.sim.MonsterBehavior
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.sim.TickParticipant
import com.morgana.domain.sim.TickStage
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.sim.canNpcStepTo
import com.morgana.domain.sim.contentMapId
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.TileCoord

/**
 * Villager schedules (`game.json` `npcSchedules`, [NpcSchedulesDefinition]): each NPC with a routine has exactly one copy in the
 * world, instance id `villager-<npcId>`, which this system places and walks. At every step it looks up the stop in force on the
 * clock, walks a shortest path towards it one tile per `moveSpeedTicks` of the NPC and, when the stop is on another map, heads for
 * a warp tile on the way there (maps are linked by their warp tiles) and steps through it.
 *
 * - Nothing is kept outside the world: the NPC's tile, map and last move tick are its [MapNpcInstance], so saving, replays and the
 *   state hash see it. A missing copy (a fresh server, a reset map) is placed straight at the stop in force.
 * - Someone in the way: the NPC waits, and after `stuckTicks` walks through them. A stop it cannot reach puts it there at once.
 * - The kernel's own wandering leaves these NPCs alone ([holdsStill]).
 */
object NpcScheduleSystem : TickParticipant, MonsterBehavior, GameSystem {
    override val key: String = OptionalModule.NPC_SCHEDULES.configKey
    override val stage: TickStage = TickStage.AFTER_NPCS

    const val INSTANCE_PREFIX = "villager-"

    fun instanceIdFor(npcId: Int): String = "$INSTANCE_PREFIX$npcId"

    private fun rules(sim: WorldSimulation): NpcSchedulesDefinition? = sim.game.definition.npcSchedules?.takeIf { it.routines.isNotEmpty() }

    override fun holdsStill(sim: WorldSimulation, npc: MapNpcInstance, def: NpcDefinition): Boolean =
        npc.instanceId.startsWith(INSTANCE_PREFIX) && rules(sim)?.npcIds?.contains(npc.npcId) == true

    /** The stop [npcId] is heading for now, or null when it keeps no routine today (or the game has no clock). */
    fun currentStop(sim: WorldSimulation, npcId: Int): NpcStop? {
        val r = rules(sim) ?: return null
        val time = sim.clockNow() ?: return null
        return r.routineFor(npcId, time) { flag -> WorldFlagSystem.isSet(sim, flag) }?.stopAt(NpcStop.minuteAt(time.timeOfDayPermille))
    }

    /** Where the scheduled copy of [npcId] is now, or null when it is not in the world. */
    fun find(sim: WorldSimulation, npcId: Int): MapNpcInstance? {
        val id = instanceIdFor(npcId)
        for ((_, list) in sim.mapNpcs) list.firstOrNull { it.instanceId == id }?.let { return it }
        return null
    }

    override fun onTick(sim: WorldSimulation, out: MutableList<WorldSimulationEvent>) {
        val r = rules(sim) ?: return
        for (npcId in r.npcIds) {
            val def = sim.npcs[npcId] ?: continue
            val stop = currentStop(sim, npcId) ?: continue
            val npc = find(sim, npcId)
            if (npc == null) {
                place(sim, def, stop, out)
                continue
            }
            if (sim.currentTick - npc.lastMoveTick < def.moveSpeedTicks.coerceAtLeast(1)) continue
            walk(sim, r, npc, stop, out)
        }
    }

    private fun place(sim: WorldSimulation, def: NpcDefinition, stop: NpcStop, out: MutableList<WorldSimulationEvent>) {
        if (sim.maps[stop.mapId] == null) return
        sim.spawnScriptNpc(ScriptEffect.SpawnNpc(stop.mapId, def.id, stop.x, stop.y, instanceIdFor(def.id), "none"), out)
        val placed = find(sim, def.id) ?: return
        val faced = placed.copy(direction = stop.facing ?: placed.direction, lastMoveTick = sim.currentTick)
        replace(sim, placed, faced, out)
    }

    private fun walk(sim: WorldSimulation, r: NpcSchedulesDefinition, npc: MapNpcInstance, stop: NpcStop, out: MutableList<WorldSimulationEvent>) {
        val map = sim.maps[npc.mapId] ?: return
        val here = TileCoord(npc.tileX, npc.tileY)
        if (sim.contentMapId(npc.mapId) == stop.mapId) {
            val goal = TileCoord(stop.x, stop.y)
            if (here == goal) {
                val facing = stop.facing
                if (facing != null && npc.direction != facing) replace(sim, npc, npc.copy(direction = facing, lastMoveTick = sim.currentTick), out)
                return
            }
            stepToward(sim, r, map, npc, goal, arriveBeside = true, out = out, onNoPath = { teleport(sim, npc, stop, out) })
            return
        }
        // On another map: head for a warp tile that leads one map nearer the stop, and through it.
        val nextMap = nextMapToward(sim, sim.contentMapId(npc.mapId), stop.mapId)
        if (nextMap == null) {
            teleport(sim, npc, stop, out)
            return
        }
        val warps = warpTiles(map).filter { it.second.targetMapId == nextMap }
        if (warps.isEmpty()) {
            teleport(sim, npc, stop, out)
            return
        }
        warps.firstOrNull { it.first == here }?.let { (_, warp) ->
            cross(sim, npc, warp, out)
            return
        }
        val goal = warps.minWith(compareBy({ it.first.manhattanDistanceTo(here) }, { it.first.y }, { it.first.x })).first
        stepToward(sim, r, map, npc, goal, arriveBeside = false, out = out, onNoPath = { teleport(sim, npc, stop, out) })
    }

    /**
     * One step of [npc] along a shortest path to [goal]. Someone standing on the next tile holds the NPC back for `stuckTicks`;
     * when that tile is the goal itself and [arriveBeside] is set, standing next to it counts as arrived.
     */
    private fun stepToward(
        sim: WorldSimulation, r: NpcSchedulesDefinition, map: MapDefinition, npc: MapNpcInstance, goal: TileCoord,
        arriveBeside: Boolean, out: MutableList<WorldSimulationEvent>, onNoPath: () -> Unit
    ) {
        val unlocked = sim.unlockedDoors[map.id]?.keys ?: emptySet()
        val depleted = sim.mapResources[map.id]?.filterValues { it.depleted }?.keys ?: emptySet()
        val path = ScriptTileQueries.findPath(map, npc.tileX, npc.tileY, goal.x, goal.y, r.maxPathNodes) { from, to, dir ->
            map.canTraverse(from, to, dir, isNpc = true, unlockedDoors = unlocked, depletedResources = depleted) &&
                !sim.isTileBlockedByObject(map.id, to.x, to.y)
        }
        if (path == null) {
            onNoPath()
            return
        }
        val next = path.firstOrNull() ?: return
        val here = TileCoord(npc.tileX, npc.tileY)
        val dir = Direction.CARDINALS.firstOrNull { here.step(it) == next } ?: return
        if (!sim.canNpcStepTo(map, here, next, dir)) {
            if (next == goal && arriveBeside) {
                if (npc.direction != dir) replace(sim, npc, npc.copy(direction = dir), out)
                return
            }
            val waited = sim.currentTick - npc.lastMoveTick
            if (r.stuckTicks <= 0 || waited < r.stuckTicks) {
                if (npc.direction != dir) replace(sim, npc, npc.copy(direction = dir), out)
                return
            }
        }
        replace(sim, npc, npc.copy(tileX = next.x, tileY = next.y, direction = dir, lastMoveTick = sim.currentTick), out)
    }

    /** Moves [npc] off its map and onto the warp's target tile. */
    private fun cross(sim: WorldSimulation, npc: MapNpcInstance, warp: TileAttribute.Warp, out: MutableList<WorldSimulationEvent>) {
        if (sim.maps[warp.targetMapId] == null) return
        moveTo(sim, npc, warp.targetMapId, warp.targetX, warp.targetY, warp.targetDirection ?: npc.direction, out)
    }

    /** Puts [npc] at its stop at once (the stop cannot be walked to). */
    private fun teleport(sim: WorldSimulation, npc: MapNpcInstance, stop: NpcStop, out: MutableList<WorldSimulationEvent>) {
        if (sim.maps[stop.mapId] == null) return
        moveTo(sim, npc, stop.mapId, stop.x, stop.y, stop.facing ?: npc.direction, out)
    }

    private fun moveTo(sim: WorldSimulation, npc: MapNpcInstance, mapId: Int, x: Int, y: Int, facing: Direction, out: MutableList<WorldSimulationEvent>) {
        if (mapId == npc.mapId) {
            replace(sim, npc, npc.copy(tileX = x, tileY = y, direction = facing, lastMoveTick = sim.currentTick), out)
            return
        }
        val from = sim.mapNpcs[npc.mapId] ?: return
        from.removeAll { it.instanceId == npc.instanceId }
        val life = sim.game.lifeVitalId
        // Tells the old map's players it is gone, the way a removed NPC is announced.
        out.add(WorldSimulationEvent.NpcUpdated(npc.copy(vitals = npc.vitals + (life to VitalState(0, npc.vitals[life]?.max ?: 1)), respawnAtTick = 0L)))
        val moved = npc.copy(
            mapId = mapId, tileX = x, tileY = y, homeX = x, homeY = y, direction = facing, lastMoveTick = sim.currentTick,
            targetEntityId = null, wanderX = -1, wanderY = -1
        )
        sim.mapNpcs.getOrPut(mapId) { mutableListOf() }.add(moved)
        out.add(WorldSimulationEvent.NpcUpdated(moved))
    }

    private fun replace(sim: WorldSimulation, old: MapNpcInstance, new: MapNpcInstance, out: MutableList<WorldSimulationEvent>) {
        if (old == new) return
        val list = sim.mapNpcs[old.mapId] ?: return
        val i = list.indexOfFirst { it.instanceId == old.instanceId }
        if (i < 0) return
        list[i] = new
        out.add(WorldSimulationEvent.NpcUpdated(new))
    }

    /** The warp tiles of [map], in reading order. */
    private fun warpTiles(map: MapDefinition): List<Pair<TileCoord, TileAttribute.Warp>> {
        val found = ArrayList<Pair<TileCoord, TileAttribute.Warp>>()
        for (y in 0 until map.height) for (x in 0 until map.width) {
            val warp = map.getCell(x, y)?.attributes?.firstOrNull { it is TileAttribute.Warp } as? TileAttribute.Warp ?: continue
            found += TileCoord(x, y) to warp
        }
        return found
    }

    /** The first map to go to from [fromMapId] on a shortest chain of warps to [toMapId] (content maps only), or null when none leads there. */
    fun nextMapToward(sim: WorldSimulation, fromMapId: Int, toMapId: Int): Int? {
        if (fromMapId == toMapId) return toMapId
        val firstHop = HashMap<Int, Int>()
        val queue = ArrayDeque<Int>()
        queue.addLast(fromMapId)
        val seen = hashSetOf(fromMapId)
        while (queue.isNotEmpty()) {
            val at = queue.removeFirst()
            val map = sim.maps[at] ?: continue
            val targets = warpTiles(map).map { it.second.targetMapId }.distinct().sorted()
            for (t in targets) {
                if (t in seen || sim.contentMapId(t) != t || sim.maps[t] == null) continue
                seen += t
                firstHop[t] = if (at == fromMapId) t else firstHop.getValue(at)
                if (t == toMapId) return firstHop[t]
                queue.addLast(t)
            }
        }
        return null
    }
}
