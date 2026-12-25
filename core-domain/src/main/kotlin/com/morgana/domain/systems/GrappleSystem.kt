package com.morgana.domain.systems

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.sim.ChatCommandHandler
import com.morgana.domain.sim.GameSystem
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.sim.PlayerActivity
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.sim.actionBlocked
import com.morgana.domain.sim.isOn
import com.morgana.domain.sim.npcOccupiesTile
import com.morgana.domain.sim.tellPlayer
import com.morgana.domain.spatial.TileCoord
import com.morgana.domain.spatial.WorldPosition

/**
 * Grapple / hookshot traversal: pulls a character across blocked gaps in their facing direction
 * to a [TileAttribute.GrappleAnchor] tile (landing on the anchor if walkable, or the tile in front of it).
 */
object GrappleSystem : ChatCommandHandler, GameSystem {
    override val key: String = OptionalModule.GRAPPLE.configKey
    const val DEFAULT_MAX_RANGE = 6

    fun grapple(
        sim: WorldSimulation,
        characterId: String,
        maxRange: Int = DEFAULT_MAX_RANGE
    ): List<WorldSimulationEvent> {
        val player = sim.players[characterId] ?: return emptyList()
        if (!sim.isOn(this)) {
            return listOf(sim.tellPlayer(player, "Grappling is not enabled in this realm.", "WARNING"))
        }
        if (!player.isAlive(sim.game.lifeVitalId) && !player.isGhost) return emptyList()
        if (player.statusEffects.any { it.preventsMovement }) return emptyList()
        if (sim.actionBlocked(characterId, PlayerActivity.MOVE)) return emptyList()

        val map = sim.maps[player.position.mapId] ?: return emptyList()
        val dir = player.position.direction.primaryCardinal()
        val origin = player.position.tileCoord
        val range = maxRange.coerceIn(1, 16)
        val zLevelsOn = sim.modules.isEnabled(OptionalModule.Z_LEVELS)

        var prevCoord = origin
        for (step in 1..range) {
            val coord = TileCoord(origin.x + dir.dx * step, origin.y + dir.dy * step)
            if (!map.isInBounds(coord)) break
            val cell = map.getCell(coord) ?: break
            if (cell.find<TileAttribute.GrappleAnchor>() != null) {
                val landing = if (!cell.isBlocked) coord else if (step > 1) prevCoord else null
                val landingCell = landing?.let { map.getCell(it) }
                if (landing == null || landingCell == null || landingCell.isBlocked) {
                    return listOf(sim.tellPlayer(player, "Grapple landing is blocked.", "WARNING"))
                }
                val occupiedByNpc = sim.mapNpcs[map.id]?.any {
                    it.isAlive && sim.npcOccupiesTile(it, landing.x, landing.y) &&
                        (!zLevelsOn || player.position.zLevel == 0)
                } == true
                if (occupiedByNpc || sim.isTileBlockedByObject(map.id, landing.x, landing.y)) {
                    return listOf(sim.tellPlayer(player, "Grapple landing is occupied.", "WARNING"))
                }

                val updated = player.copy(
                    position = WorldPosition.fromTile(
                        mapId = map.id,
                        tileX = landing.x,
                        tileY = landing.y,
                        direction = player.position.direction,
                        tileSize = map.tileSize,
                        zLevel = player.position.zLevel
                    ),
                    lastMoveTick = sim.currentTick
                )
                sim.players[characterId] = updated
                return listOf(
                    WorldSimulationEvent.SkillEffect(
                        mapId = map.id,
                        tileX = coord.x,
                        tileY = coord.y,
                        effect = "TETHER",
                        fromX = origin.x.toFloat(),
                        fromY = origin.y.toFloat(),
                        toX = coord.x.toFloat(),
                        toY = coord.y.toFloat(),
                        radius = 24f,
                        delayTicks = 0,
                        spanTicks = 9
                    ),
                    WorldSimulationEvent.PlayerMoved(updated, map.id, map.id),
                    WorldSimulationEvent.CharacterUpdated(updated)
                )
            }
            prevCoord = coord
        }
        return listOf(sim.tellPlayer(player, "No grapple anchor in range.", "WARNING"))
    }

    override fun handle(
        sim: WorldSimulation,
        player: CharacterState,
        parts: List<String>,
        out: MutableList<WorldSimulationEvent>
    ): Boolean {
        if (parts.firstOrNull()?.lowercase() != "grapple") return false
        val range = parts.getOrNull(1)?.toIntOrNull() ?: DEFAULT_MAX_RANGE
        out.addAll(grapple(sim, player.id, range))
        return true
    }
}
