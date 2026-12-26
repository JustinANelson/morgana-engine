package com.morgana.script.luak

import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.script.ScriptEntitySnapshot
import com.morgana.domain.script.ScriptNpcSnapshot
import com.morgana.domain.script.ScriptPlayerSnapshot
import com.morgana.domain.script.ScriptWindow
import com.morgana.domain.script.ScriptWindowBar
import com.morgana.domain.script.ScriptWindowButton
import com.morgana.domain.script.ScriptWindowCard
import com.morgana.domain.script.ScriptWindowInput
import com.morgana.domain.script.ScriptWindowRow
import com.morgana.domain.script.ScriptWindowTab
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

        // world.bag(player_id): the filled bag slots in order, each { slot (from 1), item_id, amount, plus, rarity }; empty for an unknown player.
        world.set("bag", object : OneArgFunction() {
            override fun call(arg: LuaValue?): LuaValue? {
                val slots = worldView.bag(arg?.checkjstring() ?: return LuaValue.NIL)
                val arr = LuaValue.tableOf(slots.size, 0)
                slots.forEachIndexed { i, s ->
                    val t = LuaValue.tableOf()
                    t.set("slot", LuaValue.valueOf(s.slot + 1))
                    t.set("item_id", LuaValue.valueOf(s.itemId))
                    t.set("amount", LuaValue.valueOf(s.amount))
                    t.set("plus", LuaValue.valueOf(s.plus))
                    t.set("rarity", LuaValue.valueOf(s.rarity))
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
                table.set("tier", LuaValue.valueOf(m.tier))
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

        // world.open_window(player_id, { name, title, layout, closable, tabs, bars, cards, card_columns, lines, rows, buttons, inputs, hook }): see docs/API_REFERENCE.md.
        world.set("open_window", object : TwoArgFunction() {
            override fun call(arg1: LuaValue?, arg2: LuaValue?): LuaValue? {
                val playerId = arg1?.checkjstring() ?: return LuaValue.NIL
                val t = arg2?.checktable() ?: return LuaValue.NIL
                fun str(v: LuaValue, key: String, def: String = ""): String {
                    val x = v.get(key) ?: return def
                    return if (x.isnil()) def else x.tojstring() ?: def
                }
                fun int(v: LuaValue, k1: String, k2: String = "", def: Int = 0): Int {
                    val x = v.get(k1)?.takeUnless { it.isnil() } ?: if (k2.isNotEmpty()) v.get(k2) else null
                    return if (x == null || x.isnil()) def else x.tojstring()?.toDoubleOrNull()?.toInt() ?: def
                }
                fun bool(v: LuaValue, key: String, def: Boolean): Boolean =
                    v.get(key)?.let { e -> if (e.isnil()) def else e.toboolean() } ?: def
                fun list(key: String): List<LuaValue> {
                    val arr = t.get(key) ?: return emptyList()
                    if (!arr.istable()) return emptyList()
                    return (1..arr.length()).mapNotNull { arr.get(it) }.filter { !it.isnil() }
                }
                val window = ScriptWindow(
                    name = str(t, "name", "window"),
                    title = str(t, "title"),
                    lines = list("lines").map { it.tojstring() ?: "" },
                    rows = list("rows").filter { it.istable() }.map {
                        ScriptWindowRow(
                            label = str(it, "label"), value = str(it, "value"), action = str(it, "action"),
                            iconId = int(it, "icon_id", "iconId"), spriteId = int(it, "sprite_id", "spriteId"),
                            barValue = int(it, "bar_value", "barValue", -1), barMax = int(it, "bar_max", "barMax"),
                            barColor = str(it, "bar_color").ifEmpty { str(it, "barColor") },
                            badge = str(it, "badge"), badgeColor = str(it, "badge_color").ifEmpty { str(it, "badgeColor") },
                            color = str(it, "color")
                        )
                    },
                    buttons = list("buttons").filter { it.istable() }.map {
                        ScriptWindowButton(
                            id = str(it, "id"), label = str(it, "label"), enabled = bool(it, "enabled", true),
                            color = str(it, "color"), iconId = int(it, "icon_id", "iconId")
                        )
                    },
                    inputs = list("inputs").filter { it.istable() }.map {
                        ScriptWindowInput(str(it, "id"), str(it, "label"), str(it, "hint"), str(it, "initial"), int(it, "max", "maxLength", 100))
                    },
                    hook = str(t, "hook"),
                    layout = str(t, "layout", "modal"),
                    closable = bool(t, "closable", true),
                    tabs = list("tabs").filter { it.istable() }.map {
                        ScriptWindowTab(str(it, "id"), str(it, "label"), bool(it, "active", false))
                    },
                    bars = list("bars").filter { it.istable() }.map {
                        ScriptWindowBar(str(it, "label"), int(it, "value"), int(it, "max", "", 100), str(it, "color"), str(it, "text"))
                    },
                    cards = list("cards").filter { it.istable() }.map {
                        ScriptWindowCard(
                            id = str(it, "id"), title = str(it, "title"), subtitle = str(it, "subtitle"),
                            badge = str(it, "badge"), badgeColor = str(it, "badge_color").ifEmpty { str(it, "badgeColor") },
                            iconId = int(it, "icon_id", "iconId"), spriteId = int(it, "sprite_id", "spriteId"),
                            barValue = int(it, "bar_value", "barValue", -1), barMax = int(it, "bar_max", "barMax"),
                            barColor = str(it, "bar_color").ifEmpty { str(it, "barColor") },
                            color = str(it, "color"), action = str(it, "action"),
                            selected = bool(it, "selected", false), enabled = bool(it, "enabled", true)
                        )
                    },
                    cardColumns = int(t, "card_columns", "cardColumns"),
                    canvasNodes = LuakSandboxWindowParser.parseCanvasNodes(t),
                    canvasWidth = LuakSandboxWindowParser.canvasWidth(t),
                    canvasHeight = LuakSandboxWindowParser.canvasHeight(t),
                    backdrop = LuakSandboxWindowParser.backdrop(t)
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
                // Bag slots count from 1 in Lua, as world.bag gives them.
                val slot = if (args.isnoneornil(4)) null else args.checkint(4) - 1
                effectsOut.add(ScriptEffect.RemoveItem(playerId, itemId, amount, slot))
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

        bindWorldExtended(world, worldView, effectsOut)
        g.set("world", world)
        return world
    }

    internal fun layerOf(name: String): com.morgana.domain.map.MapLayer = layerOfImpl(name)
    internal fun placementOf(t: LuaValue): com.morgana.domain.map.TilePlacement = placementOfImpl(t)
    fun tileToTable(tile: com.morgana.domain.script.ScriptTileSnapshot): LuaTable = tileToTableImpl(tile)
    fun luaToTree(v: LuaValue, depth: Int = 0): Any? = luaToTreeImpl(v, depth)
    fun treeToLua(tree: Any?): LuaValue? = treeToLuaImpl(tree)
    fun luaToJson(v: LuaValue): kotlinx.serialization.json.JsonElement = luaToJsonImpl(v)
    fun decodeEventCommand(json: kotlinx.serialization.json.JsonElement): com.morgana.domain.event.EventCommand = decodeEventCommandImpl(json)
    fun eventCommandsOf(v: LuaValue): List<com.morgana.domain.event.EventCommand> = eventCommandsOfImpl(v)
    fun tableToStringMap(table: LuaValue): Map<String, String> = tableToStringMapImpl(table)
    fun scheduleToTable(s: com.morgana.domain.script.ScriptScheduleTrigger): LuaTable = scheduleToTableImpl(s)
    fun objectToTable(o: com.morgana.domain.script.ScriptObjectSnapshot): LuaTable = objectToTableImpl(o)
    fun skillHitToTable(h: com.morgana.domain.script.ScriptSkillHit): LuaTable = skillHitToTableImpl(h)
    fun playerToTable(p: ScriptPlayerSnapshot): LuaTable = playerToTableImpl(p)
    fun npcToTable(n: ScriptNpcSnapshot): LuaTable = npcToTableImpl(n)
    fun entityToTable(e: ScriptEntitySnapshot): LuaTable = entityToTableImpl(e)
}
