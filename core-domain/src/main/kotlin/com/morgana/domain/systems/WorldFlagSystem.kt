package com.morgana.domain.systems

import com.morgana.domain.game.WorldFlagArea
import com.morgana.domain.game.WorldFlagsDefinition
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.sim.GameSystem
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.sim.TickParticipant
import com.morgana.domain.sim.TickStage
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent

/**
 * Server-wide flags (`game.json` `worldFlags`, [WorldFlagsDefinition]). A flag is the world switch of the same id; this system
 * keeps each [WorldFlagArea] looking the way its flag says.
 *
 * - Every tick, each tile of a locked area is set to its locked look, worked out from the tile as the map file has it (layers
 *   hidden, the cover laid on, blocked). A server start, a reloaded map or a flag switched by an event all settle on the next tick.
 * - When an area unlocks, the tiles that still have the locked look are put back as the map file has them; a tile some script has
 *   changed since is left to that script.
 * - Nothing is kept outside the world: the flag is a world switch and the tiles are the run-time tile changes of the map, so saves,
 *   replays and the state hash see both.
 */
object WorldFlagSystem : TickParticipant, GameSystem {
    override val key: String = OptionalModule.WORLD_FLAGS.configKey
    override val stage: TickStage = TickStage.AFTER_EVENTS

    fun rules(sim: WorldSimulation): WorldFlagsDefinition? =
        sim.game.definition.worldFlags?.takeIf { it.flags.isNotEmpty() }

    /** Whether the flag [id] is set (its world switch is on). */
    fun isSet(sim: WorldSimulation, id: String): Boolean = sim.worldSwitches[id] == true

    /**
     * Sets or clears the declared flag [id]; false when the system is off, the flag is not declared or it already had that value.
     * The areas follow on the same call, so the next snapshot a player gets already shows them.
     */
    fun set(sim: WorldSimulation, id: String, on: Boolean, out: MutableList<WorldSimulationEvent>): Boolean {
        val r = rules(sim) ?: return false
        if (r.flag(id) == null) return false
        if (isSet(sim, id) == on) return false
        sim.worldSwitches[id] = on
        apply(sim, r, out)
        return true
    }

    /** Whether [area] shows its locked look now. */
    fun isLocked(sim: WorldSimulation, area: WorldFlagArea): Boolean = isSet(sim, area.flag) == area.lockedWhenSet

    override fun onTick(sim: WorldSimulation, out: MutableList<WorldSimulationEvent>) {
        val r = rules(sim) ?: return
        apply(sim, r, out)
    }

    private fun apply(sim: WorldSimulation, r: WorldFlagsDefinition, out: MutableList<WorldSimulationEvent>) {
        for (area in r.areas) {
            val map = sim.maps[area.mapId] ?: continue
            val locked = isLocked(sim, area)
            for (ty in area.y until area.y + area.height) {
                for (tx in area.x until area.x + area.width) {
                    if (!map.isInBounds(tx, ty)) continue
                    val authored = sim.authoredCell(area.mapId, tx, ty) ?: continue
                    val lockedCell = lockedLook(authored, area)
                    if (lockedCell == authored) continue
                    val current = sim.maps[area.mapId]?.let { it.cells[it.cellIndex(tx, ty)] } ?: continue
                    if (locked) {
                        if (current != lockedCell) sim.setTileCell(area.mapId, tx, ty, lockedCell, out)
                    } else if (current == lockedCell) {
                        sim.restoreTile(area.mapId, tx, ty, out)
                    }
                }
            }
        }
    }

    /** [cell] as [area] shows it while locked. */
    fun lockedLook(cell: MapCell, area: WorldFlagArea): MapCell {
        val layers = cell.layers.filter { (layer, placement) -> layer !in area.hideLayers && placement.tilesetId !in area.hideTilesets }.toMutableMap()
        area.cover?.let { layers[it.layer] = com.morgana.domain.map.TilePlacement(it.tilesetId, it.srcTileX, it.srcTileY) }
        return if (area.blocked) MapCell(layers, TileAttribute.Blocked, emptyList()) else cell.copy(layers = layers)
    }
}
