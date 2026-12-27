package com.morgana.domain.sim

import com.morgana.domain.event.EventTriggerType
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.MovementMode
import com.morgana.domain.spatial.TileCoord
import com.morgana.domain.spatial.WorldPosition

/**
 * Player movement: grid / sub-tile stepping, collision, tile attributes, warps and map-border crossing.
 *
 * Implemented as internal extension functions over [WorldSimulation] state;
 * the public API is exposed by thin delegating methods on [WorldSimulation].
 */

private const val SUB_TILE_BOX_LEFT = 0.32f
private const val SUB_TILE_BOX_RIGHT = 0.68f
private const val SUB_TILE_BOX_TOP = 0.42f
private const val SUB_TILE_BOX_BOTTOM = 0.78f

internal fun WorldSimulation.movePlayerImpl(
    characterId: String,
    direction: Direction,
    mode: MovementMode = MovementMode.GRID_LOCKED,
    deltaPixelsX: Float = 0f,
    deltaPixelsY: Float = 0f
): List<WorldSimulationEvent> {
    var player = players[characterId] ?: return emptyList()
    if (!player.isAlive(game.lifeVitalId) && !player.isGhost) return emptyList()
    if (player.statusEffects.any { it.preventsMovement }) return emptyList()
    if (actionBlocked(characterId, PlayerActivity.MOVE)) return emptyList()

    val out = mutableListOf<WorldSimulationEvent>()
    if (player.isCasting) {
        val interruptedSpellId = player.castingSpellId ?: 0
        player = player.copy(
            castingSpellId = null,
            castFinishTick = 0L,
            castTotalTicks = 0,
            castTargetEntityId = null,
            castTargetTileX = 0,
            castTargetTileY = 0
        )
        players[characterId] = player
        out.add(WorldSimulationEvent.SpellCastInterrupted(characterId, interruptedSpellId, player.position.mapId, "moved"))
        out.add(WorldSimulationEvent.CharacterUpdated(player))
    }

    val currentMap = maps[player.position.mapId] ?: return out
    if (activePhysics()?.mode == com.morgana.domain.game.PhysicsMode.SIDE_VIEW) {
        val ix = when {
            deltaPixelsX != 0f -> deltaPixelsX.coerceIn(-1f, 1f)
            else -> direction.dx.toFloat()
        }
        val iy = when {
            deltaPixelsY != 0f -> deltaPixelsY.coerceIn(-1f, 1f)
            else -> direction.dy.toFloat()
        }
        setKinematicInput(characterId, ix, iy)
        val facing = when {
            ix < -0.1f -> Direction.LEFT
            ix > 0.1f -> Direction.RIGHT
            else -> player.position.direction
        }
        val updated = player.copy(position = player.position.copy(direction = facing), lastMoveTick = currentTick)
        players[characterId] = updated
        if (facing != player.position.direction) {
            out.add(WorldSimulationEvent.CharacterUpdated(updated))
        }
        return out
    }
    // Authoritative rate limit: a too-fast move is dropped and the client is resynced to its true position.
    if (MovementRules.isTooSoon(player.lastMoveTick, currentTick, mode, game.definition.tickRateHz)) {
        return if (out.isNotEmpty()) out else listOf(WorldSimulationEvent.CharacterUpdated(player))
    }

    var sprintDrainVitalId: String? = null
    var targetCoord: TileCoord
    var newPosCandidate: WorldPosition
    var clampedDxVal = 0f
    var clampedDyVal = 0f

    if (mode == MovementMode.SUB_TILE && (deltaPixelsX != 0f || deltaPixelsY != 0f)) {
        val sprintRules = game.definition.sprint?.takeIf { it.enabled }
        val hasStamina = sprintRules == null || (player.vitals[sprintRules.staminaVitalId]?.cur ?: 0) > 0
        val eqMovePct = com.morgana.domain.game.EquipmentPassiveBonuses.resolve(player, game.definition, items).moveSpeedPercent
        val (clampedDx, clampedDy, sprinting) = MovementRules.limitStep(deltaPixelsX, deltaPixelsY, sprintRules?.speedPercent, hasStamina, player.equipment.mountSpeedPercent(items).let { mount -> com.morgana.domain.game.ClassPassive.scale(mount, game.definition.passiveOf(player.classId).moveSpeedPercent + eqMovePct) }, game.definition.tickRateHz)
        clampedDxVal = clampedDx
        clampedDyVal = clampedDy
        if (sprinting && sprintRules != null && currentTick % sprintRules.stepsPerStamina == 0L) sprintDrainVitalId = sprintRules.staminaVitalId
        val nextPx = player.position.pixelX + clampedDx
        val nextPy = player.position.pixelY + clampedDy
        val tileSize = currentMap.tileSize
        val nextTileX = kotlin.math.floor((nextPx + tileSize * 0.5f) / tileSize).toInt()
        val nextTileY = kotlin.math.floor((nextPy + tileSize * 0.5f) / tileSize).toInt()
        targetCoord = TileCoord(nextTileX, nextTileY)
        newPosCandidate = player.position.copy(
            tileX = nextTileX,
            tileY = nextTileY,
            pixelX = nextPx,
            pixelY = nextPy,
            direction = direction
        )
    } else {
        targetCoord = player.position.tileCoord.step(direction)
        newPosCandidate = player.position.withTile(
            newTileX = targetCoord.x,
            newTileY = targetCoord.y,
            tileSize = currentMap.tileSize,
            newDirection = direction
        )
    }

    // 1a. The seamless world: stepping off a placed map lands on whichever map covers that world tile, keeping the sub-tile position.
    if (!currentMap.isInBounds(targetCoord) && layout.isPlaced(currentMap.id)) {
        val crossing = layout.crossing(currentMap, targetCoord.x, targetCoord.y) ?: return emptyList()
        val dest = crossing.map
        val destCoord = TileCoord(crossing.tileX, crossing.tileY)
        if (dest.getCell(destCoord)?.isBlocked == true) return emptyList()
        if (mapNpcs[dest.id]?.any { it.isAlive && it.ownerId == null && it.tileX == destCoord.x && it.tileY == destCoord.y } == true) return emptyList()
        val position = if (mode == MovementMode.SUB_TILE) {
            player.position.copy(
                mapId = dest.id, tileX = destCoord.x, tileY = destCoord.y, direction = direction,
                pixelX = newPosCandidate.pixelX + crossing.shiftTilesX * dest.tileSize,
                pixelY = newPosCandidate.pixelY + crossing.shiftTilesY * dest.tileSize
            )
        } else {
            WorldPosition.fromTile(dest.id, destCoord.x, destCoord.y, direction, dest.tileSize)
        }
        val movedPlayer = player.copy(
            position = if (dest.supportsZLevel(destCoord, position.zLevel)) position else position.copy(zLevel = 0),
            movementMode = mode,
            lastMoveTick = currentTick
        )
        players[characterId] = movedPlayer
        out.add(WorldSimulationEvent.PlayerMoved(movedPlayer, currentMap.id, dest.id))
        out.add(WorldSimulationEvent.CharacterUpdated(movedPlayer))
        checkQuestVisitMap(movedPlayer, dest.id, out)
        fireMapEntryEvents(characterId, out)
        return out
    }

    // 1. Check seamless N/S/E/W map border crossing
    if (!currentMap.isInBounds(targetCoord)) {
        val borderDirection = when {
            targetCoord.y < 0 -> Direction.UP
            targetCoord.y >= currentMap.height -> Direction.DOWN
            targetCoord.x < 0 -> Direction.LEFT
            targetCoord.x >= currentMap.width -> Direction.RIGHT
            else -> direction.primaryCardinal()
        }
        val neighborMapId = currentMap.neighbors.neighborFor(borderDirection)
        val neighborMap = maps[neighborMapId]
        if (neighborMap != null) {
            val destX = when (borderDirection) {
                Direction.LEFT -> neighborMap.width - 1
                Direction.RIGHT -> 0
                else -> targetCoord.x.coerceIn(0, neighborMap.width - 1)
            }
            val destY = when (borderDirection) {
                Direction.UP -> neighborMap.height - 1
                Direction.DOWN -> 0
                else -> targetCoord.y.coerceIn(0, neighborMap.height - 1)
            }
            val destCoord = TileCoord(destX, destY)
            if (neighborMap.getCell(destCoord)?.isBlocked != true) {
                val movedPlayer = player.copy(
                    position = WorldPosition.fromTile(
                        mapId = neighborMap.id,
                        tileX = destX,
                        tileY = destY,
                        direction = direction,
                        tileSize = neighborMap.tileSize
                    ),
                    movementMode = mode,
                    lastMoveTick = currentTick
                )
                players[characterId] = movedPlayer
                out.add(WorldSimulationEvent.PlayerMoved(movedPlayer, currentMap.id, neighborMap.id))
                out.add(WorldSimulationEvent.CharacterUpdated(movedPlayer))
                checkQuestVisitMap(movedPlayer, neighborMap.id, out)
                fireMapEntryEvents(characterId, out)
                return out
            }
        }
        return emptyList()
    }

    // 2. Check traversal invariants on current map
    val zLevelsOn = modules.isEnabled(OptionalModule.Z_LEVELS)
    val unlocked = unlockedDoors[currentMap.id]?.keys ?: emptySet()
    val depleted = mapResources[currentMap.id]?.filterValues { it.depleted }?.keys ?: emptySet()
    // A free-moving character may face elsewhere than it walks (twin-stick aim): what it can step through depends on the walk.
    var moveStepDirection = (if (mode == MovementMode.SUB_TILE) stepDirection(clampedDxVal, clampedDyVal) else null) ?: direction
    if (mode == MovementMode.SUB_TILE && !(player.isFlying && mayFlyOver(currentMap))) {
        val ts = currentMap.tileSize.toFloat()
        val px = newPosCandidate.pixelX
        val py = newPosCandidate.pixelY
        val zLv = player.position.zLevel
        val from = player.position.tileCoord
        fun cellBlocked(cx: Int, cy: Int): Boolean {
            val toCoord = TileCoord(cx, cy)
            if (toCoord == from) return false
            return !currentMap.canTraverse(
                from = from,
                to = toCoord,
                direction = direction,
                isNpc = false,
                unlockedDoors = unlocked,
                depletedResources = depleted,
                zLevel = zLv,
                zLevelsEnabled = zLevelsOn
            )
        }
        val curPx = player.position.pixelX
        val curPy = player.position.pixelY
        val curLx = kotlin.math.floor((curPx + ts * SUB_TILE_BOX_LEFT) / ts).toInt()
        val curRx = kotlin.math.floor((curPx + ts * SUB_TILE_BOX_RIGHT) / ts).toInt()
        val curTy = kotlin.math.floor((curPy + ts * SUB_TILE_BOX_TOP) / ts).toInt()
        val curBy = kotlin.math.floor((curPy + ts * SUB_TILE_BOX_BOTTOM) / ts).toInt()
        val curCenterX = curPx + ts * 0.5f
        val curCenterY = curPy + ts * 0.5f
        fun boxBlocked(candPx: Float, candPy: Float): Boolean {
            val lx = kotlin.math.floor((candPx + ts * SUB_TILE_BOX_LEFT) / ts).toInt()
            val rx = kotlin.math.floor((candPx + ts * SUB_TILE_BOX_RIGHT) / ts).toInt()
            val ty = kotlin.math.floor((candPy + ts * SUB_TILE_BOX_TOP) / ts).toInt()
            val by = kotlin.math.floor((candPy + ts * SUB_TILE_BOX_BOTTOM) / ts).toInt()
            val candCenterX = candPx + ts * 0.5f
            val candCenterY = candPy + ts * 0.5f
            fun cornerBlockedForStep(cx: Int, cy: Int): Boolean {
                if (!cellBlocked(cx, cy)) return false
                // Anti-trap safeguard: if already overlapping this blocked corner, allow stepping strictly away from it.
                val alreadyOverlapping = cx in curLx..curRx && cy in curTy..curBy
                if (alreadyOverlapping) {
                    val cellCenterX = (cx + 0.5f) * ts
                    val cellCenterY = (cy + 0.5f) * ts
                    val curDist = kotlin.math.hypot(curCenterX - cellCenterX, curCenterY - cellCenterY)
                    val candDist = kotlin.math.hypot(candCenterX - cellCenterX, candCenterY - cellCenterY)
                    if (candDist > curDist + 0.01f) return false
                }
                return true
            }
            return cornerBlockedForStep(lx, ty) || cornerBlockedForStep(rx, ty) ||
                cornerBlockedForStep(lx, by) || cornerBlockedForStep(rx, by)
        }
        if (boxBlocked(px, py)) {
            if (deltaPixelsX != 0f && deltaPixelsY != 0f) {
                val horizontal = movePlayerImpl(characterId, if (deltaPixelsX < 0f) Direction.LEFT else Direction.RIGHT, mode, deltaPixelsX, 0f)
                if (players[characterId]?.lastMoveTick == currentTick) return out + horizontal
                val vertical = movePlayerImpl(characterId, if (deltaPixelsY < 0f) Direction.UP else Direction.DOWN, mode, 0f, deltaPixelsY)
                return out + vertical
            }
            val lx = kotlin.math.floor((px + ts * SUB_TILE_BOX_LEFT) / ts).toInt()
            val rx = kotlin.math.floor((px + ts * SUB_TILE_BOX_RIGHT) / ts).toInt()
            val ty = kotlin.math.floor((py + ts * SUB_TILE_BOX_TOP) / ts).toInt()
            val by = kotlin.math.floor((py + ts * SUB_TILE_BOX_BOTTOM) / ts).toInt()
            var nudgeDx = 0f
            var nudgeDy = 0f
            if (deltaPixelsX == 0f && clampedDyVal != 0f) {
                val leadY = if (clampedDyVal < 0f) ty else by
                val leftBlocked = cellBlocked(lx, leadY)
                val rightBlocked = cellBlocked(rx, leadY)
                if (lx != rx && leftBlocked != rightBlocked) {
                    val stepMag = kotlin.math.abs(clampedDyVal)
                    nudgeDx = if (leftBlocked) {
                        val needed = rx * ts - (px + ts * SUB_TILE_BOX_LEFT) + 0.25f
                        kotlin.math.min(stepMag, kotlin.math.max(0.5f, needed))
                    } else {
                        val needed = (px + ts * SUB_TILE_BOX_RIGHT) - rx * ts + 0.25f
                        -kotlin.math.min(stepMag, kotlin.math.max(0.5f, needed))
                    }
                }
            } else if (deltaPixelsY == 0f && clampedDxVal != 0f) {
                val leadX = if (clampedDxVal < 0f) lx else rx
                val topBlocked = cellBlocked(leadX, ty)
                val botBlocked = cellBlocked(leadX, by)
                if (ty != by && topBlocked != botBlocked) {
                    val stepMag = kotlin.math.abs(clampedDxVal)
                    nudgeDy = if (topBlocked) {
                        val needed = by * ts - (py + ts * SUB_TILE_BOX_TOP) + 0.25f
                        kotlin.math.min(stepMag, kotlin.math.max(0.5f, needed))
                    } else {
                        val needed = (py + ts * SUB_TILE_BOX_BOTTOM) - by * ts + 0.25f
                        -kotlin.math.min(stepMag, kotlin.math.max(0.5f, needed))
                    }
                }
            }
            var nudged = false
            if (nudgeDx != 0f || nudgeDy != 0f) {
                val nudgedPx = player.position.pixelX + nudgeDx
                val nudgedPy = player.position.pixelY + nudgeDy
                val nudgedTileX = kotlin.math.floor((nudgedPx + ts * 0.5f) / ts).toInt()
                val nudgedTileY = kotlin.math.floor((nudgedPy + ts * 0.5f) / ts).toInt()
                val nudgedCoord = TileCoord(nudgedTileX, nudgedTileY)
                val nudgeDir = when {
                    nudgeDx < 0f -> Direction.LEFT
                    nudgeDx > 0f -> Direction.RIGHT
                    nudgeDy < 0f -> Direction.UP
                    else -> Direction.DOWN
                }
                val nudgeNpcBlocked = nudgedCoord != from && (
                    (mapNpcs[currentMap.id]?.any {
                        it.isAlive && it.ownerId == null && npcOccupiesTile(it, nudgedCoord.x, nudgedCoord.y) &&
                            (!zLevelsOn || zLv == 0)
                    } ?: false) || isTileBlockedByObject(currentMap.id, nudgedCoord.x, nudgedCoord.y)
                )
                val nudgeTravOk = nudgedCoord == from || currentMap.canTraverse(
                    from = from,
                    to = nudgedCoord,
                    direction = nudgeDir,
                    isNpc = false,
                    unlockedDoors = unlocked,
                    depletedResources = depleted,
                    zLevel = zLv,
                    zLevelsEnabled = zLevelsOn
                )
                if (currentMap.isInBounds(nudgedCoord) && !boxBlocked(nudgedPx, nudgedPy) && nudgeTravOk && !nudgeNpcBlocked) {
                    targetCoord = nudgedCoord
                    moveStepDirection = nudgeDir
                    newPosCandidate = player.position.copy(
                        tileX = nudgedTileX,
                        tileY = nudgedTileY,
                        pixelX = nudgedPx,
                        pixelY = nudgedPy,
                        direction = direction
                    )
                    nudged = true
                }
            }
            if (!nudged) {
                val turned = player.copy(position = player.position.copy(direction = direction))
                players[characterId] = turned
                out.add(WorldSimulationEvent.CharacterUpdated(turned))
                return out
            }
        }
    }
    if (targetCoord != player.position.tileCoord) {
        val npcAtTarget = (mapNpcs[currentMap.id]?.any {
            it.isAlive && it.ownerId == null && npcOccupiesTile(it, targetCoord.x, targetCoord.y) &&
                (!zLevelsOn || player.position.zLevel == 0)
        } ?: false) || isTileBlockedByObject(currentMap.id, targetCoord.x, targetCoord.y)
        val isDiagonalStep = targetCoord.x != player.position.tileCoord.x && targetCoord.y != player.position.tileCoord.y
        val traversable = if (player.isFlying && mayFlyOver(currentMap)) {
            currentMap.isInBounds(targetCoord)
        } else {
            val from = player.position.tileCoord
            val directOk = currentMap.canTraverse(
                from = from,
                to = targetCoord,
                direction = moveStepDirection,
                isNpc = false,
                unlockedDoors = unlocked,
                depletedResources = depleted,
                zLevel = player.position.zLevel,
                zLevelsEnabled = zLevelsOn
            )
            if (!directOk || !isDiagonalStep) {
                directOk
            } else {
                val horizDir = if (targetCoord.x > from.x) Direction.RIGHT else Direction.LEFT
                val vertDir = if (targetCoord.y > from.y) Direction.DOWN else Direction.UP
                val cornerXOk = currentMap.canTraverse(
                    from = from,
                    to = TileCoord(targetCoord.x, from.y),
                    direction = horizDir,
                    isNpc = false,
                    unlockedDoors = unlocked,
                    depletedResources = depleted,
                    zLevel = player.position.zLevel,
                    zLevelsEnabled = zLevelsOn
                )
                val cornerYOk = currentMap.canTraverse(
                    from = from,
                    to = TileCoord(from.x, targetCoord.y),
                    direction = vertDir,
                    isNpc = false,
                    unlockedDoors = unlocked,
                    depletedResources = depleted,
                    zLevel = player.position.zLevel,
                    zLevelsEnabled = zLevelsOn
                )
                cornerXOk && cornerYOk
            }
        }
        // Free pixel movement: a blocked diagonal step slides along whichever single axis is open.
        if ((!traversable || npcAtTarget) && mode == MovementMode.SUB_TILE && deltaPixelsX != 0f && deltaPixelsY != 0f) {
            val horizontal = movePlayerImpl(characterId, if (deltaPixelsX < 0f) Direction.LEFT else Direction.RIGHT, mode, deltaPixelsX, 0f)
            if (players[characterId]?.lastMoveTick == currentTick) return out + horizontal
            val vertical = movePlayerImpl(characterId, if (deltaPixelsY < 0f) Direction.UP else Direction.DOWN, mode, 0f, deltaPixelsY)
            return out + vertical
        }
        if (!traversable) {
            // Still update facing direction if blocked
            val turned = player.copy(position = player.position.copy(direction = direction))
            players[characterId] = turned
            out.add(WorldSimulationEvent.CharacterUpdated(turned))
            return out
        }

        // Check live NPC collision
        if (npcAtTarget) {
            val turned = player.copy(position = player.position.copy(direction = direction))
            players[characterId] = turned
            out.add(WorldSimulationEvent.CharacterUpdated(turned))
            return out
        }
    }

    var updatedPlayer = player.copy(
        position = newPosCandidate,
        movementMode = mode,
        lastMoveTick = currentTick
    )
    sprintDrainVitalId?.let { id ->
        val vital = updatedPlayer.vitals[id]
        if (vital != null && vital.cur > 0) updatedPlayer = updatedPlayer.copy(vitals = updatedPlayer.vitals + (id to vital.copy(cur = vital.cur - 1)))
    }
    var oldMapId = currentMap.id

    // 3. Evaluate destination tile attributes (Warp, Slide, Shop, Bank): each kind once, a warp first, in the tile's attribute order otherwise.
    val destCell = currentMap.getCell(targetCoord)
    val destAttrs = destCell?.attributes.orEmpty()
    val destWarp = destCell?.find<TileAttribute.Warp>()
    for (destAttr in if (destWarp != null) listOf(destWarp) else destAttrs.distinctBy { it::class }) when (destAttr) {
        is TileAttribute.Warp -> {
            val warped = warpedPlayer(updatedPlayer, destAttr.targetMapId, destAttr.targetX, destAttr.targetY, destAttr.targetDirection ?: direction, out)
            if (warped != null) {
                updatedPlayer = warped
                val destMapId = warped.position.mapId
                players[characterId] = updatedPlayer
    if (updatedPlayer.position.mapId == currentMap.id &&
        (updatedPlayer.position.tileX != player.position.tileX || updatedPlayer.position.tileY != player.position.tileY)
    ) {
        fireRegionEvents(
            characterId,
            currentMap.id,
            player.position.tileX,
            player.position.tileY,
            updatedPlayer.position.tileX,
            updatedPlayer.position.tileY,
            out
        )
    }
                out.add(WorldSimulationEvent.PlayerMoved(updatedPlayer, oldMapId, destMapId))
                out.add(WorldSimulationEvent.CharacterUpdated(updatedPlayer))
                checkQuestVisitMap(updatedPlayer, destMapId, out)
                fireMapEntryEvents(characterId, out)
                return out
            }
        }
        is TileAttribute.Slide -> {
            val slideCoord = targetCoord.step(destAttr.direction)
            if (currentMap.isInBounds(slideCoord) && currentMap.getCell(slideCoord)?.isBlocked != true) {
                updatedPlayer = updatedPlayer.copy(
                    position = WorldPosition.fromTile(
                        mapId = currentMap.id,
                        tileX = slideCoord.x,
                        tileY = slideCoord.y,
                        direction = destAttr.direction,
                        tileSize = currentMap.tileSize,
                        zLevel = updatedPlayer.position.zLevel
                    )
                )
            }
        }
        is TileAttribute.ZGateway -> {
            if (modules.isEnabled(OptionalModule.Z_LEVELS) && (destAttr.direction == null || destAttr.direction == direction)) {
                updatedPlayer = updatedPlayer.copy(
                    position = updatedPlayer.position.copy(zLevel = destAttr.targetZ.coerceIn(0, 3))
                )
            }
        }
        is TileAttribute.ShopTile -> {
            // The player is stored just below, so record the shop session at the tile they are stepping onto.
            shopSessions[characterId] = ShopSession(destAttr.shopId, updatedPlayer.position.mapId, updatedPlayer.position.tileX, updatedPlayer.position.tileY)
            out.add(
                WorldSimulationEvent.OpenUiRequested(
                    characterId = characterId,
                    windowType = "SHOP",
                    shopId = destAttr.shopId
                )
            )
        }
        is TileAttribute.BankTile -> {
            out.add(
                WorldSimulationEvent.OpenUiRequested(
                    characterId = characterId,
                    windowType = "BANK"
                )
            )
        }
        else -> {}
    }

    // A raised character on a tile with nothing under them at that height (off the side of a bridge or dais) drops to the ground.
    if (updatedPlayer.position.zLevel > 0 && !currentMap.supportsZLevel(updatedPlayer.position.tileCoord, updatedPlayer.position.zLevel)) {
        updatedPlayer = updatedPlayer.copy(position = updatedPlayer.position.copy(zLevel = 0))
    }
    players[characterId] = updatedPlayer
    if (updatedPlayer.position.mapId == currentMap.id &&
        (updatedPlayer.position.tileX != player.position.tileX || updatedPlayer.position.tileY != player.position.tileY)
    ) {
        fireRegionEvents(
            characterId,
            currentMap.id,
            player.position.tileX,
            player.position.tileY,
            updatedPlayer.position.tileX,
            updatedPlayer.position.tileY,
            out
        )
    }
    out.add(WorldSimulationEvent.PlayerMoved(updatedPlayer, oldMapId, updatedPlayer.position.mapId))
    out.add(WorldSimulationEvent.CharacterUpdated(updatedPlayer))

    // 4. Trigger PLAYER_TOUCH events on the destination tile
    val touchEvent = events.values.firstOrNull {
        it.mapId == contentMapId(updatedPlayer.position.mapId) &&
            it.tileX == updatedPlayer.position.tileX &&
            it.tileY == updatedPlayer.position.tileY
    }
    if (touchEvent != null) {
        val activePage = resolveActiveEventPage(updatedPlayer, touchEvent)
        if (activePage != null && activePage.trigger == EventTriggerType.PLAYER_TOUCH) {
            executeEventCommands(updatedPlayer.id, touchEvent.id, activePage.commands, out)
        }
    }

    // 5. Tell the systems that listen for steps (Lua `register.on_enter_tile`), unless an event has since moved the player off this map.
    val afterStep = players[characterId]
    if (afterStep != null && afterStep.position.mapId == oldMapId && afterStep.position.tileCoord != player.position.tileCoord) {
        for (observer in tileEntryObservers) observer.onEnterTile(this, afterStep, out)
        if (commonEvents.values.any { it.trigger == com.morgana.domain.event.CommonEventTrigger.ON_ENTER_TILE }) {
            val cell = maps[afterStep.position.mapId]?.getCell(afterStep.position.tileCoord)
            val tags = cell?.layers?.values?.flatMap { tilesets[it.tilesetId]?.propertiesAt(it.srcTileX, it.srcTileY)?.tags.orEmpty() }?.toSet().orEmpty()
            fireCommonEvents(afterStep.id, com.morgana.domain.event.CommonEventTrigger.ON_ENTER_TILE, out) { f ->
                f == afterStep.position.mapId.toString() || f in tags
            }
        }
    }

    return out
}

/** The direction of a sub-tile step, with the client's own threshold for calling it diagonal; null when it does not move. */
internal fun stepDirection(dx: Float, dy: Float): Direction? {
    val len = kotlin.math.hypot(dx, dy)
    if (len < 1e-4f) return null
    fun axis(v: Float): Int = if (v / len > 0.25f) 1 else if (v / len < -0.25f) -1 else 0
    return Direction.fromDelta(axis(dx), axis(dy))
}
