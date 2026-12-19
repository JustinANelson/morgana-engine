package com.morgana.domain.systems

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.WorldObject
import com.morgana.domain.event.QuestObjectiveType
import com.morgana.domain.game.CropDefinition
import com.morgana.domain.game.CropGrowth
import com.morgana.domain.game.FarmingDefinition
import com.morgana.domain.game.WorldObjectKind
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.map.MapLayer
import com.morgana.domain.sim.GameSystem
import com.morgana.domain.sim.GroundInteraction
import com.morgana.domain.sim.ItemUseHandler
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.sim.WorldObjectInteraction
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.sim.advanceQuestProgress
import com.morgana.domain.sim.contentMapId
import com.morgana.domain.sim.grantXpToCharacter
import com.morgana.domain.sim.lifeskillConfig
import com.morgana.domain.sim.onLifeskillActionCompleted
import com.morgana.domain.sim.tellPlayer
import com.morgana.domain.sim.tileWorkRefusal
import com.morgana.domain.spatial.TileCoord

/**
 * Farming (ADR 0019): till the ground, sow seeds, water, harvest. Rules come from `game.json` `farming` ([FarmingDefinition]).
 *
 * - **Soil** is a world object of `farming.soilKind`, placed by interacting with tillable bare ground while carrying a till tool.
 *   Placing it goes through the world-state gates, so a claim keeps others from tilling inside it.
 * - **A crop** lives in its soil's data; [CropGrowth] keeps the tick each stage begins and the tick it withers, so nothing is
 *   ticked and crops grow while nobody is near (or online).
 * - **Sowing**: using a crop's seed while facing empty soil. **Interacting** with soil harvests a ripe crop, clears a withered one,
 *   or waters it (with a watering tool), and otherwise says how it is doing. Every step is an existing input
 *   (`UseInventorySlot`, `InteractFacing`), so touch controls and replays need nothing new.
 * - **Whose land**: planting, harvesting and clearing ask the [com.morgana.domain.sim.TileWorkGate]s (a claim's owner and
 *   helpers only); watering is open to everyone unless `farming.anyoneMayWater` is false.
 */
object FarmingSystem : ItemUseHandler, WorldObjectInteraction, GroundInteraction, GameSystem {
    override val key: String = OptionalModule.FARMING.configKey

    private fun farming(sim: WorldSimulation): FarmingDefinition? = sim.game.definition.farming
    private fun now(sim: WorldSimulation): Long = sim.effectiveWorldTick()

    // ---- tilling (GroundInteraction) --------------------------------------------------------------------------------------------

    override fun interactGround(sim: WorldSimulation, player: CharacterState, mapId: Int, tileX: Int, tileY: Int, out: MutableList<WorldSimulationEvent>): Boolean {
        val f = farming(sim) ?: return false
        if (!hasTool(sim, player, f.tillToolItemIds)) return false
        // On a map that is never tilled the hoe has nothing to say: the use goes on to people nearby and events.
        if (f.tillableMapIds.isNotEmpty() && sim.contentMapId(mapId) !in f.tillableMapIds) return false
        if (!isTillable(sim, f, mapId, tileX, tileY)) {
            out.add(sim.tellPlayer(player, "The ground here cannot be tilled.", "WARNING"))
            return true
        }
        when (val result = WorldStateSystem.place(sim, f.soilKind, mapId, tileX, tileY, player.id, player.guildId, emptyMap(), out)) {
            is WorldObjectResult.Refused -> out.add(sim.tellPlayer(player, result.reason, "WARNING"))
            is WorldObjectResult.Placed -> out.add(WorldSimulationEvent.FloatingTextEmitted(mapId, tileX, tileY, "Tilled", "RESOURCE", "#C08A52"))
        }
        return true
    }

    /** Whether the tile may be tilled: a farming map, no attribute on it, and a ground tile with one of the tillable tags (when the game lists any). */
    fun isTillable(sim: WorldSimulation, f: FarmingDefinition, mapId: Int, tileX: Int, tileY: Int): Boolean {
        if (f.tillableMapIds.isNotEmpty() && sim.contentMapId(mapId) !in f.tillableMapIds) return false
        val map = sim.maps[mapId] ?: return false
        val tile = TileCoord(tileX, tileY)
        if (!map.isInBounds(tile)) return false
        val cell = map.getCell(tile)
        if (cell != null && cell.attributes.isNotEmpty()) return false
        if (f.tillableTileTags.isEmpty()) return true
        val ground = cell?.layers?.get(MapLayer.GROUND) ?: return false
        val tags = sim.tilesets[ground.tilesetId]?.propertiesAt(ground.srcTileX, ground.srcTileY)?.tags.orEmpty()
        return f.tillableTileTags.any { it in tags }
    }

    /** Whether the tile acts as a greenhouse (ignoring seasonal planting and withering rules). */
    fun isGreenhouse(sim: WorldSimulation, f: FarmingDefinition, mapId: Int, tileX: Int, tileY: Int): Boolean {
        if (f.greenhouseMapIds.isNotEmpty() && sim.contentMapId(mapId) in f.greenhouseMapIds) return true
        if (f.greenhouseTileTags.isEmpty()) return false
        val map = sim.maps[mapId] ?: return false
        val ground = map.getCell(TileCoord(tileX, tileY))?.layers?.get(MapLayer.GROUND) ?: return false
        val tags = sim.tilesets[ground.tilesetId]?.propertiesAt(ground.srcTileX, ground.srcTileY)?.tags.orEmpty()
        return f.greenhouseTileTags.any { it in tags }
    }

    // ---- sowing (ItemUseHandler) ------------------------------------------------------------------------------------------------

    override fun use(sim: WorldSimulation, player: CharacterState, slotIndex: Int, item: ItemDefinition, out: MutableList<WorldSimulationEvent>): Boolean {
        val f = farming(sim) ?: return false
        val crop = f.cropForSeed(item.id) ?: return false
        val facing = player.position.tileCoord.step(player.position.direction)
        val mapId = player.position.mapId
        val soil = sim.worldObjectAt(mapId, facing.x, facing.y)?.takeIf { it.kind == f.soilKind }
        val now = now(sim)
        val greenhouse = isGreenhouse(sim, f, mapId, facing.x, facing.y)
        val refusal = when {
            soil == null -> "Sow seeds in tilled soil."
            soil.data[CropGrowth.KEY_CROP] != null -> "Something is already growing there."
            !greenhouse && !CropGrowth.inSeason(crop, now, sim.clock) -> "${crop.displayName} can only be planted in ${crop.seasons.joinToString(", ")}."
            else -> sim.tileWorkRefusal(player.id, mapId, facing.x, facing.y)
        }
        if (refusal != null || soil == null) {
            out.add(sim.tellPlayer(player, refusal ?: "Sow seeds in tilled soil.", "WARNING"))
            return true
        }
        val (inventory, _) = player.inventory.removeFromSlot(slotIndex, 1) ?: return true
        val updated = player.copy(inventory = inventory)
        sim.players[player.id] = updated
        out.add(WorldSimulationEvent.CharacterUpdated(updated))
        out.add(WorldSimulationEvent.ItemUsed(player.id, item.id, slotIndex))
        WorldStateSystem.setData(sim, soil.id, CropGrowth.plant(crop, soil.data, now, sim.clock, ignoreSeasons = greenhouse), out)
        out.add(WorldSimulationEvent.FloatingTextEmitted(mapId, facing.x, facing.y, "Planted ${crop.displayName}", "RESOURCE", "#A3E635"))
        return true
    }

    // ---- tending, harvesting, clearing (WorldObjectInteraction) -----------------------------------------------------------------

    override fun interact(sim: WorldSimulation, player: CharacterState, obj: WorldObject, kind: WorldObjectKind, out: MutableList<WorldSimulationEvent>): Boolean {
        val f = farming(sim) ?: return false
        if (obj.kind != f.soilKind) return false
        val now = now(sim)
        val crop = obj.data[CropGrowth.KEY_CROP]?.let { f.crop(it) }
        val canWater = hasTool(sim, player, f.waterToolItemIds)
        if (crop == null) {
            // Empty soil (or a crop the game no longer has, which is cleared like a withered one).
            if (obj.data[CropGrowth.KEY_CROP] != null) return clear(sim, player, obj, out)
            val watered = (obj.data[CropGrowth.KEY_WATERED_UNTIL]?.toLongOrNull() ?: Long.MIN_VALUE) > now
            if (canWater && !watered) return water(sim, f, player, obj, null, out)
            out.add(sim.tellPlayer(player, if (watered) "Watered soil, ready for seeds." else "Tilled soil, ready for seeds.", "INFO"))
            return true
        }
        val state = CropGrowth.state(crop, obj.data, now)
        return when {
            state.withered -> clear(sim, player, obj, out)
            state.ripe -> harvest(sim, player, obj, crop, out)
            canWater && !state.wateredNow -> water(sim, f, player, obj, crop, out)
            else -> {
                out.add(sim.tellPlayer(player, describe(sim, crop, state, now), "INFO"))
                true
            }
        }
    }

    private fun water(sim: WorldSimulation, f: FarmingDefinition, player: CharacterState, obj: WorldObject, crop: CropDefinition?, out: MutableList<WorldSimulationEvent>): Boolean {
        if (!f.anyoneMayWater) {
            sim.tileWorkRefusal(player.id, obj.mapId, obj.tileX, obj.tileY)?.let {
                out.add(sim.tellPlayer(player, it, "WARNING"))
                return true
            }
        }
        val now = now(sim)
        val greenhouse = isGreenhouse(sim, f, obj.mapId, obj.tileX, obj.tileY)
        WorldStateSystem.setData(sim, obj.id, CropGrowth.water(crop, obj.data, now, f.wateredTicks(sim.game.definition.clock), sim.clock, ignoreSeasons = greenhouse), out)
        out.add(WorldSimulationEvent.FloatingTextEmitted(obj.mapId, obj.tileX, obj.tileY, "Watered", "RESOURCE", "#60A5FA"))
        return true
    }

    /** Waters the soil world object at ([tileX], [tileY]) on [mapId] (no-op if none or not soil); returns whether soil was watered. */
    fun waterTile(sim: WorldSimulation, mapId: Int, tileX: Int, tileY: Int, ticksOverride: Long = 0L, out: MutableList<WorldSimulationEvent>): Boolean {
        val f = farming(sim) ?: return false
        val obj = sim.worldObjectAt(mapId, tileX, tileY)?.takeIf { it.kind == f.soilKind } ?: return false
        val crop = obj.data[CropGrowth.KEY_CROP]?.let { f.crop(it) }
        val ticks = if (ticksOverride > 0L) ticksOverride else f.wateredTicks(sim.game.definition.clock)
        val greenhouse = isGreenhouse(sim, f, mapId, tileX, tileY)
        WorldStateSystem.setData(sim, obj.id, CropGrowth.water(crop, obj.data, now(sim), ticks, sim.clock, ignoreSeasons = greenhouse), out)
        return true
    }

    private fun harvest(sim: WorldSimulation, player: CharacterState, obj: WorldObject, crop: CropDefinition, out: MutableList<WorldSimulationEvent>): Boolean {
        sim.tileWorkRefusal(player.id, obj.mapId, obj.tileX, obj.tileY)?.let {
            out.add(sim.tellPlayer(player, it, "WARNING"))
            return true
        }
        val produce = sim.items[crop.produceItemId]
        val baseAmount = sim.rng.nextIntInclusive(crop.minYield, crop.maxYield)
        if (produce != null && baseAmount > 0 && player.inventory.addItem(produce, baseAmount).overflowAmount > 0) {
            out.add(sim.tellPlayer(player, "Your bag is too full to harvest ${crop.displayName}.", "WARNING"))
            return true
        }
        val lifeskillBonusPct = farming(sim)?.lifeskillId?.takeIf { it.isNotBlank() }?.let { lsId ->
            sim.lifeskillConfig()?.findLifeskill(lsId)?.let { ls ->
                sim.onLifeskillActionCompleted(player.id, ls, "", out)
            }
        } ?: 0
        var bonusQty = if (lifeskillBonusPct > 0 && baseAmount > 0 && sim.rng.rollBasisPoints(lifeskillBonusPct * 100)) 1 else 0
        val currentPlayer = sim.players[player.id] ?: player
        if (produce != null && baseAmount > 0) {
            var totalAmount = baseAmount + bonusQty
            var added = currentPlayer.inventory.addItem(produce, totalAmount)
            if (added.overflowAmount > 0 && bonusQty > 0) {
                bonusQty = 0
                totalAmount = baseAmount
                added = currentPlayer.inventory.addItem(produce, totalAmount)
            }
            val updated = currentPlayer.copy(inventory = added.updatedInventory)
            sim.players[player.id] = updated
            out.add(WorldSimulationEvent.CharacterUpdated(updated))
            out.add(
                WorldSimulationEvent.FloatingTextEmitted(
                    obj.mapId,
                    obj.tileX,
                    obj.tileY,
                    if (bonusQty > 0) "+$totalAmount ${produce.name} (Bonus!)" else "+$totalAmount ${produce.name}",
                    "RESOURCE",
                    if (bonusQty > 0) "#FACC15" else "#A3E635"
                )
            )
            sim.advanceQuestProgress(player.id, QuestObjectiveType.COLLECT_ITEM, produce.id, totalAmount, out)
        }
        val greenhouse = farming(sim)?.let { isGreenhouse(sim, it, obj.mapId, obj.tileX, obj.tileY) } ?: false
        WorldStateSystem.setData(sim, obj.id, CropGrowth.harvested(crop, obj.data, now(sim), sim.clock, ignoreSeasons = greenhouse), out)
        if (crop.xpReward > 0) sim.grantXpToCharacter(player.id, crop.xpReward, out)
        return true
    }

    private fun clear(sim: WorldSimulation, player: CharacterState, obj: WorldObject, out: MutableList<WorldSimulationEvent>): Boolean {
        sim.tileWorkRefusal(player.id, obj.mapId, obj.tileX, obj.tileY)?.let {
            out.add(sim.tellPlayer(player, it, "WARNING"))
            return true
        }
        WorldStateSystem.setData(sim, obj.id, CropGrowth.cleared(obj.data), out)
        out.add(WorldSimulationEvent.FloatingTextEmitted(obj.mapId, obj.tileX, obj.tileY, "Cleared", "RESOURCE", "#A8A29E"))
        return true
    }

    /** "Parsnip: Sprout (2 of 4), watered, next stage in 5h 20m" in game time when the game has a clock. */
    private fun describe(sim: WorldSimulation, crop: CropDefinition, state: CropGrowth.State, now: Long): String {
        val stageName = crop.stages.getOrNull(state.stage)?.name?.takeIf { it.isNotBlank() } ?: "Growing"
        val parts = mutableListOf("${crop.displayName}: $stageName (${state.stage + 1} of ${crop.stages.size})")
        parts += if (state.wateredNow) "watered" else "dry"
        val next = state.nextStageTick
        val day = sim.game.definition.clock?.dayLengthTicks?.toLong()
        parts += when {
            next == null -> "needs water to grow"
            day != null -> "next stage in ${gameTime(next - now, day)}"
            else -> "growing"
        }
        return parts.joinToString(", ")
    }

    private fun gameTime(ticks: Long, dayLength: Long): String {
        val minutes = (ticks.coerceAtLeast(0L) * 1440L + dayLength - 1) / dayLength
        val days = minutes / 1440L
        val hours = (minutes % 1440L) / 60L
        val mins = minutes % 60L
        return when {
            days > 0 -> "${days}d ${hours}h"
            hours > 0 -> "${hours}h ${mins}m"
            else -> "${mins.coerceAtLeast(1)}m"
        }
    }

    /** Whether the character carries (in the bag or any equipment slot) one of [itemIds]. */
    private fun hasTool(sim: WorldSimulation, player: CharacterState, itemIds: List<Int>): Boolean {
        if (itemIds.isEmpty()) return false
        if (player.equipment.equipped.values.any { it.itemId in itemIds }) return true
        return player.inventory.slots.any { it != null && it.itemId in itemIds }
    }
}
