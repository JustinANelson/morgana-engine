package com.morgana.script.luak

import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.script.ScriptEntitySnapshot
import com.morgana.domain.script.ScriptNpcSnapshot
import com.morgana.domain.script.ScriptPlayerSnapshot
import com.morgana.domain.script.ScriptWindow
import com.morgana.domain.script.ScriptWindowButton
import com.morgana.domain.script.ScriptWindowInput
import com.morgana.domain.script.ScriptWindowRow
import com.morgana.domain.script.ScriptWorldView
import com.morgana.domain.spatial.Direction
import net.blueva.luak.Globals
import net.blueva.luak.LuaError
import net.blueva.luak.LuaTable
import net.blueva.luak.LuaValue
import net.blueva.luak.Varargs
import net.blueva.luak.lib.LuaPlatform
import net.blueva.luak.lib.OneArgFunction
import net.blueva.luak.lib.ThreeArgFunction
import net.blueva.luak.lib.TwoArgFunction
import net.blueva.luak.lib.VarArgFunction



internal fun LuakSandbox.layerOfImpl(name: String): com.morgana.domain.map.MapLayer =
    com.morgana.domain.map.MapLayer.entries.firstOrNull { it.name.equals(name, ignoreCase = true) }
        ?: throw LuaError("unknown layer '$name' (use ${com.morgana.domain.map.MapLayer.entries.joinToString { it.name.lowercase() }})")

internal fun LuakSandbox.placementOfImpl(t: LuaValue): com.morgana.domain.map.TilePlacement {
    fun int(key: String, default: Int): Int = t.get(key).let { if (it != null && it.isnumber()) it.toint() else default }
    fun bool(key: String): Boolean = t.get(key).let { it != null && it.isboolean() && it.toboolean() }
    val placement = com.morgana.domain.map.TilePlacement(
        tilesetId = int("tileset", 0),
        srcTileX = int("x", -1),
        srcTileY = int("y", -1),
        animationFrames = int("frames", 1),
        animationSpeedMs = int("speed_ms", 250),
        animationFrameStep = int("frame_step", 1),
        roofGroupId = int("roof_group", 0),
        flipX = bool("flip_x"),
        flipY = bool("flip_y"),
        rotation = int("rotation", 0)
    )
    if (placement.tilesetId < 1) throw LuaError("world.set_tile: tileset must be a tileset id (1 or more)")
    if (placement.srcTileX < 0 || placement.srcTileY < 0) throw LuaError("world.set_tile: give the tile's x and y on the sheet (0 or more)")
    com.morgana.domain.map.TileAnimation.problems(placement).firstOrNull()?.let { throw LuaError("world.set_tile: ${it.second}") }
    com.morgana.domain.map.TileTransform.problems(placement).firstOrNull()?.let { throw LuaError("world.set_tile: ${it.second}") }
    return placement
}

/** What `world.get_tile` and `register.on_enter_tile` hand a script; see [bindTiles]. */
internal fun LuakSandbox.tileToTableImpl(tile: com.morgana.domain.script.ScriptTileSnapshot): LuaTable {
    val t = LuaValue.tableOf()
    t.set("map_id", LuaValue.valueOf(tile.mapId))
    t.set("x", LuaValue.valueOf(tile.x))
    t.set("y", LuaValue.valueOf(tile.y))
    val layers = LuaValue.tableOf()
    for ((layer, p) in tile.layers.toSortedMap()) {
        val l = LuaValue.tableOf()
        l.set("tileset", LuaValue.valueOf(p.tilesetId))
        l.set("x", LuaValue.valueOf(p.srcTileX))
        l.set("y", LuaValue.valueOf(p.srcTileY))
        l.set("frames", LuaValue.valueOf(p.animationFrames))
        l.set("speed_ms", LuaValue.valueOf(p.animationSpeedMs))
        l.set("frame_step", LuaValue.valueOf(p.animationFrameStep))
        l.set("roof_group", LuaValue.valueOf(p.roofGroupId))
        l.set("flip_x", LuaValue.valueOf(p.flipX))
        l.set("flip_y", LuaValue.valueOf(p.flipY))
        l.set("rotation", LuaValue.valueOf(p.rotation))
        layers.set(layer.name.lowercase(), l)
    }
    t.set("layers", layers)
    t.set("attribute", treeToLua(com.morgana.domain.script.ScriptTileAttributes.toTree(tile.attribute)))
    // Every attribute of the tile in order (the main one first, `none` left out): a tile can carry several.
    val all = LuaValue.tableOf()
    var n = 1
    for (a in listOf(tile.attribute) + tile.extraAttributes) {
        if (a == com.morgana.domain.map.TileAttribute.None) continue
        all.set(n++, treeToLua(com.morgana.domain.script.ScriptTileAttributes.toTree(a)))
    }
    t.set("attributes", all)
    val tags = LuaValue.tableOf()
    for (tag in tile.tags) tags.set(tag, LuaValue.TRUE)
    t.set("tags", tags)
    t.set("material", LuaValue.valueOf(tile.material))
    t.set("blocks", LuaValue.valueOf(tile.blocks))
    t.set("edited", LuaValue.valueOf(tile.edited))
    return t
}

/** A Lua value as a plain tree: tables become maps keyed by text, whole numbers Ints, others Doubles, strings and booleans themselves. */
internal fun LuakSandbox.luaToTreeImpl(v: LuaValue, depth: Int = 0): Any? = when {
    v.isnil() -> null
    v.isboolean() -> v.toboolean()
    v.isnumber() -> v.todouble().let { d -> if (d == Math.floor(d) && Math.abs(d) <= Int.MAX_VALUE) d.toInt() else d }
    v.isstring() -> v.tojstring()
    v.istable() && depth < 8 -> {
        val out = linkedMapOf<String, Any?>()
        var k: LuaValue = LuaValue.NIL
        while (true) {
            val n = v.next(k) ?: break
            k = n.arg1() ?: break
            if (k.isnil()) break
            out[k.tojstring()] = luaToTree(n.arg(2) ?: LuaValue.NIL, depth + 1)
        }
        out
    }
    else -> v.tojstring()
}

/** Converts a content tree (maps, lists, numbers, strings, booleans; see ScriptContentTree) to a Lua value. */
internal fun LuakSandbox.treeToLuaImpl(tree: Any?): LuaValue? = when (tree) {
    null -> LuaValue.NIL
    is Map<*, *> -> LuaValue.tableOf().also { t -> for ((k, v) in tree) t.set(k.toString(), treeToLua(v)) }
    is List<*> -> LuaValue.tableOf(tree.size, 0).also { t -> tree.forEachIndexed { i, v -> t.set(i + 1, treeToLua(v)) } }
    is Boolean -> LuaValue.valueOf(tree)
    is Long -> if (tree in Int.MIN_VALUE..Int.MAX_VALUE) LuaValue.valueOf(tree.toInt()) else LuaValue.valueOf(tree.toDouble())
    is Int -> LuaValue.valueOf(tree)
    is Number -> LuaValue.valueOf(tree.toDouble())
    else -> LuaValue.valueOf(tree.toString())
}

/**
 * Lua calls that run one event command (E11): Lua name to the command's `_type` and the names of its arguments after the
 * player id, in order. Every event command without a Lua call of its own is here; `EventLuaParityTest` keeps it complete.
 */
val EVENT_COMMAND_SHORTHANDS: Map<String, Pair<String, List<String>>> = linkedMapOf(
    "show_dialogue" to ("dialogue" to listOf("speakerName", "text", "portraitId", "choices")),
    "set_switch" to ("set_switch" to listOf("switchId", "value", "scope")),
    "add_variable" to ("add_variable" to listOf("variableId", "delta", "scope")),
    "start_quest" to ("start_quest" to listOf("questId")),
    "complete_quest" to ("complete_quest" to listOf("questId")),
    "open_bank" to ("open_bank" to emptyList()),
    "open_crafting" to ("open_crafting" to listOf("stationType")),
    "rebirth" to ("rebirth" to listOf("classId")),
    "guild_donate" to ("guild_donate" to listOf("itemId", "amount")),
    "guild_contributions" to ("guild_contributions" to emptyList()),
    "promote" to ("promote" to emptyList()),
    "repair_gear" to ("repair_gear" to listOf("currencyItemId")),
    "respec_attributes" to ("respec_attributes" to listOf("currencyItemId", "pricePerPoint")),
    "change_class" to ("change_class" to listOf("classId", "currencyItemId", "cost")),
    "arena_queue" to ("arena_queue" to listOf("action", "size")),
    "teach_spell" to ("teach_spell" to listOf("spellId")),
    "run_common_event" to ("run_common_event" to listOf("commonEventId")),
    "show_picture" to ("show_picture" to listOf("pictureId", "title", "durationTicks")),
    "screen_effect" to ("screen_effect" to listOf("kind", "colorHex", "alpha", "durationTicks", "intensity", "hold")),
    "camera_control" to ("camera_control" to listOf("mode", "tileX", "tileY", "targetNpcId", "zoom", "durationTicks", "rail")),
    "move_npc" to ("move_npc" to listOf("npcId", "direction", "steps", "faceOnly")),
    "text_input" to ("text_input" to listOf("prompt", "variableId", "scope", "isNumeric", "defaultValue", "maxLength")),
    "show_message" to ("message" to listOf("text")),
    "wait_ticks" to ("wait" to listOf("ticks"))
)

private val EVENT_JSON = kotlinx.serialization.json.Json { classDiscriminator = "_type"; ignoreUnknownKeys = false }

/** A Lua value as JSON: tables with keys 1..n are arrays, other tables objects; whole numbers stay whole. */
internal fun LuakSandbox.luaToJsonImpl(v: LuaValue): kotlinx.serialization.json.JsonElement = when {
    v.isnil() -> kotlinx.serialization.json.JsonNull
    v.isboolean() -> kotlinx.serialization.json.JsonPrimitive(v.toboolean())
    v.isnumber() && !v.isstring() || v.type() == LuaValue.TNUMBER -> v.todouble().let { d ->
        if (d == Math.floor(d) && Math.abs(d) < 9e15) kotlinx.serialization.json.JsonPrimitive(d.toLong()) else kotlinx.serialization.json.JsonPrimitive(d)
    }
    v.istable() -> {
        val n = v.length()
        val keys = mutableListOf<LuaValue>()
        var k: LuaValue = LuaValue.NIL
        while (true) {
            val next = v.next(k) ?: break
            k = next.arg1() ?: break
            if (k.isnil()) break
            keys += k
        }
        if (n > 0 && keys.size == n) kotlinx.serialization.json.JsonArray((1..n).map { luaToJson(v.get(it) ?: LuaValue.NIL) })
        else kotlinx.serialization.json.JsonObject(keys.associate { it.tojstring() to luaToJson(v.get(it) ?: LuaValue.NIL) }.toSortedMap())
    }
    else -> kotlinx.serialization.json.JsonPrimitive(v.tojstring())
}

/** One event command from its JSON form; a script error (not a crash) when it is not a valid command. */
internal fun LuakSandbox.decodeEventCommandImpl(json: kotlinx.serialization.json.JsonElement): com.morgana.domain.event.EventCommand = try {
    EVENT_JSON.decodeFromJsonElement(com.morgana.domain.event.EventCommand.serializer(), json)
} catch (e: Exception) {
    throw LuaError("not a valid event command: ${e.message?.lineSequence()?.firstOrNull()?.take(160)}")
}

/** A command table, or a list of them, as event commands. */
internal fun LuakSandbox.eventCommandsOfImpl(v: LuaValue): List<com.morgana.domain.event.EventCommand> {
    val json = luaToJson(v)
    return if (json is kotlinx.serialization.json.JsonArray) json.map(::decodeEventCommand) else listOf(decodeEventCommand(json))
}

/** A Lua table of string, number and boolean values as the string map scripts store (numbers and booleans become text). */
internal fun LuakSandbox.tableToStringMapImpl(table: LuaValue): Map<String, String> {
    val values = java.util.TreeMap<String, String>()
    var k: LuaValue = LuaValue.NIL
    while (true) {
        val n = table.next(k) ?: break
        k = n.arg1() ?: break
        if (k.isnil()) break
        val v = n.arg(2) ?: LuaValue.NIL
        values[k.tojstring()] = when {
            v.isboolean() -> if (v.toboolean()) "1" else "0"
            v.isnumber() -> v.todouble().let { d -> if (d == Math.floor(d) && Math.abs(d) < 1e15) d.toLong().toString() else d.toString() }
            else -> v.tojstring()
        }
    }
    return values
}

/** What `register.schedule` hooks receive: `id`, `name`, `phase` ("warning" or "fire"), `seconds_before`, `occurrence_ms`, `recurring`, `data`. */
internal fun LuakSandbox.scheduleToTableImpl(s: com.morgana.domain.script.ScriptScheduleTrigger): LuaTable {
    val t = LuaValue.tableOf()
    t.set("id", LuaValue.valueOf(s.scheduleId))
    t.set("name", LuaValue.valueOf(s.name))
    t.set("phase", LuaValue.valueOf(s.phase))
    t.set("seconds_before", LuaValue.valueOf(s.secondsBefore))
    t.set("occurrence_ms", LuaValue.valueOf(s.occurrenceMillis.toDouble()))
    t.set("recurring", LuaValue.valueOf(s.recurring))
    val data = LuaValue.tableOf()
    for ((k, v) in s.data) data.set(k, LuaValue.valueOf(v))
    t.set("data", data)
    return t
}

internal fun LuakSandbox.objectToTableImpl(o: com.morgana.domain.script.ScriptObjectSnapshot): LuaTable {
    val t = LuaValue.tableOf()
    t.set("id", LuaValue.valueOf(o.id))
    t.set("kind", LuaValue.valueOf(o.kind))
    t.set("map_id", LuaValue.valueOf(o.mapId))
    t.set("x", LuaValue.valueOf(o.x))
    t.set("y", LuaValue.valueOf(o.y))
    t.set("width", LuaValue.valueOf(o.width))
    t.set("height", LuaValue.valueOf(o.height))
    o.ownerId?.let { t.set("owner_id", LuaValue.valueOf(it)) }
    o.guildId?.let { t.set("guild_id", LuaValue.valueOf(it)) }
    t.set("hp", LuaValue.valueOf(o.hp))
    t.set("max_hp", LuaValue.valueOf(o.maxHp))
    val data = LuaValue.tableOf()
    for ((k, v) in o.data) data.set(k, LuaValue.valueOf(v))
    t.set("data", data)
    return t
}

/** A landed skill hit for `register.combat_observer`'s `after_skill_hit`. */
internal fun LuakSandbox.skillHitToTableImpl(h: com.morgana.domain.script.ScriptSkillHit): LuaTable {
    val t = LuaValue.tableOf()
    t.set("skill_id", LuaValue.valueOf(h.skillId))
    t.set("reaction", LuaValue.valueOf(h.reaction))
    t.set("map_id", LuaValue.valueOf(h.mapId))
    t.set("instance_id", LuaValue.valueOf(h.instanceId))
    t.set("npc_id", LuaValue.valueOf(h.npcId))
    t.set("x", LuaValue.valueOf(h.tileX))
    t.set("y", LuaValue.valueOf(h.tileY))
    t.set("damage", LuaValue.valueOf(h.damage))
    t.set("crit", LuaValue.valueOf(h.crit))
    t.set("killed", LuaValue.valueOf(h.killed))
    return t
}

internal fun LuakSandbox.playerToTableImpl(p: ScriptPlayerSnapshot): LuaTable {
    val t = LuaValue.tableOf()
    t.set("px", LuaValue.valueOf(p.pixelX))
    t.set("py", LuaValue.valueOf(p.pixelY))
    t.set("id", LuaValue.valueOf(p.id))
    t.set("name", LuaValue.valueOf(p.name))
    t.set("map_id", LuaValue.valueOf(p.mapId))
    t.set("x", LuaValue.valueOf(p.x))
    t.set("y", LuaValue.valueOf(p.y))
    t.set("direction", LuaValue.valueOf(p.direction.name))
    t.set("level", LuaValue.valueOf(p.level))
    t.set("class_id", LuaValue.valueOf(p.classId))
    t.set("last_attack_tick", LuaValue.valueOf(p.lastAttackTick))
    val weapon = p.weaponItemId
    t.set("weapon_item_id", if (weapon != null) LuaValue.valueOf(weapon) else LuaValue.NIL)
    val ammo = p.ammoItemId
    t.set("ammo_item_id", if (ammo != null) LuaValue.valueOf(ammo) else LuaValue.NIL)
    t.set("access_level", LuaValue.valueOf(p.accessLevel))

    val variables = LuaValue.tableOf()
    for ((k, v) in p.variables) variables.set(k, LuaValue.valueOf(v))
    t.set("variables", variables)

    val companions = LuaValue.tableOf()
    p.companionNpcIds.forEachIndexed { i, id -> companions.set(i + 1, LuaValue.valueOf(id)) }
    t.set("companions", companions)
    t.set("party_size", LuaValue.valueOf(p.partySize))

    val attrs = LuaValue.tableOf()
    for ((k, v) in p.attributes) {
        attrs.set(k, LuaValue.valueOf(v))
    }
    t.set("attributes", attrs)

    val eff = LuaValue.tableOf()
    for ((k, v) in p.effectiveAttributes) {
        eff.set(k, LuaValue.valueOf(v))
    }
    t.set("effective_attributes", eff)

    val vitals = LuaValue.tableOf()
    for ((k, v) in p.vitals) {
        val vt = LuaValue.tableOf()
        vt.set("cur", LuaValue.valueOf(v.cur))
        vt.set("max", LuaValue.valueOf(v.max))
        vitals.set(k, vt)
    }
    t.set("vitals", vitals)
    return t
}

internal fun LuakSandbox.npcToTableImpl(n: ScriptNpcSnapshot): LuaTable {
    val t = LuaValue.tableOf()
    t.set("px", LuaValue.valueOf(n.pixelX))
    t.set("py", LuaValue.valueOf(n.pixelY))
    t.set("instance_id", LuaValue.valueOf(n.instanceId))
    t.set("npc_id", LuaValue.valueOf(n.npcId))
    t.set("name", LuaValue.valueOf(n.name))
    t.set("map_id", LuaValue.valueOf(n.mapId))
    t.set("x", LuaValue.valueOf(n.x))
    t.set("y", LuaValue.valueOf(n.y))
    t.set("direction", LuaValue.valueOf(n.direction.name))
    t.set("is_alive", LuaValue.valueOf(n.isAlive))
    t.set("target_id", if (n.targetId != null) LuaValue.valueOf(n.targetId!!) else LuaValue.NIL)
    t.set("variant", if (n.variant != null) LuaValue.valueOf(n.variant!!) else LuaValue.NIL)
    val threat = LuaValue.tableOf()
    for ((k, v) in n.threat) threat.set(k, LuaValue.valueOf(v))
    t.set("threat", threat)

    val attrs = LuaValue.tableOf()
    for ((k, v) in n.attributes) {
        attrs.set(k, LuaValue.valueOf(v))
    }
    t.set("attributes", attrs)

    val vitals = LuaValue.tableOf()
    for ((k, v) in n.vitals) {
        val vt = LuaValue.tableOf()
        vt.set("cur", LuaValue.valueOf(v.cur))
        vt.set("max", LuaValue.valueOf(v.max))
        vitals.set(k, vt)
    }
    t.set("vitals", vitals)
    return t
}

internal fun LuakSandbox.entityToTableImpl(e: ScriptEntitySnapshot): LuaTable {
    val t = LuaValue.tableOf()
    t.set("px", LuaValue.valueOf(e.pixelX))
    t.set("py", LuaValue.valueOf(e.pixelY))
    t.set("is_player", LuaValue.valueOf(e.isPlayer))
    t.set("id", LuaValue.valueOf(e.id))
    t.set("map_id", LuaValue.valueOf(e.mapId))
    t.set("x", LuaValue.valueOf(e.x))
    t.set("y", LuaValue.valueOf(e.y))
    t.set("name", LuaValue.valueOf(e.name))
    return t
}
