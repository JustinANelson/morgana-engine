package com.morgana.domain.sim

import com.morgana.domain.access.AccessLevel
import com.morgana.domain.access.PermissionFlag
import com.morgana.domain.combat.CombatModule
import com.morgana.domain.combat.RealtimeCombatModule
import com.morgana.domain.content.AnimationDefinition
import com.morgana.domain.content.ClassDefinition
import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.content.RecipeDefinition
import com.morgana.domain.content.ResourceDefinition
import com.morgana.domain.content.ShopDefinition
import com.morgana.domain.content.SpellDefinition
import com.morgana.domain.content.SpellTargetType
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.GuildDocument
import com.morgana.domain.entity.MapGroundItem
import com.morgana.domain.entity.MapNpcInstance
import com.morgana.domain.entity.MapProjectile
import com.morgana.domain.entity.PkMode
import com.morgana.domain.entity.MapResourceState
import com.morgana.domain.entity.PartyState
import com.morgana.domain.entity.TradeSessionState
import com.morgana.domain.event.CommonEventDefinition
import com.morgana.domain.event.CommonEventTrigger
import com.morgana.domain.event.EventCommand
import com.morgana.domain.event.EventDefinition
import com.morgana.domain.event.EventPage
import com.morgana.domain.event.EventTriggerType
import com.morgana.domain.event.PlayerQuestState
import com.morgana.domain.event.QuestDefinition
import com.morgana.domain.event.QuestObjectiveType
import com.morgana.domain.event.QuestStatus
import com.morgana.domain.item.EquipmentSlot
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemStack
import com.morgana.domain.item.ItemType
import com.morgana.domain.item.ToolType
import com.morgana.domain.item.WeaponStyle
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapMoral
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.map.VitalType
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.VitalRole
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.MovementMode
import com.morgana.domain.spatial.TileCoord
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.stats.ActiveStatusEffect
import com.morgana.domain.stats.StatusEffectType
import com.morgana.domain.stats.VitalState
import com.morgana.domain.script.NoOpScriptRuntime
import com.morgana.domain.script.ScriptEntitySnapshot
import com.morgana.domain.script.ScriptMapSnapshot
import com.morgana.domain.script.ScriptNpcSnapshot
import com.morgana.domain.script.ScriptPlayerSnapshot
import com.morgana.domain.script.ScriptRuntime
import com.morgana.domain.script.ScriptWorldView
import com.morgana.domain.script.ScriptEffect
import kotlin.math.abs
import kotlin.math.max

/** Script world-view adapter and snapshot/trace/anchor DTOs. */

internal fun WorldSimulation.buildScriptWorldView(): ScriptWorldView = object : ScriptWorldView {
    override val currentTick: Long get() = this@buildScriptWorldView.effectiveWorldTick()

    override val clock: com.morgana.domain.game.ClockTime? get() = clockNow()

    override val wallClockMillis: Long get() = this@buildScriptWorldView.wallClockMillis

    private fun snapshotOf(o: com.morgana.domain.entity.WorldObject): com.morgana.domain.script.ScriptObjectSnapshot {
        val kind = game.definition.worldObjects?.kind(o.kind)
        return com.morgana.domain.script.ScriptObjectSnapshot(
            o.id, o.kind, o.mapId, o.tileX, o.tileY, o.ownerCharacterId, o.ownerGuildId, o.hp, o.data,
            kind?.maxHp ?: 0,
            kind?.widthTiles ?: 1,
            kind?.heightTiles ?: 1
        )
    }

    override fun worldObjectsOnMap(mapId: Int) = this@buildScriptWorldView.worldObjectsOn(mapId).sortedBy { it.id }.map(::snapshotOf)

    override fun getWorldObject(id: String) = this@buildScriptWorldView.worldObject(id)?.let(::snapshotOf)

    override fun worldObjectsNear(mapId: Int, x: Int, y: Int, radius: Int): List<com.morgana.domain.script.ScriptObjectSnapshot> {
        fun dist(o: com.morgana.domain.entity.WorldObject): Int {
            val kind = game.definition.worldObjects?.kind(o.kind)
            val maxX = o.tileX + (kind?.widthTiles ?: 1).coerceAtLeast(1) - 1
            val maxY = o.tileY + (kind?.heightTiles ?: 1).coerceAtLeast(1) - 1
            val dx = when { x < o.tileX -> o.tileX - x; x > maxX -> x - maxX; else -> 0 }
            val dy = when { y < o.tileY -> o.tileY - y; y > maxY -> y - maxY; else -> 0 }
            return maxOf(dx, dy)
        }
        return this@buildScriptWorldView.worldObjectsOn(mapId)
            .filter { dist(it) <= radius }
            .sortedWith(compareBy({ dist(it) }, { it.id }))
            .map(::snapshotOf)
    }

    override fun random(min: Int, max: Int): Int {
        return rng.nextIntInclusive(min, max)
    }

    override fun getPlayer(playerId: String): ScriptPlayerSnapshot? {
        val p = players[playerId] ?: return null
        return ScriptPlayerSnapshot(
            id = p.id,
            name = p.name,
            mapId = p.position.mapId,
            x = p.position.tileX,
            y = p.position.tileY,
            direction = p.position.direction,
            level = p.level,
            attributes = p.attributes,
            effectiveAttributes = p.effectiveAttributes(game, items),
            vitals = p.vitals,
            accessLevel = p.accessLevel.rank,
            classId = p.classId,
            lastAttackTick = p.lastAttackTick,
            weaponItemId = p.equipment.getEquipped(EquipmentSlot.WEAPON)?.itemId,
            ammoItemId = p.equipment.getEquipped(EquipmentSlot.AMMO)?.itemId,
            pixelX = (p.position.pixelX + com.morgana.domain.script.PIXELS_PER_TILE / 2).toInt(),
            pixelY = (p.position.pixelY + com.morgana.domain.script.PIXELS_PER_TILE / 2).toInt(),
            variables = p.variables,
            companionNpcIds = p.companionNpcIds,
            partySize = p.partyId?.let { parties[it]?.memberCharacterIds?.size } ?: 1
        )
    }

    override fun populationPercent(mapId: Int): Int = this@buildScriptWorldView.populationPercent(mapId)

    override fun itemCount(playerId: String, itemId: Int): Int = players[playerId]?.inventory?.totalCountOf(itemId) ?: 0
    override fun bag(playerId: String): List<com.morgana.domain.script.ScriptBagSlot> =
        players[playerId]?.inventory?.slots.orEmpty().mapIndexedNotNull { i, stack ->
            stack?.let { com.morgana.domain.script.ScriptBagSlot(i, it.itemId, it.amount, it.plus, it.rolls?.rarity.orEmpty()) }
        }

    override fun equippedGear(playerId: String): Map<String, Map<String, Any>> {
        val p = players[playerId] ?: return emptyMap()
        val maxSockets = game.definition.gearUpgrade?.maxSockets ?: 0
        val out = linkedMapOf<String, Map<String, Any>>()
        val slotList = game.definition.equipmentSlots?.takeIf { it.isNotEmpty() }?.map { EquipmentSlot(it.id) } ?: EquipmentSlot.CLASSIC
        for (slot in slotList) {
            val stack = p.equipment.getEquipped(slot) ?: continue
            val def = items[stack.itemId]
            val nextId = def?.nextTierItemId ?: 0
            val nextName = if (nextId > 0) (items[nextId]?.name ?: "") else ""
            val evolveCosts = def?.upgradeCost?.materials?.mapKeys { it.key.toString() } ?: emptyMap()
            out[slot.name] = mapOf(
                "equipped" to true,
                "slot_name" to slot.name,
                "item_id" to stack.itemId,
                "name" to (def?.name ?: "Item #${stack.itemId}"),
                "plus" to stack.plus,
                "rarity" to (stack.rolls?.rarity ?: "common"),
                "sockets" to stack.sockets.size,
                "filled_sockets" to stack.sockets.count { it > 0 },
                "max_sockets" to maxSockets,
                "next_tier_id" to nextId,
                "next_tier_name" to nextName,
                "evolve_costs" to evolveCosts,
                "evolve_gold" to (def?.upgradeCost?.gold ?: 0)
            )
        }
        for ((idx, stack) in p.inventory.slots.withIndex()) {
            if (stack == null) continue
            val def = items[stack.itemId] ?: continue
            val eqSlot = def.equipmentSlotOrNull() ?: continue
            val nextId = def.nextTierItemId ?: 0
            val nextName = if (nextId > 0) (items[nextId]?.name ?: "") else ""
            val evolveCosts = def.upgradeCost?.materials?.mapKeys { it.key.toString() } ?: emptyMap()
            out["BAG_$idx"] = mapOf(
                "equipped" to false,
                "bag_slot" to idx,
                "slot_name" to eqSlot.name,
                "item_id" to stack.itemId,
                "name" to def.name,
                "plus" to stack.plus,
                "rarity" to (stack.rolls?.rarity ?: "common"),
                "sockets" to stack.sockets.size,
                "filled_sockets" to stack.sockets.count { it > 0 },
                "max_sockets" to maxSockets,
                "next_tier_id" to nextId,
                "next_tier_name" to nextName,
                "evolve_costs" to evolveCosts,
                "evolve_gold" to (def.upgradeCost?.gold ?: 0)
            )
        }
        return out
    }

    override fun allPlayers(): List<ScriptPlayerSnapshot> =
        players.values.sortedBy { it.id }.mapNotNull { getPlayer(it.id) }

    override fun playersOnMap(mapId: Int): List<ScriptPlayerSnapshot> =
        players.values.filter { it.position.mapId == mapId }.sortedBy { it.id }.mapNotNull { getPlayer(it.id) }

    override fun npcsOnMap(mapId: Int): List<ScriptNpcSnapshot> =
        mapNpcs[mapId].orEmpty().sortedBy { it.instanceId }.mapNotNull { getNpc(mapId, it.instanceId) }

    override fun getNpc(mapId: Int, instanceId: String): ScriptNpcSnapshot? {
        val npc = mapNpcs[mapId]?.firstOrNull { it.instanceId == instanceId } ?: return null
        val npcDef = npcs[npc.npcId]
        val attrs = npcDef?.attributes?.let { baseMap ->
            game.definition.attributes.associate { it.id to (baseMap[it.id] ?: it.base) }
        } ?: emptyMap()
        return ScriptNpcSnapshot(
            instanceId = npc.instanceId,
            npcId = npc.npcId,
            name = npcDef?.name ?: "NPC #$instanceId",
            mapId = mapId,
            x = npc.tileX,
            y = npc.tileY,
            direction = npc.direction,
            vitals = npc.vitals,
            attributes = attrs,
            isAlive = npc.isAlive(game.lifeVitalId),
            targetId = npc.targetEntityId,
            threat = npc.threat,
            variant = npc.variantId
        )
    }

    override fun getMap(mapId: Int): ScriptMapSnapshot? {
        val m = maps[mapId] ?: return null
        val inst = instances[mapId]
        return ScriptMapSnapshot(
            templateId = inst?.templateMapId ?: 0,
            instanceTick = inst?.createdTick ?: 0L,
            tier = inst?.tier ?: 0,
            id = m.id,
            name = m.name,
            width = m.width,
            height = m.height,
            moral = m.moral.name
        )
    }

    override fun getItem(itemId: Int): ItemDefinition? = items[itemId]

    override fun itemCropRoles(itemId: Int): com.morgana.domain.script.ItemCropRoles {
        val crops = game.definition.farming?.crops.orEmpty()
        return com.morgana.domain.script.ItemCropRoles(
            seedOf = crops.firstOrNull { it.seedItemId == itemId }?.id,
            harvestOf = crops.firstOrNull { it.produceItemId == itemId }?.id
        )
    }

    override fun getContent(kind: String, id: Int): Any? = when (kind) {
        "action_skill" -> actionSkills[id]?.let { com.morgana.domain.script.ScriptContentTree.of(com.morgana.domain.content.ActionSkillDefinition.serializer(), it) }
        "weapon_set" -> weaponSets[id]?.let { com.morgana.domain.script.ScriptContentTree.of(com.morgana.domain.content.WeaponSetDefinition.serializer(), it) }
        else -> null
    }

    override fun getState(key: String): Map<String, String>? = scriptState[key]

    override fun getTile(mapId: Int, x: Int, y: Int): com.morgana.domain.script.ScriptTileSnapshot? {
        val cell = maps[mapId]?.getCell(x, y) ?: return null
        val catalog = com.morgana.domain.map.TilesetCatalog(tilesets.values)
        return com.morgana.domain.script.ScriptTileSnapshot.of(mapId, x, y, cell, isTileEdited(mapId, x, y), catalog::propertiesOf)
    }

    override fun isWalkable(mapId: Int, x: Int, y: Int): Boolean {
        val cell = maps[mapId]?.getCell(x, y) ?: return false
        val coord = com.morgana.domain.spatial.TileCoord(x, y)
        val open = cell.attributes.all { attr ->
            when (attr) {
                com.morgana.domain.map.TileAttribute.Blocked -> false
                is com.morgana.domain.map.TileAttribute.KeyDoor -> unlockedDoors[mapId]?.containsKey(coord) == true
                is com.morgana.domain.map.TileAttribute.ResourceNode -> mapResources[mapId]?.get(coord)?.depleted == true
                else -> true
            }
        }
        return open && !isTileBlockedByObject(mapId, x, y)
    }

    override fun findPath(mapId: Int, fromX: Int, fromY: Int, toX: Int, toY: Int, maxNodes: Int): List<com.morgana.domain.spatial.TileCoord>? {
        val map = maps[mapId] ?: return null
        val unlocked = unlockedDoors[mapId]?.keys ?: emptySet()
        val depleted = mapResources[mapId]?.filterValues { it.depleted }?.keys ?: emptySet()
        return com.morgana.domain.script.ScriptTileQueries.findPath(map, fromX, fromY, toX, toY, maxNodes) { from, to, direction ->
            map.canTraverse(from, to, direction, isNpc = false, unlockedDoors = unlocked, depletedResources = depleted) &&
                !isTileBlockedByObject(mapId, to.x, to.y)
        }
    }

    override fun findPathEx(
        mapId: Int, fromX: Int, fromY: Int, toX: Int, toY: Int,
        maxNodes: Int, diagonal: Boolean, ignoreEntities: Boolean, ignoreObjects: Boolean, stopDistance: Int,
        maxClimb: Int, maxDrop: Int, useTerrainCost: Boolean, terrainCosts: Map<String, Int>
    ): List<com.morgana.domain.spatial.TileCoord>? {
        val res = this@buildScriptWorldView.findTilePath(
            mapId,
            com.morgana.domain.spatial.TileCoord(fromX, fromY),
            com.morgana.domain.spatial.TileCoord(toX, toY),
            maxNodes = maxNodes,
            allowDiagonal = diagonal,
            stopDistance = stopDistance,
            ignoreEntities = ignoreEntities,
            ignoreObjects = ignoreObjects,
            maxClimb = maxClimb,
            maxDrop = maxDrop,
            useTerrainCost = useTerrainCost,
            terrainCosts = terrainCosts
        )
        return if (res.reachedGoal && res.path.isNotEmpty()) res.path.drop(1) else null
    }

    override fun reachableTiles(
        mapId: Int, fromX: Int, fromY: Int, maxSteps: Int,
        allowDiagonal: Boolean, ignoreEntities: Boolean, ignoreObjects: Boolean,
        maxClimb: Int, maxDrop: Int, useTerrainCost: Boolean, terrainCosts: Map<String, Int>
    ): Map<com.morgana.domain.spatial.TileCoord, Int> =
        this@buildScriptWorldView.reachableTilesFor(
            mapId, com.morgana.domain.spatial.TileCoord(fromX, fromY), maxSteps,
            allowDiagonal, ignoreEntities, ignoreObjects, maxClimb, maxDrop, useTerrainCost, terrainCosts
        )

    override fun flowStep(
        mapId: Int, fromX: Int, fromY: Int, goals: List<com.morgana.domain.spatial.TileCoord>, maxRange: Int
    ): Pair<com.morgana.domain.spatial.Direction, Int>? {
        val field = this@buildScriptWorldView.flowFieldFor(mapId, goals, maxRange) ?: return null
        val here = com.morgana.domain.spatial.TileCoord(fromX, fromY)
        val dir = field.stepFrom(here) ?: return null
        return dir to field.distanceFrom(here)
    }

    override fun lineOfSight(mapId: Int, x0: Int, y0: Int, x1: Int, y1: Int): Boolean {
        val map = maps[mapId] ?: return false
        return com.morgana.domain.script.ScriptTileQueries.lineOfSight(map, x0, y0, x1, y1) { x, y ->
            map.getCell(x, y)?.isBlocked == true || isTileBlockedByObject(mapId, x, y)
        }
    }

    override fun raycast(mapId: Int, x0: Int, y0: Int, x1: Int, y1: Int, maxSteps: Int): com.morgana.domain.spatial.RaycastHit? {
        val map = maps[mapId] ?: return null
        return com.morgana.domain.spatial.GridVisibility.raycast(map.width, map.height, x0, y0, x1, y1, maxSteps) { x, y ->
            map.getCell(x, y)?.isBlocked == true || isTileBlockedByObject(mapId, x, y)
        }
    }

    override fun visibleTiles(
        mapId: Int, x: Int, y: Int, radius: Int,
        facing: com.morgana.domain.spatial.Direction?, coneHalfAngleDeg: Int
    ): List<com.morgana.domain.spatial.TileCoord> {
        val map = maps[mapId] ?: return emptyList()
        return com.morgana.domain.spatial.GridVisibility.visibleTiles(
            map.width, map.height, x, y, radius,
            isOpaque = { ox, oy -> map.getCell(ox, oy)?.isBlocked == true || isTileBlockedByObject(mapId, ox, oy) },
            facing = facing,
            coneHalfAngleDeg = coneHalfAngleDeg
        )
    }

    override fun stateKeys(prefix: String): List<String> =
        scriptState.tailMap(prefix, true).keys.takeWhile { it.startsWith(prefix) }.toList()

    override fun getWorldText(key: String): String? = worldStringVariables[key]

    override fun friendship(playerId: String, npcId: Int): com.morgana.domain.script.ScriptFriendship? =
        com.morgana.domain.systems.RelationshipSystem.view(this@buildScriptWorldView, playerId, npcId)?.let {
            com.morgana.domain.script.ScriptFriendship(
                it.npcId, it.points, it.hearts, it.maxHearts, it.pointsPerHeart, it.talkedToday, it.giftsToday, it.giftsThisWeek,
                it.giftRefusal, it.birthdayToday
            )
        }

    override fun giftPreview(playerId: String, npcId: Int, itemId: Int): com.morgana.domain.script.ScriptGiftPreview =
        com.morgana.domain.systems.RelationshipSystem.previewGift(this@buildScriptWorldView, playerId, npcId, itemId).let {
            com.morgana.domain.script.ScriptGiftPreview(it.allowed, it.reason, it.taste.name.lowercase(), it.points, it.birthday, it.heartsBefore, it.heartsAfter)
        }

    override fun worldFlag(id: String): Boolean? =
        if (com.morgana.domain.systems.WorldFlagSystem.rules(this@buildScriptWorldView)?.flag(id) == null) null else com.morgana.domain.systems.WorldFlagSystem.isSet(this@buildScriptWorldView, id)

    override fun npcSchedule(npcId: Int): com.morgana.domain.script.ScriptNpcSchedule? {
        if (!systemOn(OptionalModule.NPC_SCHEDULES.configKey)) return null
        val stop = com.morgana.domain.systems.NpcScheduleSystem.currentStop(this@buildScriptWorldView, npcId) ?: return null
        val at = com.morgana.domain.systems.NpcScheduleSystem.find(this@buildScriptWorldView, npcId)
        return com.morgana.domain.script.ScriptNpcSchedule(npcId, stop.at, stop.mapId, stop.x, stop.y, at?.instanceId, at?.mapId, at?.tileX, at?.tileY)
    }

    override fun worldTextKeys(prefix: String): List<String> = worldStringVariables.keys.filter { it.startsWith(prefix) }.sorted()

    override fun getSpell(spellId: Int): SpellDefinition? = spells[spellId]

    override fun getEntitiesInRange(mapId: Int, x: Int, y: Int, radius: Int): List<ScriptEntitySnapshot> {
        val list = mutableListOf<ScriptEntitySnapshot>()
        players.values.filter { it.position.mapId == mapId && abs(it.position.tileX - x) <= radius && abs(it.position.tileY - y) <= radius }.forEach {
            list.add(ScriptEntitySnapshot(isPlayer = true, id = it.id, mapId = mapId, x = it.position.tileX, y = it.position.tileY, name = it.name))
        }
            mapNpcs[mapId]?.filter { it.isAlive(game.lifeVitalId) && abs(it.tileX - x) <= radius && abs(it.tileY - y) <= radius }?.forEach {
                list.add(ScriptEntitySnapshot(isPlayer = false, id = it.instanceId, mapId = mapId, x = it.tileX, y = it.tileY, name = npcs[it.npcId]?.name ?: "NPC"))
            }
            return list
        }

        override fun homeOf(ownerId: String): com.morgana.domain.script.ScriptHomeSnapshot? {
            val home = homes[ownerId] ?: return null
            val cap = game.definition.housing?.tier(home.tier)?.maxObjects ?: 0
            return com.morgana.domain.script.ScriptHomeSnapshot(
                ownerId = home.ownerId,
                tier = home.tier,
                access = home.access.name,
                invitedIds = home.invitedIds.sorted(),
                objectCount = home.objects.size,
                maxObjects = cap
            )
        }

        override fun homeOwnerOnMap(mapId: Int): String? = com.morgana.domain.systems.HousingSystem.homeOwnerOf(this@buildScriptWorldView, mapId)

        override fun claimAllows(ownerId: String, targetId: String): Boolean =
            ownerId == targetId || com.morgana.domain.systems.TerritorySystem.isAllowedByOwner(this@buildScriptWorldView, ownerId, targetId)

        override fun weatherAt(mapId: Int): Pair<String, Float> {
            val (type, intensity) = effectiveWeatherAt(mapId)
            return type.name to intensity
        }

        override fun regionsAt(mapId: Int, x: Int, y: Int): List<String> =
            maps[mapId]?.regionsAt(x, y)?.map { it.id }.orEmpty()

        override fun playerInRegion(playerId: String, regionId: String): Boolean {
            val p = players[playerId] ?: return false
            val r = maps[p.position.mapId]?.regionById(regionId) ?: return false
            return r.contains(p.position.tileX, p.position.tileY)
        }

        override fun turnState(mapId: Int): com.morgana.domain.game.TurnState? = turnStates[mapId]
        override fun swarmCount(mapId: Int, kind: String?): Int = this@buildScriptWorldView.swarmCount(mapId, kind)
        override fun physicsState(entityId: String): KinematicBody? = kinematicBodyOf(entityId)
    }

data class EventTraceEntry(
    val tick: Long,
    val eventId: Int,
    val eventName: String,
    val playerId: String,
    val trigger: String,
    val pageChosen: Int,
    val conditionChecks: List<String> = emptyList(),
    val commandsRun: List<String> = emptyList()
)

/**
 * Reversible snapshot of mutable simulation state captured by [WorldSimulation.captureSnapshot].
 */
data class WorldSnapshot(
    val currentTick: Long,
    val worldEpochTicks: Long,
    val entitySeq: Long,
    val worldSwitches: Map<String, Boolean>,
    val worldVariables: Map<String, Int>,
    val worldStringVariables: Map<String, String>,
    val mapWeatherOverrides: Map<Int, com.morgana.domain.map.WeatherType>,
    val players: Map<String, CharacterState>,
    val worldObjects: List<com.morgana.domain.entity.WorldObject>,
    val mapNpcs: Map<Int, List<MapNpcInstance>>,
    val mapGroundItems: Map<Int, List<MapGroundItem>>
)

/**
 * Records the tile where a player opened a crafting station. A recipe that needs a station is craftable only
 * while the player is still standing on that tile (moving away or logging out invalidates it).
 */
data class CraftingAnchor(
    val stationType: com.morgana.domain.content.CraftingStationType,
    val mapId: Int,
    val tileX: Int,
    val tileY: Int
)
