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

/**
 * Sandboxing configuration and security profile for Luak script execution.
 */
object LuakSandbox {
    private val FORBIDDEN_GLOBALS = listOf(
        "io", "os", "package", "require", "dofile", "loadfile",
        "load", "loadstring", "debug", "collectgarbage"
    )

    private val ADDRESS_REGEX = Regex("(table|userdata|function):\\s*[0-9a-fA-FxX]+")

    internal fun sanitizeAddresses(raw: String): String {
        return ADDRESS_REGEX.replace(raw) { match -> match.groupValues[1] }
    }

    /**
     * Creates a hardened [Globals] environment with stripped dangerous APIs,
     * address-sanitized [tostring], disabled native [math.random], and bounded pattern matching.
     */
    fun createGlobals(): Globals {
        val g = LuaPlatform.standardGlobals()

        // Strip dangerous/untrusted packages and loaders
        for (name in FORBIDDEN_GLOBALS) {
            g.set(name, LuaValue.NIL)
        }

        // Enforce text-only scripts (reject precompiled binary bytecode)
        g.textonly = true

        // Sanitize tostring() against pointer address leaks
        val origToString = g.get("tostring")
        if (origToString != null && origToString.isfunction()) {
            g.set("tostring", object : OneArgFunction() {
                override fun call(arg: LuaValue?): LuaValue? {
                    val raw = origToString.call(arg ?: LuaValue.NIL)?.tojstring() ?: "nil"
                    return LuaValue.valueOf(sanitizeAddresses(raw))
                }
            })
        }

        // Normalize errors so error({}) does not leak table memory address
        val origError = g.get("error")
        if (origError != null && origError.isfunction()) {
            g.set("error", object : TwoArgFunction() {
                override fun call(arg1: LuaValue?, arg2: LuaValue?): LuaValue? {
                    val level = arg2?.optint(1) ?: 1
                    val errVal = if (arg1 != null && (arg1.istable() || arg1.isuserdata())) {
                        LuaValue.valueOf(arg1.typename())
                    } else {
                        arg1 ?: LuaValue.NIL
                    }
                    return origError.call(errVal, LuaValue.valueOf(level))
                }
            })
        }

        // Remove unseeded/unsaved math.random (scripts must use world.random)
        val mathLib = g.get("math")
        if (mathLib != null && mathLib.istable()) {
            mathLib.set("random", LuaValue.NIL)
            mathLib.set("randomseed", LuaValue.NIL)
        }

        // Protect against unbudgeted ReDoS catastrophic backtracking in string pattern matching
        wrapPatternMatching(g)

        return g
    }

    private fun wrapPatternMatching(g: Globals) {
        val strLib = g.get("string")
        if (strLib == null || !strLib.istable()) return

        for (funcName in LuaPatternLimits.PATTERN_FUNCS) {
            val orig = strLib.get(funcName)
            if (orig != null && orig.isfunction()) {
                strLib.set(funcName, object : VarArgFunction() {
                    override fun invoke(args: Varargs): Varargs {
                        val subject = args.arg(1)
                        val pattern = args.arg(2)
                        if (subject.isstring() && pattern.isstring()) {
                            val s = subject.tojstring()
                            val p = pattern.tojstring()
                            val plain = args.optboolean(4, false)
                            if (!plain) {
                                (LuaPatternLimits.subjectViolation(funcName, s) ?: LuaPatternLimits.patternViolation(funcName, p))
                                    ?.let { throw LuaError(it) }
                            }
                        }
                        return orig.invoke(args)
                    }
                })
            }
        }
    }

    /**
     * Binds the read-only [ScriptWorldView] and effect emission helpers into the `world` global table.
     */
    fun bindWorld(g: Globals, worldView: ScriptWorldView, effectsOut: MutableList<ScriptEffect>): LuaTable {
        val world = LuaValue.tableOf()

        world.set("tick", LuaValue.valueOf(worldView.currentTick))

        // world.now_ms: the real-world time in epoch milliseconds (0 until the server has reported it). A Lua number holds it exactly.
        world.set("now_ms", LuaValue.valueOf(worldView.wallClockMillis.toDouble()))

        // world.schedule_once(id, at_ms, { name=, warnings={seconds,...}, data={k=v}, warning_message=, fire_message= }): book a one-off.
        world.set("schedule_once", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val id = args.checkjstring(1)
                val atMs = args.checkdouble(2).toLong()
                val opts = args.arg(3)
                var name = ""
                var warnings = emptyList<Int>()
                var data = emptyMap<String, String>()
                var warningMessage = com.morgana.domain.game.ScheduleDefinition.DEFAULT_WARNING_MESSAGE
                var fireMessage = com.morgana.domain.game.ScheduleDefinition.DEFAULT_FIRE_MESSAGE
                if (opts != null && opts.istable()) {
                    opts.get("name").let { if (it != null && it.isstring()) name = it.tojstring() }
                    opts.get("warning_message").let { if (it != null && it.isstring()) warningMessage = it.tojstring() }
                    opts.get("fire_message").let { if (it != null && it.isstring()) fireMessage = it.tojstring() }
                    opts.get("warnings").let { w ->
                        if (w != null && w.istable()) warnings = (1..w.length()).mapNotNull { i -> w.get(i).let { v -> if (v != null && v.isnumber()) v.toint() else null } }
                    }
                    opts.get("data").let { d -> if (d != null && d.istable()) data = tableToStringMap(d) }
                }
                effectsOut.add(ScriptEffect.ScheduleOnce(id, atMs, name, warnings, data, warningMessage, fireMessage))
                return LuaValue.NIL
            }
        })


        // world.get_object(id) and world.objects_near(map_id, x, y, radius): what has been built.
        world.set("get_object", object : OneArgFunction() {
            override fun call(arg: LuaValue?): LuaValue? = worldView.getWorldObject(arg?.checkjstring() ?: return LuaValue.NIL)?.let(::objectToTable) ?: LuaValue.NIL
        })
        world.set("objects_on_map", object : OneArgFunction() {
            override fun call(arg: LuaValue?): LuaValue? {
                val list = worldView.worldObjectsOnMap(arg?.checkint() ?: return LuaValue.NIL)
                val out = LuaValue.tableOf(list.size, 0)
                list.forEachIndexed { i, o -> out.set(i + 1, objectToTable(o)) }
                return out
            }
        })
        world.set("objects_near", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val list = worldView.worldObjectsNear(args.checkint(1), args.checkint(2), args.checkint(3), args.optint(4, 1).coerceIn(0, 64))
                val out = LuaValue.tableOf()
                list.forEachIndexed { i, o -> out.set(i + 1, objectToTable(o)) }
                return out
            }
        })

        // world.place_object(kind, map_id, x, y, [owner_id], [data]), remove_object(id, [reason]), damage_object(id, amount), heal_object(id, amount), set_object_data(id, table)
        world.set("place_object", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val owner = args.arg(5)?.takeIf { it.isstring() }?.tojstring()
                val data = args.arg(6)?.takeIf { it.istable() }?.let { tableToStringMap(it) } ?: emptyMap()
                effectsOut.add(ScriptEffect.PlaceObject(args.checkjstring(1), args.checkint(2), args.checkint(3), args.checkint(4), owner, data))
                return LuaValue.NIL
            }
        })
        world.set("remove_object", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                effectsOut.add(ScriptEffect.RemoveObject(args.checkjstring(1), args.optjstring(2, "removed") ?: "removed"))
                return LuaValue.NIL
            }
        })
        world.set("damage_object", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                effectsOut.add(ScriptEffect.DamageObject(args.checkjstring(1), args.checkint(2)))
                return LuaValue.NIL
            }
        })
        world.set("heal_object", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                effectsOut.add(ScriptEffect.HealObject(args.checkjstring(1), args.checkint(2)))
                return LuaValue.NIL
            }
        })
        world.set("set_object_data", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                effectsOut.add(ScriptEffect.SetObjectData(args.checkjstring(1), args.arg(2)?.takeIf { it.istable() }?.let { tableToStringMap(it) } ?: emptyMap()))
                return LuaValue.NIL
            }
        })
        world.set("water_soil", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val ticks = args.optlong(4, 0L)
                effectsOut.add(ScriptEffect.WaterSoil(args.checkint(1), args.checkint(2), args.checkint(3), ticks))
                return LuaValue.NIL
            }
        })

        bindTiles(world, worldView, effectsOut)

        world.set("cancel_schedule", object : OneArgFunction() {
            override fun call(arg: LuaValue?): LuaValue? {
                effectsOut.add(ScriptEffect.CancelSchedule(arg?.checkjstring() ?: return LuaValue.NIL))
                return LuaValue.NIL
            }
        })

        // world.clock: the game's calendar (nil when game.json has no clock section).
        worldView.clock?.let { c ->
            val clock = LuaValue.tableOf()
            clock.set("day", LuaValue.valueOf(c.day.coerceAtMost(Int.MAX_VALUE.toLong()).toInt()))
            clock.set("day_of_season", LuaValue.valueOf(c.dayOfSeason))
            clock.set("season", LuaValue.valueOf(c.seasonName))
            clock.set("season_index", LuaValue.valueOf(c.seasonIndex + 1))
            clock.set("year", LuaValue.valueOf(c.year.coerceAtMost(Int.MAX_VALUE.toLong()).toInt()))
            clock.set("time_of_day", LuaValue.valueOf(c.timeOfDayPermille))
            clock.set("phase", LuaValue.valueOf(c.phase.name.lowercase()))
            clock.set("light", LuaValue.valueOf(c.light))
            clock.set("text", LuaValue.valueOf(c.clockText))
            world.set("clock", clock)
        }

        world.set("random", object : TwoArgFunction() {
            override fun call(arg1: LuaValue?, arg2: LuaValue?): LuaValue? {
                val min = arg1?.optint(1) ?: 1
                val max = arg2?.optint(100) ?: 100
                return LuaValue.valueOf(worldView.random(min, max))
            }
        })

        world.set("get_player", object : OneArgFunction() {
            override fun call(arg: LuaValue?): LuaValue? {
                val id = arg?.checkjstring() ?: return LuaValue.NIL
                val p = worldView.getPlayer(id) ?: return LuaValue.NIL
                return playerToTable(p)
            }
        })

        world.set("get_npc", object : TwoArgFunction() {
            override fun call(arg1: LuaValue?, arg2: LuaValue?): LuaValue? {
                val mapId = arg1?.checkint() ?: return LuaValue.NIL
                val instanceId = arg2?.checkjstring() ?: return LuaValue.NIL
                val npc = worldView.getNpc(mapId, instanceId) ?: return LuaValue.NIL
                return npcToTable(npc)
            }
        })

        // world.players(), world.players_on_map(map_id) and world.npcs_on_map(map_id): every player / monster instance (monsters include dead ones: see is_alive).
        world.set("players", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val list = worldView.allPlayers()
                val arr = LuaValue.tableOf(list.size, 0)
                list.forEachIndexed { i, p -> arr.set(i + 1, playerToTable(p)) }
                return arr
            }
        })
        world.set("players_on_map", object : OneArgFunction() {
            override fun call(arg: LuaValue?): LuaValue? {
                val list = worldView.playersOnMap(arg?.checkint() ?: return LuaValue.NIL)
                val arr = LuaValue.tableOf(list.size, 0)
                list.forEachIndexed { i, p -> arr.set(i + 1, playerToTable(p)) }
                return arr
            }
        })
        world.set("npcs_on_map", object : OneArgFunction() {
            override fun call(arg: LuaValue?): LuaValue? {
                val list = worldView.npcsOnMap(arg?.checkint() ?: return LuaValue.NIL)
                val arr = LuaValue.tableOf(list.size, 0)
                list.forEachIndexed { i, n -> arr.set(i + 1, npcToTable(n)) }
                return arr
            }
        })

        // world.item_count(player_id, item_id): how many of an item the player carries in the bag (0 for an unknown player).
        world.set("item_count", object : TwoArgFunction() {
            override fun call(arg1: LuaValue?, arg2: LuaValue?): LuaValue? =
                LuaValue.valueOf(worldView.itemCount(arg1?.checkjstring() ?: return LuaValue.NIL, arg2?.checkint() ?: return LuaValue.NIL))
        })

        // world.get_item(item_id): the item's definition as { id, name, description, type, price, stackable, max_stack, level_req, icon_id,
        // [seed_of], [harvest_of] } (the farming crop ids it plants / is harvested from), or nil.
        world.set("get_item", object : OneArgFunction() {
            override fun call(arg: LuaValue?): LuaValue? {
                val item = worldView.getItem(arg?.checkint() ?: return LuaValue.NIL) ?: return LuaValue.NIL
                val t = LuaValue.tableOf()
                t.set("id", LuaValue.valueOf(item.id))
                t.set("name", LuaValue.valueOf(item.name))
                t.set("description", LuaValue.valueOf(item.description))
                t.set("type", LuaValue.valueOf(item.type.name))
                t.set("price", LuaValue.valueOf(item.price))
                t.set("stackable", LuaValue.valueOf(item.stackable))
                t.set("max_stack", LuaValue.valueOf(item.maxStack))
                t.set("level_req", LuaValue.valueOf(item.levelReq))
                t.set("icon_id", LuaValue.valueOf(item.iconId))
                val roles = worldView.itemCropRoles(item.id)
                roles.seedOf?.let { t.set("seed_of", LuaValue.valueOf(it)) }
                roles.harvestOf?.let { t.set("harvest_of", LuaValue.valueOf(it)) }
                return t
            }
        })

        // world.bag(player_id): the filled bag slots in order, each { slot (from 1), item_id, amount }; empty for an unknown player.
        world.set("bag", object : OneArgFunction() {
            override fun call(arg: LuaValue?): LuaValue? {
                val slots = worldView.bag(arg?.checkjstring() ?: return LuaValue.NIL)
                val arr = LuaValue.tableOf(slots.size, 0)
                slots.forEachIndexed { i, s ->
                    val t = LuaValue.tableOf()
                    t.set("slot", LuaValue.valueOf(s.slot + 1))
                    t.set("item_id", LuaValue.valueOf(s.itemId))
                    t.set("amount", LuaValue.valueOf(s.amount))
                    arr.set(i + 1, t)
                }
                return arr
            }
        })

        // world.population_percent(map_id): how fully the map is supplied by its player count (25 to 100 with `populationScaling`, else 100).
        world.set("population_percent", object : OneArgFunction() {
            override fun call(arg: LuaValue?): LuaValue? = LuaValue.valueOf(worldView.populationPercent(arg?.checkint() ?: return LuaValue.NIL))
        })

        world.set("get_map", object : OneArgFunction() {
            override fun call(arg: LuaValue?): LuaValue? {
                val mapId = arg?.checkint() ?: return LuaValue.NIL
                val m = worldView.getMap(mapId) ?: return LuaValue.NIL
                val table = LuaValue.tableOf()
                table.set("id", LuaValue.valueOf(m.id))
                table.set("name", LuaValue.valueOf(m.name))
                table.set("width", LuaValue.valueOf(m.width))
                table.set("height", LuaValue.valueOf(m.height))
                table.set("moral", LuaValue.valueOf(m.moral))
                table.set("template_id", LuaValue.valueOf(m.templateId))
                table.set("instance_tick", if (m.instanceTick in 0..Int.MAX_VALUE.toLong()) LuaValue.valueOf(m.instanceTick.toInt()) else LuaValue.valueOf(m.instanceTick.toDouble()))
                return table
            }
        })

        world.set("get_entities_in_range", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val mapId = args.checkint(1)
                val x = args.checkint(2)
                val y = args.checkint(3)
                val radius = args.optint(4, 5)
                val entities = worldView.getEntitiesInRange(mapId, x, y, radius)
                val arr = LuaValue.tableOf(entities.size, 0)
                entities.forEachIndexed { i, e ->
                    arr.set(i + 1, entityToTable(e))
                }
                return arr
            }
        })

        // Content and script state (action combat): a definition as a table, and state kept between hook calls.
        world.set("get_action_skill", object : OneArgFunction() {
            override fun call(arg: LuaValue?): LuaValue? = treeToLua(worldView.getContent("action_skill", arg?.checkint() ?: return LuaValue.NIL))
        })

        world.set("get_weapon_set", object : OneArgFunction() {
            override fun call(arg: LuaValue?): LuaValue? = treeToLua(worldView.getContent("weapon_set", arg?.checkint() ?: return LuaValue.NIL))
        })
        world.set("equipped_gear", object : OneArgFunction() {
            override fun call(arg: LuaValue?): LuaValue? = treeToLua(worldView.equippedGear(arg?.checkjstring() ?: return LuaValue.NIL))
        })

        world.set("get_state", object : OneArgFunction() {
            override fun call(arg: LuaValue?): LuaValue? {
                val values = worldView.getState(arg?.checkjstring() ?: return LuaValue.NIL) ?: return LuaValue.NIL
                val t = LuaValue.tableOf()
                for ((k, v) in values) t.set(k, LuaValue.valueOf(v))
                return t
            }
        })

        world.set("state_keys", object : OneArgFunction() {
            override fun call(arg: LuaValue?): LuaValue? {
                val keys = worldView.stateKeys(arg?.checkjstring() ?: return LuaValue.NIL)
                val arr = LuaValue.tableOf(keys.size, 0)
                keys.forEachIndexed { i, k -> arr.set(i + 1, LuaValue.valueOf(k)) }
                return arr
            }
        })

        // world.get_world_text(key): a world string variable (kept in the server's save), or nil.
        world.set("get_world_text", object : OneArgFunction() {
            override fun call(arg: LuaValue?): LuaValue? {
                val v = worldView.getWorldText(arg?.checkjstring() ?: return LuaValue.NIL) ?: return LuaValue.NIL
                return LuaValue.valueOf(v)
            }
        })

        // world.world_text_keys(prefix): sorted array of world text keys starting with prefix.
        world.set("world_text_keys", object : OneArgFunction() {
            override fun call(arg: LuaValue?): LuaValue? {
                val keys = worldView.worldTextKeys(arg?.checkjstring() ?: return LuaValue.NIL)
                val arr = LuaValue.tableOf(keys.size, 0)
                keys.forEachIndexed { i, k -> arr.set(i + 1, LuaValue.valueOf(k)) }
                return arr
            }
        })

        // world.set_world_text(key, value): sets a world string variable (saved); nil or "" deletes it.
        world.set("set_world_text", object : TwoArgFunction() {
            override fun call(arg1: LuaValue?, arg2: LuaValue?): LuaValue? {
                val key = arg1?.checkjstring() ?: return LuaValue.NIL
                val value = if (arg2 == null || arg2.isnil()) "" else arg2.tojstring()
                effectsOut.add(ScriptEffect.SetWorldText(key, value))
                return LuaValue.NIL
            }
        })

        // world.open_window(player_id, { name, title, lines, rows, buttons, inputs, hook }): see docs/API_REFERENCE.md.
        world.set("open_window", object : TwoArgFunction() {
            override fun call(arg1: LuaValue?, arg2: LuaValue?): LuaValue? {
                val playerId = arg1?.checkjstring() ?: return LuaValue.NIL
                val t = arg2?.checktable() ?: return LuaValue.NIL
                fun str(v: LuaValue, key: String, def: String = ""): String {
                    val x = v.get(key) ?: return def
                    return if (x.isnil()) def else x.tojstring() ?: def
                }
                fun list(key: String): List<LuaValue> {
                    val arr = t.get(key) ?: return emptyList()
                    if (!arr.istable()) return emptyList()
                    return (1..arr.length()).mapNotNull { arr.get(it) }.filter { !it.isnil() }
                }
                val window = ScriptWindow(
                    name = str(t, "name", "window"),
                    title = str(t, "title"),
                    lines = list("lines").map { it.tojstring() ?: "" },
                    rows = list("rows").filter { it.istable() }.map { ScriptWindowRow(str(it, "label"), str(it, "value"), str(it, "action")) },
                    buttons = list("buttons").filter { it.istable() }.map {
                        ScriptWindowButton(str(it, "id"), str(it, "label"), it.get("enabled")?.let { e -> e.isnil() || e.toboolean() } ?: true)
                    },
                    inputs = list("inputs").filter { it.istable() }.map {
                        ScriptWindowInput(str(it, "id"), str(it, "label"), str(it, "hint"), str(it, "initial"), str(it, "max", "100").toDoubleOrNull()?.toInt() ?: 100)
                    },
                    hook = str(t, "hook")
                )
                effectsOut.add(ScriptEffect.OpenWindow(playerId, window))
                return LuaValue.NIL
            }
        })

        // world.close_window(player_id, name)
        world.set("close_window", object : TwoArgFunction() {
            override fun call(arg1: LuaValue?, arg2: LuaValue?): LuaValue? {
                effectsOut.add(ScriptEffect.CloseWindow(arg1?.checkjstring() ?: return LuaValue.NIL, arg2?.checkjstring() ?: return LuaValue.NIL))
                return LuaValue.NIL
            }
        })

        // world.set_state(key, table): values become strings (whole numbers without a decimal point); nil or {} deletes.
        world.set("set_state", object : TwoArgFunction() {
            override fun call(arg1: LuaValue?, arg2: LuaValue?): LuaValue? {
                val key = arg1?.checkjstring() ?: return LuaValue.NIL
                val values = java.util.TreeMap<String, String>()
                if (arg2 != null && arg2.istable()) {
                    var k: LuaValue = LuaValue.NIL
                    while (true) {
                        val n = arg2.next(k) ?: break
                        k = n.arg1() ?: break
                        if (k.isnil()) break
                        val v = n.arg(2) ?: LuaValue.NIL
                        values[k.tojstring()] = when {
                            v.isboolean() -> if (v.toboolean()) "1" else "0"
                            v.isnumber() -> v.todouble().let { d -> if (d == Math.floor(d) && Math.abs(d) < 1e15) d.toLong().toString() else d.toString() }
                            else -> v.tojstring()
                        }
                    }
                }
                effectsOut.add(ScriptEffect.SetState(key, values))
                return LuaValue.NIL
            }
        })

        // Effect emission helpers
        world.set("damage_player", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val targetId = args.checkjstring(1)
                val amount = args.checkint(2)
                val vitalId = args.optjstring(3, "hp") ?: "hp"
                val sourceId = args.optjstring(4, null)
                effectsOut.add(ScriptEffect.DamagePlayer(targetId, amount, vitalId, sourceId))
                return LuaValue.NIL
            }
        })

        world.set("damage_npc", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val mapId = args.checkint(1)
                val instanceId = args.checkjstring(2)
                val amount = args.checkint(3)
                val vitalId = args.optjstring(4, "hp") ?: "hp"
                val sourcePlayerId = args.optjstring(5, null)
                effectsOut.add(ScriptEffect.DamageNpc(mapId, instanceId, amount, vitalId, sourcePlayerId))
                return LuaValue.NIL
            }
        })

        world.set("heal_player", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val targetId = args.checkjstring(1)
                val amount = args.checkint(2)
                val vitalId = args.optjstring(3, "hp") ?: "hp"
                effectsOut.add(ScriptEffect.HealPlayer(targetId, amount, vitalId))
                return LuaValue.NIL
            }
        })

        world.set("heal_npc", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val mapId = args.checkint(1)
                val instanceId = args.checkjstring(2)
                val amount = args.checkint(3)
                val vitalId = args.optjstring(4, "hp") ?: "hp"
                effectsOut.add(ScriptEffect.HealNpc(mapId, instanceId, amount, vitalId))
                return LuaValue.NIL
            }
        })

        world.set("stun_npc", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val mapId = args.checkint(1)
                val instanceId = args.checkjstring(2)
                val durationTicks = args.checkint(3)
                effectsOut.add(ScriptEffect.StunNpc(mapId, instanceId, durationTicks))
                return LuaValue.NIL
            }
        })

        world.set("give_item", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val playerId = args.checkjstring(1)
                val itemId = args.checkint(2)
                val amount = args.optint(3, 1)
                effectsOut.add(ScriptEffect.GiveItem(playerId, itemId, amount))
                return LuaValue.NIL
            }
        })

        world.set("remove_item", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val playerId = args.checkjstring(1)
                val itemId = args.checkint(2)
                val amount = args.optint(3, 1)
                effectsOut.add(ScriptEffect.RemoveItem(playerId, itemId, amount))
                return LuaValue.NIL
            }
        })

        world.set("warp_player", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val playerId = args.checkjstring(1)
                val mapId = args.checkint(2)
                val x = args.checkint(3)
                val y = args.checkint(4)
                effectsOut.add(ScriptEffect.WarpPlayer(playerId, mapId, x, y))
                return LuaValue.NIL
            }
        })

        world.set("grapple", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val playerId = args.checkjstring(1)
                val maxRange = args.optint(2, 6)
                effectsOut.add(ScriptEffect.GrapplePlayer(playerId, maxRange))
                return LuaValue.NIL
            }
        })

        // world.spawn_npc(map_id, npc_id, x, y [, { id = "name", variant = "none" | variant id }]): places one NPC (never respawns)
        // and returns its instance id, "spawn-<map_id>-<id>" (id defaults to a fresh number). world.remove_npc(map_id, instance_id).
        var spawnCounter = 0
        // world.friendship(playerId, npcId): the character's friendship with a villager (game `relationships`), or nil.
        world.set("friendship", object : TwoArgFunction() {
            override fun call(a: LuaValue?, b: LuaValue?): LuaValue? {
                val f = worldView.friendship(a?.checkjstring() ?: return LuaValue.NIL, b?.checkint() ?: return LuaValue.NIL) ?: return LuaValue.NIL
                val t = LuaValue.tableOf()
                t.set("npc_id", LuaValue.valueOf(f.npcId))
                t.set("points", LuaValue.valueOf(f.points))
                t.set("hearts", LuaValue.valueOf(f.hearts))
                t.set("max_hearts", LuaValue.valueOf(f.maxHearts))
                t.set("points_per_heart", LuaValue.valueOf(f.pointsPerHeart))
                t.set("talked_today", LuaValue.valueOf(f.talkedToday))
                t.set("gifts_today", LuaValue.valueOf(f.giftsToday))
                t.set("gifts_this_week", LuaValue.valueOf(f.giftsThisWeek))
                t.set("can_gift", LuaValue.valueOf(f.giftRefusal == null))
                f.giftRefusal?.let { t.set("gift_refusal", LuaValue.valueOf(it)) }
                t.set("birthday_today", LuaValue.valueOf(f.birthdayToday))
                return t
            }
        })
        // world.gift_preview(playerId, npcId, itemId): what giving one of the item would do now, without doing it.
        world.set("gift_preview", object : ThreeArgFunction() {
            override fun call(a: LuaValue?, b: LuaValue?, c: LuaValue?): LuaValue? {
                val p = worldView.giftPreview(a?.checkjstring() ?: return LuaValue.NIL, b?.checkint() ?: return LuaValue.NIL, c?.checkint() ?: return LuaValue.NIL)
                    ?: return LuaValue.NIL
                val t = LuaValue.tableOf()
                t.set("allowed", LuaValue.valueOf(p.allowed))
                if (p.reason.isNotEmpty()) t.set("reason", LuaValue.valueOf(p.reason))
                t.set("taste", LuaValue.valueOf(p.taste))
                t.set("points", LuaValue.valueOf(p.points))
                t.set("birthday", LuaValue.valueOf(p.birthday))
                t.set("hearts_before", LuaValue.valueOf(p.heartsBefore))
                t.set("hearts_after", LuaValue.valueOf(p.heartsAfter))
                return t
            }
        })
        // world.npc_schedule(npcId): where a scheduled NPC is heading and where it stands, or nil.
        world.set("npc_schedule", object : OneArgFunction() {
            override fun call(arg: LuaValue?): LuaValue? {
                val s = worldView.npcSchedule(arg?.checkint() ?: return LuaValue.NIL) ?: return LuaValue.NIL
                val t = LuaValue.tableOf()
                t.set("npc_id", LuaValue.valueOf(s.npcId))
                t.set("at", LuaValue.valueOf(s.stopAt))
                t.set("stop_map_id", LuaValue.valueOf(s.stopMapId))
                t.set("stop_x", LuaValue.valueOf(s.stopX))
                t.set("stop_y", LuaValue.valueOf(s.stopY))
                s.instanceId?.let { t.set("instance_id", LuaValue.valueOf(it)) }
                s.mapId?.let { t.set("map_id", LuaValue.valueOf(it)) }
                s.x?.let { t.set("x", LuaValue.valueOf(it)) }
                s.y?.let { t.set("y", LuaValue.valueOf(it)) }
                return t
            }
        })
        // world.flag(id): whether the declared world flag is set (game worldFlags), or nil when it is not declared.
        world.set("flag", object : OneArgFunction() {
            override fun call(arg: LuaValue?): LuaValue? {
                val on = worldView.worldFlag(arg?.checkjstring() ?: return LuaValue.NIL) ?: return LuaValue.NIL
                return LuaValue.valueOf(on)
            }
        })
        // world.set_flag(id, on): sets (on true or omitted) or clears a declared world flag; its map areas follow for everyone.
        world.set("set_flag", object : TwoArgFunction() {
            override fun call(a: LuaValue?, b: LuaValue?): LuaValue? {
                val id = a?.checkjstring() ?: return LuaValue.NIL
                effectsOut.add(ScriptEffect.SetWorldFlag(id, b == null || b.isnil() || b.toboolean()))
                return LuaValue.NIL
            }
        })
        world.set("give_gift", object : ThreeArgFunction() {
            override fun call(a: LuaValue?, b: LuaValue?, c: LuaValue?): LuaValue? {
                effectsOut.add(ScriptEffect.GiveGift(a?.checkjstring() ?: return LuaValue.NIL, b?.checkint() ?: return LuaValue.NIL, c?.checkint() ?: return LuaValue.NIL))
                return LuaValue.NIL
            }
        })
        world.set("add_friendship", object : ThreeArgFunction() {
            override fun call(a: LuaValue?, b: LuaValue?, c: LuaValue?): LuaValue? {
                effectsOut.add(ScriptEffect.AddFriendship(a?.checkjstring() ?: return LuaValue.NIL, b?.checkint() ?: return LuaValue.NIL, c?.checkint() ?: return LuaValue.NIL))
                return LuaValue.NIL
            }
        })
        world.set("open_shop", object : TwoArgFunction() {
            override fun call(a: LuaValue?, b: LuaValue?): LuaValue? {
                effectsOut.add(ScriptEffect.OpenShop(a?.checkjstring() ?: return LuaValue.NIL, b?.checkint() ?: return LuaValue.NIL))
                return LuaValue.NIL
            }
        })
        // world.run_command(playerId, {_type = "start_quest", questId = 3}): runs any event command for a player (E11), the
        // same JSON shape as event files; a list of commands runs in order. The named calls below are shorthands for it.
        world.set("run_command", object : TwoArgFunction() {
            override fun call(a: LuaValue?, b: LuaValue?): LuaValue? {
                val playerId = a?.checkjstring() ?: return LuaValue.NIL
                effectsOut.add(ScriptEffect.RunEventCommands(playerId, eventCommandsOf(b ?: LuaValue.NIL)))
                return LuaValue.NIL
            }
        })
        for ((luaName, spec) in EVENT_COMMAND_SHORTHANDS) {
            val (type, fields) = spec
            world.set(luaName, object : VarArgFunction() {
                override fun invoke(args: Varargs): Varargs {
                    val playerId = args.checkjstring(1)
                    val obj = buildMap<String, kotlinx.serialization.json.JsonElement> {
                        put("_type", kotlinx.serialization.json.JsonPrimitive(type))
                        fields.forEachIndexed { i, f -> val v = args.arg(i + 2); if (!v.isnil()) put(f, luaToJson(v)) }
                    }
                    effectsOut.add(ScriptEffect.RunEventCommands(playerId, listOf(decodeEventCommand(kotlinx.serialization.json.JsonObject(obj)))))
                    return LuaValue.NIL
                }
            })
        }
        // world.play_sound(playerId, soundId): plays an SFX clip for one player.
        world.set("play_sound", object : TwoArgFunction() {
            override fun call(a: LuaValue?, b: LuaValue?): LuaValue? {
                val playerId = a?.checkjstring() ?: return LuaValue.NIL
                val soundId = b?.checkjstring() ?: return LuaValue.NIL
                if (soundId.isNotBlank()) effectsOut.add(ScriptEffect.PlaySound(playerId, soundId))
                return LuaValue.NIL
            }
        })
        // world.play_music(playerId, trackId, [fadeMs]): crossfades BGM for one player (empty trackId restores default).
        world.set("play_music", object : ThreeArgFunction() {
            override fun call(a: LuaValue?, b: LuaValue?, c: LuaValue?): LuaValue? {
                val playerId = a?.checkjstring() ?: return LuaValue.NIL
                val trackId = if (b == null || b.isnil()) "" else b.checkjstring().orEmpty()
                val fadeMs = if (c == null || c.isnil()) 1200 else c.checkint().coerceIn(0, 10_000)
                effectsOut.add(ScriptEffect.PlayMusic(playerId, trackId, fadeMs, restoreDefault = trackId.isEmpty()))
                return LuaValue.NIL
            }
        })
        // world.play_ambient(playerId, trackId, [fadeMs]): crossfades ambient audio for one player (empty restores default).
        world.set("play_ambient", object : ThreeArgFunction() {
            override fun call(a: LuaValue?, b: LuaValue?, c: LuaValue?): LuaValue? {
                val playerId = a?.checkjstring() ?: return LuaValue.NIL
                val trackId = if (b == null || b.isnil()) "" else b.checkjstring().orEmpty()
                val fadeMs = if (c == null || c.isnil()) 1200 else c.checkint().coerceIn(0, 10_000)
                effectsOut.add(ScriptEffect.PlayAmbient(playerId, trackId, fadeMs, restoreDefault = trackId.isEmpty()))
                return LuaValue.NIL
            }
        })
        world.set("get_home", object : OneArgFunction() {
            override fun call(arg: LuaValue?): LuaValue? {
                val h = worldView.homeOf(arg?.checkjstring() ?: return LuaValue.NIL) ?: return LuaValue.NIL
                val t = LuaValue.tableOf()
                t.set("owner_id", LuaValue.valueOf(h.ownerId))
                t.set("tier", LuaValue.valueOf(h.tier))
                t.set("access", LuaValue.valueOf(h.access))
                t.set("object_count", LuaValue.valueOf(h.objectCount))
                t.set("max_objects", LuaValue.valueOf(h.maxObjects))
                val inv = LuaValue.tableOf()
                h.invitedIds.forEachIndexed { idx, id -> inv.set(idx + 1, LuaValue.valueOf(id)) }
                t.set("invited", inv)
                return t
            }
        })
        world.set("home_owner", object : OneArgFunction() {
            override fun call(arg: LuaValue?): LuaValue? {
                val owner = worldView.homeOwnerOnMap(arg?.checkint() ?: return LuaValue.NIL) ?: return LuaValue.NIL
                return LuaValue.valueOf(owner)
            }
        })
        world.set("ensure_home", object : TwoArgFunction() {
            override fun call(a: LuaValue?, b: LuaValue?): LuaValue? {
                val ownerId = a?.checkjstring() ?: return LuaValue.NIL
                val tier = if (b == null || b.isnil()) 1 else b.checkint()
                effectsOut.add(ScriptEffect.EnsureHome(ownerId, tier))
                return LuaValue.NIL
            }
        })
        world.set("enter_home", object : TwoArgFunction() {
            override fun call(a: LuaValue?, b: LuaValue?): LuaValue? {
                effectsOut.add(ScriptEffect.EnterHome(a?.checkjstring() ?: return LuaValue.NIL, b?.checkjstring() ?: return LuaValue.NIL))
                return LuaValue.NIL
            }
        })
        world.set("leave_home", object : OneArgFunction() {
            override fun call(a: LuaValue?): LuaValue? {
                effectsOut.add(ScriptEffect.LeaveHome(a?.checkjstring() ?: return LuaValue.NIL))
                return LuaValue.NIL
            }
        })
        world.set("set_home_access", object : TwoArgFunction() {
            override fun call(a: LuaValue?, b: LuaValue?): LuaValue? {
                effectsOut.add(ScriptEffect.SetHomeAccess(a?.checkjstring() ?: return LuaValue.NIL, b?.checkjstring() ?: return LuaValue.NIL))
                return LuaValue.NIL
            }
        })
        world.set("invite_to_home", object : TwoArgFunction() {
            override fun call(a: LuaValue?, b: LuaValue?): LuaValue? {
                effectsOut.add(ScriptEffect.InviteToHome(a?.checkjstring() ?: return LuaValue.NIL, b?.checkjstring() ?: return LuaValue.NIL))
                return LuaValue.NIL
            }
        })
        world.set("uninvite_from_home", object : TwoArgFunction() {
            override fun call(a: LuaValue?, b: LuaValue?): LuaValue? {
                effectsOut.add(ScriptEffect.UninviteFromHome(a?.checkjstring() ?: return LuaValue.NIL, b?.checkjstring() ?: return LuaValue.NIL))
                return LuaValue.NIL
            }
        })
        world.set("upgrade_home", object : TwoArgFunction() {
            override fun call(a: LuaValue?, b: LuaValue?): LuaValue? {
                effectsOut.add(ScriptEffect.UpgradeHome(a?.checkjstring() ?: return LuaValue.NIL, b?.checkint() ?: return LuaValue.NIL))
                return LuaValue.NIL
            }
        })
        world.set("claim_allows", object : TwoArgFunction() {
            override fun call(a: LuaValue?, b: LuaValue?): LuaValue? {
                val ownerId = a?.checkjstring() ?: return LuaValue.valueOf(false)
                val targetId = b?.checkjstring() ?: return LuaValue.valueOf(false)
                return LuaValue.valueOf(worldView.claimAllows(ownerId, targetId))
            }
        })
        world.set("weather", object : OneArgFunction() {
            override fun call(arg: LuaValue?): LuaValue? {
                val mapId = arg?.checkint() ?: return LuaValue.NIL
                val (type, intensity) = worldView.weatherAt(mapId)
                val t = LuaValue.tableOf()
                t.set("type", LuaValue.valueOf(type))
                t.set("intensity", LuaValue.valueOf(intensity.toDouble()))
                return t
            }
        })
        world.set("regions_at", object : ThreeArgFunction() {
            override fun call(arg1: LuaValue?, arg2: LuaValue?, arg3: LuaValue?): LuaValue {
                val ids = worldView.regionsAt(arg1!!.checkint(), arg2!!.checkint(), arg3!!.checkint())
                val t = LuaValue.tableOf()
                ids.forEachIndexed { i, id -> t.set(i + 1, LuaValue.valueOf(id)) }
                return t
            }
        })
        world.set("in_region", object : TwoArgFunction() {
            override fun call(arg1: LuaValue?, arg2: LuaValue?): LuaValue =
                LuaValue.valueOf(worldView.playerInRegion(arg1!!.checkjstring() ?: "", arg2!!.checkjstring() ?: "")) ?: LuaValue.FALSE
        })
        world.set("spawn_npc", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val mapId = args.checkint(1)
                val npcId = args.checkint(2)
                val x = args.checkint(3)
                val y = args.checkint(4)
                val opts = if (args.istable(5)) args.checktable(5) else null
                val name = opts?.get("id")?.takeIf { !it.isnil() }?.tojstring() ?: "${worldView.currentTick}-${spawnCounter++}-${worldView.random(1, 999_999)}"
                val variant = opts?.get("variant")?.takeIf { !it.isnil() }?.tojstring()
                val instanceId = "spawn-$mapId-$name"
                effectsOut.add(ScriptEffect.SpawnNpc(mapId, npcId, x, y, instanceId, variant))
                return LuaValue.valueOf(instanceId)
            }
        })
        world.set("remove_npc", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                effectsOut.add(ScriptEffect.RemoveNpc(args.checkint(1), args.checkjstring(2)))
                return LuaValue.NIL
            }
        })

        // world.despawn_npcs(map_id [, npc_id]): remove monsters (all, or one kind) without loot; world.reset_map(map_id): fresh monsters, nodes, no loot.
        world.set("despawn_npcs", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                effectsOut.add(ScriptEffect.DespawnNpcs(args.checkint(1), args.optint(2, 0)))
                return LuaValue.NIL
            }
        })
        world.set("reset_map", object : OneArgFunction() {
            override fun call(arg: LuaValue?): LuaValue? {
                effectsOut.add(ScriptEffect.ResetMap(arg?.checkint() ?: return LuaValue.NIL))
                return LuaValue.NIL
            }
        })

        world.set("broadcast", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val msg = args.checkjstring(1)
                val mapId = if (args.isnil(2) || args.isnoneornil(2)) null else args.toint(2)
                val colorHex = args.optjstring(3, "#E2E8F0") ?: "#E2E8F0"
                effectsOut.add(ScriptEffect.BroadcastMessage(msg, mapId, colorHex))
                return LuaValue.NIL
            }
        })

        // world.npc_say(map_id, instance_id, message, [color]): the NPC speaks in map chat, with a speech bubble over it.
        world.set("npc_say", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val mapId = args.checkint(1)
                val instanceId = args.checkjstring(2)
                val msg = args.checkjstring(3)
                val colorHex = args.optjstring(4, "#E2E8F0") ?: "#E2E8F0"
                effectsOut.add(ScriptEffect.NpcSay(mapId, instanceId, msg, colorHex))
                return LuaValue.NIL
            }
        })

        world.set("send_message", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val playerId = args.checkjstring(1)
                val msg = args.checkjstring(2)
                val colorHex = args.optjstring(3, "#E2E8F0") ?: "#E2E8F0"
                effectsOut.add(ScriptEffect.SendPlayerMessage(playerId, msg, colorHex))
                return LuaValue.NIL
            }
        })

        world.set("floating_text", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val mapId = args.checkint(1)
                val x = args.checkint(2)
                val y = args.checkint(3)
                val text = args.checkjstring(4)
                val category = args.optjstring(5, "script") ?: "script"
                val colorHex = args.optjstring(6, "#FACC15") ?: "#FACC15"
                effectsOut.add(ScriptEffect.EmitFloatingText(mapId, x, y, text, category, colorHex))
                return LuaValue.NIL
            }
        })

        world.set("animation", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val mapId = args.checkint(1)
                val x = args.checkint(2)
                val y = args.checkint(3)
                val animId = args.checkint(4)
                val soundId = args.optjstring(5, "") ?: ""
                effectsOut.add(ScriptEffect.TriggerAnimation(mapId, x, y, animId, soundId))
                return LuaValue.NIL
            }
        })

        world.set("skill_effect", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val mapId = args.checkint(1)
                val effect = args.checkjstring(2)
                val fromX = (args.checkdouble(3).toFloat() + 0.5f) * 32f
                val fromY = (args.checkdouble(4).toFloat() + 0.5f) * 32f
                val toX = (args.checkdouble(5).toFloat() + 0.5f) * 32f
                val toY = (args.checkdouble(6).toFloat() + 0.5f) * 32f
                val radius = args.optdouble(7, 24.0).toFloat()
                val spanTicks = args.optint(8, 8)
                effectsOut.add(ScriptEffect.EmitSkillEffect(mapId, effect, fromX, fromY, toX, toY, radius, spanTicks))
                return LuaValue.NIL
            }
        })

        world.set("spawn_projectile", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val mapId = args.checkint(1)
                val sourceEntityId = args.checkjstring(2)
                val isFromPlayer = if (args.arg(3).isboolean()) args.arg(3).toboolean() else true
                val currentTileX = args.checkint(4)
                val currentTileY = args.checkint(5)
                val dirStr = args.optjstring(6, "DOWN") ?: "DOWN"
                val dir = Direction.entries.firstOrNull { it.name.equals(dirStr, ignoreCase = true) } ?: Direction.DOWN
                val remainingTiles = args.optint(7, 4)
                val damage = args.optint(8, 5)
                val spriteId = args.optint(9, 1)
                val ticksPerTile = args.optint(10, 1)
                val spellId = args.optint(11, 0)
                effectsOut.add(
                    ScriptEffect.SpawnProjectile(
                        mapId = mapId,
                        sourceEntityId = sourceEntityId,
                        isFromPlayer = isFromPlayer,
                        currentTileX = currentTileX,
                        currentTileY = currentTileY,
                        direction = dir,
                        remainingTiles = remainingTiles,
                        spriteId = spriteId,
                        damage = damage,
                        ticksPerTile = ticksPerTile,
                        spellId = spellId
                    )
                )
                return LuaValue.NIL
            }
        })

        // world.set_variable(player_id, name, value): a saved per-character number that HUD readouts can show.
        world.set("set_variable", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                effectsOut.add(ScriptEffect.SetPlayerVariable(args.checkjstring(1), args.checkjstring(2), args.checkint(3)))
                return LuaValue.NIL
            }
        })

        // world.send_mail(player_id, sender, subject, body, [item_id], [amount]): a letter from a story character or system.
        world.set("send_mail", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                effectsOut.add(
                    ScriptEffect.SendMail(
                        args.checkjstring(1), args.checkjstring(2), args.checkjstring(3), args.checkjstring(4),
                        args.optint(5, 0), args.optint(6, if (args.optint(5, 0) != 0) 1 else 0)
                    )
                )
                return LuaValue.NIL
            }
        })

        // world.set_companions(player_id, { npc_id, ... }): the companions travelling with the player (empty table = none).
        world.set("set_companions", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val table = args.checktable(2)
                val ids = (1..table.length()).mapNotNull { i -> table.get(i).takeIf { it.isint() }?.toint() }
                effectsOut.add(ScriptEffect.SetCompanions(args.checkjstring(1), ids))
                return LuaValue.NIL
            }
        })

        // world.set_run_seed(player_id, seed): the seed of the next generated floor this player opens, as `/seed`; 0 clears it.
        world.set("set_run_seed", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                effectsOut.add(ScriptEffect.SetRunSeed(args.checkjstring(1), args.checklong(2)))
                return LuaValue.NIL
            }
        })
        world.set("upgrade_gear", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                effectsOut.add(ScriptEffect.UpgradeGear(args.checkjstring(1), args.checkjstring(2), args.checkjstring(3)))
                return LuaValue.NIL
            }
        })

        world.set("award_xp", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val playerId = args.checkjstring(1)
                val amount = args.checklong(2)
                effectsOut.add(ScriptEffect.AwardExperience(playerId, amount))
                return LuaValue.NIL
            }
        })

        world.set("consume_vital", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val playerId = args.checkjstring(1)
                val vitalId = args.checkjstring(2)
                val amount = args.checkint(3)
                effectsOut.add(ScriptEffect.ConsumeVital(playerId, vitalId, amount))
                return LuaValue.NIL
            }
        })

        g.set("world", world)
        return world
    }

    /**
     * The tile functions of `world`: reading tiles (`get_tile`, `is_walkable`, `find_path`, `line_of_sight`) and changing them at
     * runtime (`set_tile`, `set_tile_attribute`, `restore_tile`, effects that need the `tiles` capability). Coordinates are tiles.
     */
    private fun bindTiles(world: LuaTable, worldView: ScriptWorldView, effectsOut: MutableList<ScriptEffect>) {
        // world.get_tile(map_id, x, y): { map_id, x, y, layers = { ground = { tileset, x, y, frames, speed_ms, frame_step, roof_group, flip_x, flip_y, rotation }, ... }, attributes = { ... },
        // attribute = { type = "blocked", ... }, tags = { door = true }, material, blocks, edited }, or nil off the map.
        world.set("get_tile", object : ThreeArgFunction() {
            override fun call(a: LuaValue?, b: LuaValue?, c: LuaValue?): LuaValue? =
                worldView.getTile(a?.checkint() ?: return LuaValue.NIL, b?.checkint() ?: return LuaValue.NIL, c?.checkint() ?: return LuaValue.NIL)
                    ?.let(::tileToTable) ?: LuaValue.NIL
        })
        world.set("is_walkable", object : ThreeArgFunction() {
            override fun call(a: LuaValue?, b: LuaValue?, c: LuaValue?): LuaValue? =
                LuaValue.valueOf(worldView.isWalkable(a?.checkint() ?: return LuaValue.FALSE, b?.checkint() ?: return LuaValue.FALSE, c?.checkint() ?: return LuaValue.FALSE))
        })
        // world.find_path(map_id, from_x, from_y, to_x, to_y, [max_nodes]): { {x=, y=}, ... } without the start, or nil.
        world.set("find_path", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val maxNodes = args.optint(6, com.morgana.domain.script.ScriptTileQueries.DEFAULT_PATH_NODES)
                val path = worldView.findPath(args.checkint(1), args.checkint(2), args.checkint(3), args.checkint(4), args.checkint(5), maxNodes)
                    ?: return LuaValue.NIL
                val out = LuaValue.tableOf(path.size, 0)
                path.forEachIndexed { i, step ->
                    val t = LuaValue.tableOf()
                    t.set("x", LuaValue.valueOf(step.x))
                    t.set("y", LuaValue.valueOf(step.y))
                    out.set(i + 1, t)
                }
                return out
            }
        })
        world.set("line_of_sight", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs =
                LuaValue.valueOf(worldView.lineOfSight(args.checkint(1), args.checkint(2), args.checkint(3), args.checkint(4), args.checkint(5))) ?: LuaValue.FALSE
        })
        // world.set_tile(map_id, x, y, layer, { tileset =, x =, y =, frames =, speed_ms =, frame_step =, roof_group =, flip_x =, flip_y =, rotation = }) or nil to clear the layer.
        world.set("set_tile", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val layer = layerOf(args.checkjstring(4))
                val spec = args.arg(5)
                val placement = if (spec == null || spec.isnil()) null else placementOf(spec.checktable() ?: throw LuaError("world.set_tile: give a tile table or nil"))
                effectsOut.add(ScriptEffect.SetTileLayer(args.checkint(1), args.checkint(2), args.checkint(3), layer, placement))
                return LuaValue.NIL
            }
        })
        // world.set_tile_attribute(map_id, x, y, "blocked") or (..., { type = "warp", targetMapId = 2, targetX = 3, targetY = 4 }).
        world.set("set_tile_attribute", object : VarArgFunction() {
            override fun invoke(args: Varargs): Varargs {
                val attribute = try {
                    com.morgana.domain.script.ScriptTileAttributes.fromTree(luaToTree(args.arg(4) ?: LuaValue.NIL))
                } catch (e: IllegalArgumentException) {
                    throw LuaError("world.set_tile_attribute: ${e.message}")
                }
                val type = com.morgana.domain.script.ScriptTileAttributes.typeOf(attribute)
                if (type in com.morgana.domain.script.ScriptTileAttributes.NOT_SETTABLE) {
                    throw LuaError("world.set_tile_attribute: $type tiles are laid out when a map loads and cannot be set by a script")
                }
                effectsOut.add(ScriptEffect.SetTileAttribute(args.checkint(1), args.checkint(2), args.checkint(3), attribute))
                return LuaValue.NIL
            }
        })
        world.set("restore_tile", object : ThreeArgFunction() {
            override fun call(a: LuaValue?, b: LuaValue?, c: LuaValue?): LuaValue? {
                effectsOut.add(ScriptEffect.RestoreTile(a?.checkint() ?: return LuaValue.NIL, b?.checkint() ?: return LuaValue.NIL, c?.checkint() ?: return LuaValue.NIL))
                return LuaValue.NIL
            }
        })
    }

    private fun layerOf(name: String): com.morgana.domain.map.MapLayer =
        com.morgana.domain.map.MapLayer.entries.firstOrNull { it.name.equals(name, ignoreCase = true) }
            ?: throw LuaError("unknown layer '$name' (use ${com.morgana.domain.map.MapLayer.entries.joinToString { it.name.lowercase() }})")

    private fun placementOf(t: LuaValue): com.morgana.domain.map.TilePlacement {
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
    fun tileToTable(tile: com.morgana.domain.script.ScriptTileSnapshot): LuaTable {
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
    fun luaToTree(v: LuaValue, depth: Int = 0): Any? = when {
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
    fun treeToLua(tree: Any?): LuaValue? = when (tree) {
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
        "move_npc" to ("move_npc" to listOf("npcId", "direction", "steps", "faceOnly")),
        "text_input" to ("text_input" to listOf("prompt", "variableId", "scope", "isNumeric", "defaultValue", "maxLength")),
        "show_message" to ("message" to listOf("text")),
        "wait_ticks" to ("wait" to listOf("ticks"))
    )

    private val EVENT_JSON = kotlinx.serialization.json.Json { classDiscriminator = "_type"; ignoreUnknownKeys = false }

    /** A Lua value as JSON: tables with keys 1..n are arrays, other tables objects; whole numbers stay whole. */
    fun luaToJson(v: LuaValue): kotlinx.serialization.json.JsonElement = when {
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
    fun decodeEventCommand(json: kotlinx.serialization.json.JsonElement): com.morgana.domain.event.EventCommand = try {
        EVENT_JSON.decodeFromJsonElement(com.morgana.domain.event.EventCommand.serializer(), json)
    } catch (e: Exception) {
        throw LuaError("not a valid event command: ${e.message?.lineSequence()?.firstOrNull()?.take(160)}")
    }

    /** A command table, or a list of them, as event commands. */
    fun eventCommandsOf(v: LuaValue): List<com.morgana.domain.event.EventCommand> {
        val json = luaToJson(v)
        return if (json is kotlinx.serialization.json.JsonArray) json.map(::decodeEventCommand) else listOf(decodeEventCommand(json))
    }

    /** A Lua table of string, number and boolean values as the string map scripts store (numbers and booleans become text). */
    fun tableToStringMap(table: LuaValue): Map<String, String> {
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
    fun scheduleToTable(s: com.morgana.domain.script.ScriptScheduleTrigger): LuaTable {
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

    fun objectToTable(o: com.morgana.domain.script.ScriptObjectSnapshot): LuaTable {
        val t = LuaValue.tableOf()
        t.set("id", LuaValue.valueOf(o.id))
        t.set("kind", LuaValue.valueOf(o.kind))
        t.set("map_id", LuaValue.valueOf(o.mapId))
        t.set("x", LuaValue.valueOf(o.x))
        t.set("y", LuaValue.valueOf(o.y))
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
    fun skillHitToTable(h: com.morgana.domain.script.ScriptSkillHit): LuaTable {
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

    fun playerToTable(p: ScriptPlayerSnapshot): LuaTable {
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

    fun npcToTable(n: ScriptNpcSnapshot): LuaTable {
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

    fun entityToTable(e: ScriptEntitySnapshot): LuaTable {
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
}
