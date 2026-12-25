package com.morgana.domain.sim

import com.morgana.domain.entity.MapNpcInstance
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.TileCoord

/** Returns the `(width, height)` tile footprint of [npc] (`1 x 1` when no override is configured). */
internal fun WorldSimulation.npcFootprint(npc: MapNpcInstance): Pair<Int, Int> {
    val def = npcs[npc.npcId] ?: return 1 to 1
    return def.footprintWidth.coerceIn(1, 8) to def.footprintHeight.coerceIn(1, 8)
}

/** True when [npc]'s tile footprint covers ([x], [y]). Fast-paths `1 x 1`. */
internal fun WorldSimulation.npcOccupiesTile(npc: MapNpcInstance, x: Int, y: Int): Boolean {
    val def = npcs[npc.npcId]
    if (def == null || (def.footprintWidth == 1 && def.footprintHeight == 1)) {
        return npc.tileX == x && npc.tileY == y
    }
    return def.occupies(npc.tileX, npc.tileY, x, y)
}

/** Center of [npc]'s body/footprint in map pixels. Equals `bodyX + ts/2, bodyY + ts/2` for `1 x 1`. */
internal fun WorldSimulation.npcBodyCenterPixels(npc: MapNpcInstance, tileSize: Int): Pair<Float, Float> {
    val def = npcs[npc.npcId]
    if (def == null || (def.footprintWidth == 1 && def.footprintHeight == 1)) {
        return (npc.bodyX(tileSize) + tileSize / 2f) to (npc.bodyY(tileSize) + tileSize / 2f)
    }
    return def.footprintCenterPixels(npc.bodyX(tileSize), npc.bodyY(tileSize), tileSize)
}

/** Extra pixel hit-radius beyond the standard disc for multi-tile NPCs (`0f` for `1 x 1`). */
internal fun WorldSimulation.npcHitRadiusBonus(npc: MapNpcInstance, tileSize: Int): Float {
    val def = npcs[npc.npcId] ?: return 0f
    return def.extraRadiusPixels(tileSize)
}

/** True when [npc]'s entire `w x h` footprint can sit at ([anchorX], [anchorY]) without colliding. */
internal fun WorldSimulation.canNpcOccupyFootprint(
    map: MapDefinition,
    from: TileCoord,
    anchorX: Int,
    anchorY: Int,
    w: Int,
    h: Int,
    dir: Direction,
    ignoreNpcInstanceId: String? = null
): Boolean {
    val unlocked = unlockedDoors[map.id]?.keys ?: emptySet()
    val depleted = mapResources[map.id]?.filterValues { it.depleted }?.keys ?: emptySet()
    for (dy in 0 until h) {
        for (dx in 0 until w) {
            val tx = anchorX + dx
            val ty = anchorY + dy
            val tile = TileCoord(tx, ty)
            if (!map.isInBounds(tile)) return false
            val wasInside = tx in from.x until (from.x + w) && ty in from.y until (from.y + h)
            if (!wasInside) {
                val cell = map.getCell(tile) ?: return false
                if (cell.isBlocked || cell.has<com.morgana.domain.map.TileAttribute.NpcAvoid>()) return false
                if (!map.canTraverse(from, tile, dir, isNpc = true, unlockedDoors = unlocked, depletedResources = depleted)) {
                    // For multi-tile bodies sliding laterally, check adjacent cell only when entering from an adjacent edge.
                    if (w == 1 && h == 1) return false
                }
            }
            if (isTileBlockedByObject(map.id, tx, ty)) return false
            val playerHere = players.values.any {
                it.isAlive(game.lifeVitalId) && it.position.mapId == map.id && it.position.tileX == tx && it.position.tileY == ty
            }
            if (playerHere) return false
            val npcHere = mapNpcs[map.id]?.any {
                it.isAlive && it.instanceId != ignoreNpcInstanceId && npcOccupiesTile(it, tx, ty)
            } ?: false
            if (npcHere) return false
        }
    }
    return true
}
