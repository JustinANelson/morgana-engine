package com.morgana.domain.script

import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapLayer
import com.morgana.domain.map.ResolvedTileProperties
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.map.TilePlacement
import com.morgana.domain.map.VitalType
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.TileCoord

/**
 * One map tile as a script sees it (`world.get_tile`): the placements on each layer, the cell's attribute (and [extraAttributes]), and what the
 * tileset documents say about its tiles ([tags] gathered from every layer; [material] and [blocks] as the top-most tile
 * that says gives them). [edited] is true when a script has changed the tile since the map was loaded.
 */
data class ScriptTileSnapshot(
    val mapId: Int,
    val x: Int,
    val y: Int,
    val layers: Map<MapLayer, TilePlacement>,
    val attribute: TileAttribute,
    val tags: Set<String> = emptySet(),
    val material: String = "",
    val blocks: Boolean = false,
    val edited: Boolean = false,
    val extraAttributes: List<TileAttribute> = emptyList()
) {
    companion object {
        /** The snapshot of [cell], with tileset properties from [propertiesOf] (null when a tile's tileset has no document). */
        fun of(
            mapId: Int, x: Int, y: Int, cell: MapCell, edited: Boolean,
            propertiesOf: (TilePlacement) -> ResolvedTileProperties?
        ): ScriptTileSnapshot {
            val tags = sortedSetOf<String>()
            var material = ""
            var blocks = false
            // Top-most layer first, so the tile drawn above decides the material.
            for (layer in MapLayer.entries.sortedByDescending { it.renderOrder }) {
                val props = cell.layers[layer]?.let(propertiesOf) ?: continue
                tags += props.tags
                if (material.isEmpty() && props.material.isNotEmpty()) material = props.material
                if (props.blocks) blocks = true
            }
            return ScriptTileSnapshot(mapId, x, y, cell.layers, cell.attribute, tags, material, blocks, edited, cell.extraAttributes)
        }
    }
}

/**
 * A plugin reacting to characters stepping from one tile onto another (`register.on_enter_tile`). It runs after the step has
 * been made (and after a slide tile has moved them on), not for warps or crossings onto another map. [mapIds] limits it to
 * those maps (a dungeon copy counts as its template map); [tags] to tiles carrying at least one of those tileset tags. Empty
 * means any. [run] may cause effects, applied inline and replayed identically.
 */
class ScriptEnterTileHook(
    val moduleId: String,
    val mapIds: Set<Int> = emptySet(),
    val tags: Set<String> = emptySet(),
    val run: (player: ScriptPlayerSnapshot, tile: ScriptTileSnapshot, world: ScriptWorldView) -> List<ScriptEffect>
) {
    fun coversMap(mapId: Int, contentMapId: Int): Boolean = mapIds.isEmpty() || mapId in mapIds || contentMapId in mapIds

    fun coversTags(tileTags: Set<String>): Boolean = tags.isEmpty() || tileTags.any { it in tags }
}

/**
 * Tile attributes as plain trees for scripts and back: `{ type = "warp", targetMapId = 2, targetX = 4, targetY = 7 }`, the
 * same names as in a map file (with `type` for the file's `_type`). [fromTree] also takes a bare name such as `"blocked"`.
 * Written out by hand because the domain carries no JSON library; [fromTree] throws [IllegalArgumentException] with a
 * message a script author can act on.
 */
object ScriptTileAttributes {
    /** Attributes a script may not set at runtime: their spawns are laid out when a map loads, so a later change would do nothing. */
    val NOT_SETTABLE: Set<String> = setOf("item_spawn", "resource_node")

    fun typeOf(attribute: TileAttribute): String = when (attribute) {
        TileAttribute.None -> "none"
        TileAttribute.Blocked -> "blocked"
        is TileAttribute.DirectionalBlock -> "dir_block"
        is TileAttribute.Warp -> "warp"
        is TileAttribute.ItemSpawn -> "item_spawn"
        TileAttribute.NpcAvoid -> "npc_avoid"
        is TileAttribute.KeyDoor -> "key_door"
        is TileAttribute.ResourceNode -> "resource_node"
        is TileAttribute.ShopTile -> "shop"
        TileAttribute.BankTile -> "bank"
        is TileAttribute.HealTrap -> "heal_trap"
        is TileAttribute.Slide -> "slide"
        is TileAttribute.LightSource -> "light_source"
        is TileAttribute.SoundEmitter -> "sound_emitter"
        is TileAttribute.ZGateway -> "z_gateway"
        is TileAttribute.ZBlock -> "z_block"
        TileAttribute.GrappleAnchor -> "grapple_anchor"
        is TileAttribute.TallGrass -> "tall_grass"
        is TileAttribute.ShallowWater -> "shallow_water"
        TileAttribute.OneWayPlatform -> "one_way_platform"
        TileAttribute.Ladder -> "ladder"
    }

    fun toTree(attribute: TileAttribute): Map<String, Any?> {
        val fields: Map<String, Any?> = when (attribute) {
            TileAttribute.None, TileAttribute.Blocked, TileAttribute.NpcAvoid, TileAttribute.BankTile, TileAttribute.GrappleAnchor,
            TileAttribute.OneWayPlatform, TileAttribute.Ladder -> emptyMap()
            is TileAttribute.DirectionalBlock -> mapOf(
                "blockUp" to attribute.blockUp, "blockDown" to attribute.blockDown,
                "blockLeft" to attribute.blockLeft, "blockRight" to attribute.blockRight
            )
            is TileAttribute.Warp -> listOfNotNull(
                "targetMapId" to attribute.targetMapId, "targetX" to attribute.targetX, "targetY" to attribute.targetY,
                attribute.targetDirection?.let { "targetDirection" to it.name }
            ).toMap()
            is TileAttribute.ItemSpawn -> mapOf("itemId" to attribute.itemId, "amount" to attribute.amount, "respawnTicks" to attribute.respawnTicks)
            is TileAttribute.KeyDoor -> mapOf(
                "keyItemId" to attribute.keyItemId, "consumeKey" to attribute.consumeKey, "unlockDurationTicks" to attribute.unlockDurationTicks
            )
            is TileAttribute.ResourceNode -> mapOf("resourceId" to attribute.resourceId)
            is TileAttribute.ShopTile -> mapOf("shopId" to attribute.shopId)
            is TileAttribute.HealTrap -> mapOf(
                "vitalType" to attribute.vitalType.name, "amount" to attribute.amount, "isTrapDamage" to attribute.isTrapDamage,
                "intervalTicks" to attribute.intervalTicks, "animationId" to attribute.animationId
            )
            is TileAttribute.Slide -> mapOf("direction" to attribute.direction.name)
            is TileAttribute.LightSource -> mapOf(
                "radiusPixels" to attribute.radiusPixels.toDouble(), "colorHex" to attribute.colorHex,
                "intensity" to attribute.intensity.toDouble(), "flicker" to attribute.flicker
            )
            is TileAttribute.SoundEmitter -> mapOf(
                "soundId" to attribute.soundId, "radiusTiles" to attribute.radiusTiles, "intervalTicks" to attribute.intervalTicks
            )
            is TileAttribute.ZGateway -> listOfNotNull(
                "targetZ" to attribute.targetZ,
                attribute.direction?.let { "direction" to it.name }
            ).toMap()
            is TileAttribute.ZBlock -> mapOf("zLevel" to attribute.zLevel)
            is TileAttribute.TallGrass -> mapOf(
                "colorHex" to attribute.colorHex,
                "tipColorHex" to attribute.tipColorHex,
                "swayStrength" to attribute.swayStrength.toDouble(),
                "rustleSoundId" to attribute.rustleSoundId
            )
            is TileAttribute.ShallowWater -> mapOf(
                "colorHex" to attribute.colorHex,
                "foamColorHex" to attribute.foamColorHex,
                "rippleStrength" to attribute.rippleStrength.toDouble(),
                "splashSoundId" to attribute.splashSoundId
            )
        }
        return linkedMapOf<String, Any?>("type" to typeOf(attribute)) + fields
    }

    /** The attribute [tree] describes: a type name, or a map with `type` (or `_type`) and the attribute's fields. */
    fun fromTree(tree: Any?): TileAttribute {
        val fields: Map<String, Any?> = when (tree) {
            null -> return TileAttribute.None
            is String -> mapOf("type" to tree)
            is Map<*, *> -> tree.entries.associate { it.key.toString() to it.value }
            else -> throw IllegalArgumentException("a tile attribute is a name such as \"blocked\" or a table with a type")
        }
        val type = (fields["type"] ?: fields["_type"])?.toString()?.lowercase()
            ?: throw IllegalArgumentException("a tile attribute table needs a type, such as type = \"warp\"")

        fun int(name: String, default: Int? = null): Int = when (val v = fields[name]) {
            null -> default ?: throw IllegalArgumentException("$type needs $name")
            is Number -> v.toInt()
            else -> throw IllegalArgumentException("$type: $name must be a number")
        }
        fun bool(name: String, default: Boolean): Boolean = when (val v = fields[name]) {
            null -> default
            is Boolean -> v
            else -> throw IllegalArgumentException("$type: $name must be true or false")
        }
        fun float(name: String, default: Float): Float = when (val v = fields[name]) {
            null -> default
            is Number -> v.toFloat()
            else -> throw IllegalArgumentException("$type: $name must be a number")
        }
        fun str(name: String, default: String? = null): String = fields[name]?.toString() ?: default
            ?: throw IllegalArgumentException("$type needs $name")
        fun direction(name: String, required: Boolean): Direction? {
            val raw = fields[name]?.toString() ?: if (required) throw IllegalArgumentException("$type needs $name") else return null
            return Direction.entries.firstOrNull { it.name.equals(raw, ignoreCase = true) }
                ?: throw IllegalArgumentException("$type: $name must be one of ${Direction.entries.joinToString { it.name.lowercase() }}")
        }

        return when (type) {
            "none" -> TileAttribute.None
            "blocked" -> TileAttribute.Blocked
            "npc_avoid" -> TileAttribute.NpcAvoid
            "bank" -> TileAttribute.BankTile
            "dir_block" -> TileAttribute.DirectionalBlock(
                bool("blockUp", false), bool("blockDown", false), bool("blockLeft", false), bool("blockRight", false)
            )
            "warp" -> TileAttribute.Warp(int("targetMapId"), int("targetX"), int("targetY"), direction("targetDirection", required = false))
            "item_spawn" -> TileAttribute.ItemSpawn(int("itemId"), int("amount", 1), int("respawnTicks", 200))
            "key_door" -> TileAttribute.KeyDoor(int("keyItemId"), bool("consumeKey", false), int("unlockDurationTicks", 100))
            "resource_node" -> TileAttribute.ResourceNode(int("resourceId"))
            "shop" -> TileAttribute.ShopTile(int("shopId"))
            "heal_trap" -> {
                val vital = str("vitalType", "HP")
                TileAttribute.HealTrap(
                    VitalType.entries.firstOrNull { it.name.equals(vital, ignoreCase = true) }
                        ?: throw IllegalArgumentException("heal_trap: vitalType must be one of ${VitalType.entries.joinToString { it.name }}"),
                    int("amount", 10), bool("isTrapDamage", false), int("intervalTicks", 20), int("animationId", 0)
                )
            }
            "slide" -> TileAttribute.Slide(direction("direction", required = true)!!)
            "light_source" -> TileAttribute.LightSource(float("radiusPixels", 128f), str("colorHex", "#FFAA44"), float("intensity", 0.85f), bool("flicker", true))
            "sound_emitter" -> TileAttribute.SoundEmitter(str("soundId"), int("radiusTiles", 8), int("intervalTicks", 60))
            "z_gateway" -> TileAttribute.ZGateway(int("targetZ", 1), direction("direction", required = false))
            "z_block" -> TileAttribute.ZBlock(int("zLevel", 0))
            "grapple_anchor" -> TileAttribute.GrappleAnchor
            "one_way_platform" -> TileAttribute.OneWayPlatform
            "ladder" -> TileAttribute.Ladder
            "tall_grass" -> TileAttribute.TallGrass(
                colorHex = str("colorHex", "#3E8E41"),
                tipColorHex = str("tipColorHex", "#74C365"),
                swayStrength = float("swayStrength", 1.0f),
                rustleSoundId = str("rustleSoundId", "")
            )
            "shallow_water" -> TileAttribute.ShallowWater(
                colorHex = str("colorHex", "#3A8EC2"),
                foamColorHex = str("foamColorHex", "#BCE8FF"),
                rippleStrength = float("rippleStrength", 1.0f),
                splashSoundId = str("splashSoundId", "")
            )
            else -> throw IllegalArgumentException("unknown tile attribute type '$type'")
        }
    }
}

/**
 * Pure tile queries over one map for scripts: whether a tile can be stood on, a walking path and a line of sight. [blockedAt]
 * adds what the map's cells do not know (a wall someone built, a locked door that is now open is handled by the caller).
 */
object ScriptTileQueries {
    /** The most tiles a path search may look at, whatever a script asks for. */
    const val MAX_PATH_NODES = 65_536
    const val DEFAULT_PATH_NODES = 4_096

    private val STEPS = listOf(Direction.UP, Direction.DOWN, Direction.LEFT, Direction.RIGHT)

    /**
     * A shortest four-way walking path from ([fromX], [fromY]) to ([toX], [toY]): the tiles to step on in order, without the
     * start and ending on the goal. Empty when start and goal are the same tile; null when there is no path within [maxNodes]
     * tiles searched. [canStep] says whether a character may step from one tile onto the next in a direction.
     */
    fun findPath(
        map: MapDefinition, fromX: Int, fromY: Int, toX: Int, toY: Int, maxNodes: Int,
        canStep: (from: TileCoord, to: TileCoord, direction: Direction) -> Boolean
    ): List<TileCoord>? {
        if (!map.isInBounds(fromX, fromY) || !map.isInBounds(toX, toY)) return null
        if (fromX == toX && fromY == toY) return emptyList()
        val limit = maxNodes.coerceIn(1, MAX_PATH_NODES)
        val start = map.cellIndex(fromX, fromY)
        val goal = map.cellIndex(toX, toY)
        val cameFrom = IntArray(map.width * map.height) { -1 }
        cameFrom[start] = start
        val queue = ArrayDeque<Int>()
        queue.addLast(start)
        var searched = 0
        while (queue.isNotEmpty()) {
            val current = queue.removeFirst()
            if (current == goal) break
            if (++searched > limit) return null
            val here = TileCoord(current % map.width, current / map.width)
            for (direction in STEPS) {
                val next = here.step(direction)
                if (!map.isInBounds(next)) continue
                val index = map.cellIndex(next.x, next.y)
                if (cameFrom[index] != -1 || !canStep(here, next, direction)) continue
                cameFrom[index] = current
                queue.addLast(index)
            }
        }
        if (cameFrom[goal] == -1) return null
        val path = ArrayList<TileCoord>()
        var at = goal
        while (at != start) {
            path += TileCoord(at % map.width, at / map.width)
            at = cameFrom[at]
        }
        path.reverse()
        return path
    }

    /**
     * True when nothing stands between the two tiles: every tile on the straight line between them (the ends not counted) is
     * open by [opaqueAt]. The line is the integer Bresenham line, so the answer is the same each way round and on every platform.
     */
    fun lineOfSight(map: MapDefinition, x0: Int, y0: Int, x1: Int, y1: Int, opaqueAt: (x: Int, y: Int) -> Boolean): Boolean {
        if (!map.isInBounds(x0, y0) || !map.isInBounds(x1, y1)) return false
        // Walk from the lower end so A->B and B->A visit the same tiles.
        val (ax, ay, bx, by) = if (x0 < x1 || (x0 == x1 && y0 <= y1)) listOf(x0, y0, x1, y1) else listOf(x1, y1, x0, y0)
        val dx = kotlin.math.abs(bx - ax)
        val dy = -kotlin.math.abs(by - ay)
        val sx = if (ax < bx) 1 else -1
        val sy = if (ay < by) 1 else -1
        var err = dx + dy
        var x = ax
        var y = ay
        while (true) {
            if (x == bx && y == by) return true
            if (!(x == ax && y == ay) && opaqueAt(x, y)) return false
            val e2 = 2 * err
            if (e2 >= dy) { err += dy; x += sx }
            if (e2 <= dx) { err += dx; y += sy }
        }
    }
}
