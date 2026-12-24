package com.morgana.script.luak

import com.morgana.domain.script.ScriptBudget
import com.morgana.domain.script.ScriptCombatHooks
import com.morgana.domain.script.ScriptCommandDefinition
import com.morgana.domain.script.ScriptCommandResult
import com.morgana.domain.script.ScriptCompilationResult
import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.script.ScriptEvalResult
import com.morgana.domain.sim.ModuleRegistry
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.script.ScriptActionGateHook
import com.morgana.domain.script.ScriptActivity
import com.morgana.domain.script.ScriptCombatObserverHook
import com.morgana.domain.script.ScriptFightHook
import com.morgana.domain.script.ScriptHealthStatus
import com.morgana.domain.script.ScriptInterruptHook
import com.morgana.domain.script.ScriptItemSubject
import com.morgana.domain.script.ScriptItemUseHook
import com.morgana.domain.script.ScriptItemUseResult
import com.morgana.domain.script.ScriptKillHook
import com.morgana.domain.script.ScriptBossHook
import com.morgana.domain.script.ScriptObjectGateHook
import com.morgana.domain.script.ScriptObjectUseHook
import com.morgana.domain.script.ScriptScheduleHook
import com.morgana.domain.script.ScriptTickHook
import com.morgana.domain.script.ScriptWarpHook
import com.morgana.domain.script.ScriptWarpRuling
import com.morgana.domain.script.ScriptTickStage
import com.morgana.domain.script.ScriptMonsterHook
import com.morgana.domain.script.ScriptPlayerSnapshot
import com.morgana.domain.script.ScriptPluginManifest
import com.morgana.domain.script.ScriptRequirementHook
import com.morgana.domain.script.ScriptVariantMultipliers
import com.morgana.domain.script.ScriptRegistry
import com.morgana.domain.script.ScriptRuntime
import com.morgana.domain.script.ScriptWorldView
import net.blueva.luak.Budget
import net.blueva.luak.Globals
import net.blueva.luak.LuaError
import net.blueva.luak.LuaFunction
import net.blueva.luak.LuaTable
import net.blueva.luak.LuaValue
import net.blueva.luak.Prototype
import net.blueva.luak.Varargs
import net.blueva.luak.lib.OneArgFunction
import net.blueva.luak.lib.TwoArgFunction
import net.blueva.luak.lib.VarArgFunction
import org.slf4j.LoggerFactory


internal fun LuakScriptRuntime.bindRegistrar(g: Globals, moduleId: String) {
    val reg = LuaValue.tableOf()

    reg.set("command", object : VarArgFunction() {
        override fun invoke(args: Varargs): Varargs {
            val name = args.checkjstring(1)
            val desc = args.optjstring(2, "") ?: ""
            val minAccess = args.optint(3, 0)
            val handlerFn = args.checkfunction(4)

            registry.registerCommand(
                ScriptCommandDefinition(
                    name = name,
                    description = desc,
                    minAccessLevel = minAccess,
                    handler = { player, cmdArgs, worldView ->
                        executeCommand(moduleId, handlerFn, player, cmdArgs, worldView)
                    }
                )
            )
            return LuaValue.NIL
        }
    })

    reg.set("formula", object : TwoArgFunction() {
        override fun call(arg1: LuaValue?, arg2: LuaValue?): LuaValue? {
            val name = arg1?.checkjstring() ?: return LuaValue.NIL
            val formulaFn = arg2?.checkfunction() ?: return LuaValue.NIL

            registry.registerFormula(name) { params, worldView ->
                executeFormula(moduleId, formulaFn, params, worldView)
            }
            return LuaValue.NIL
        }
    })

    reg.set("event_command", object : TwoArgFunction() {
        override fun call(arg1: LuaValue?, arg2: LuaValue?): LuaValue? {
            val commandId = arg1?.checkjstring() ?: return LuaValue.NIL
            val handlerFn = arg2?.checkfunction() ?: return LuaValue.NIL

            registry.registerEventCommand(commandId) { player, eventId, params, worldView ->
                executeEventCommand(moduleId, handlerFn, player, eventId, params, worldView)
            }
            return LuaValue.NIL
        }
    })

    reg.set("event_condition", object : TwoArgFunction() {
        override fun call(arg1: LuaValue?, arg2: LuaValue?): LuaValue? {
            val conditionId = arg1?.checkjstring() ?: return LuaValue.NIL
            val predFn = arg2?.checkfunction() ?: return LuaValue.NIL

            registry.registerEventCondition(conditionId) { player, eventId, params, worldView ->
                executeEventCondition(moduleId, predFn, player, eventId, params, worldView)
            }
            return LuaValue.NIL
        }
    })

    reg.set("action", object : TwoArgFunction() {
        override fun call(arg1: LuaValue?, arg2: LuaValue?): LuaValue? {
            val actionId = arg1?.checkjstring() ?: return LuaValue.NIL
            val handlerFn = arg2?.checkfunction() ?: return LuaValue.NIL

            registry.registerAction(actionId) { characterId, params, worldView ->
                executeAction(moduleId, handlerFn, characterId, params, worldView)
            }
            return LuaValue.NIL
        }
    })

    reg.set("combat", object : OneArgFunction() {
        override fun call(arg: LuaValue?): LuaValue? {
            val table = arg?.checktable() ?: return LuaValue.NIL
            val onAttack = table.get("on_attack")
            val onAttackFn = if (onAttack != null && onAttack.isfunction()) onAttack as LuaFunction else null

            val onCast = table.get("on_cast")
            val onCastFn = if (onCast != null && onCast.isfunction()) onCast as LuaFunction else null

            val onTickProj = table.get("on_tick_projectiles")
            val onTickProjFn = if (onTickProj != null && onTickProj.isfunction()) onTickProj as LuaFunction else null

            val onTickPlayers = table.get("on_tick_players")
            val onTickPlayersFn = if (onTickPlayers != null && onTickPlayers.isfunction()) onTickPlayers as LuaFunction else null

            val handleAction = table.get("handle_action")
            val handleActionFn = if (handleAction != null && handleAction.isfunction()) handleAction as LuaFunction else null

            registry.registerCombatHooks(
                ScriptCombatHooks(
                    onPlayerAttack = onAttackFn?.let { fn ->
                        { charId, worldView -> executeCombatAttack(moduleId, fn, charId, worldView) }
                    },
                    onPlayerCastSpell = onCastFn?.let { fn ->
                        { charId, spellId, targetId, tx, ty, worldView ->
                            executeCombatCast(moduleId, fn, charId, spellId, targetId, tx, ty, worldView)
                        }
                    },
                    onTickProjectiles = onTickProjFn?.let { fn ->
                        { worldView -> executeCombatTick(moduleId, fn, worldView) }
                    },
                    onTickPlayers = onTickPlayersFn?.let { fn ->
                        { worldView -> executeCombatTick(moduleId, fn, worldView) }
                    },
                    handleAction = handleActionFn?.let { fn ->
                        { charId, actionId, params, worldView ->
                            executeCombatAction(moduleId, fn, charId, actionId, params, worldView)
                        }
                    }
                )
            )
            return LuaValue.NIL
        }
    })

    reg.set("plugin", object : OneArgFunction() {
        override fun call(arg: LuaValue?): LuaValue? {
            val t = arg?.checktable() ?: return LuaValue.NIL
            val id = t.get("id")?.checkjstring() ?: throw LuaError("register.plugin: id is required")
            if (!LuakScriptRuntime.PLUGIN_ID.matches(id)) throw LuaError("register.plugin: id '$id' must be 2-32 characters: lowercase letters, digits, - and _, starting with a letter")
            val replaces = stringList(t.get("replaces"), "register.plugin replaces")
            replaces.firstOrNull { OptionalModule.fromConfigKey(it) == null || it == OptionalModule.LUA_PLUGINS.configKey }?.let {
                throw LuaError("register.plugin: '$it' is not an engine system a plugin can replace (use a name from server.json modules, such as threat or promotion)")
            }
            val requires = stringList(t.get("requires"), "register.plugin requires")
            // Strict like server.json: a misspelt system name would otherwise count as "on" and the plugin would never be quiet.
            requires.firstOrNull { OptionalModule.fromConfigKey(it) == null && !ModuleRegistry.isCustomId(it) }?.let {
                throw LuaError("register.plugin: '$it' is not a system (use the names in server.json modules, such as parties or instancing)")
            }
            registry.registerPlugin(
                ScriptPluginManifest(
                    moduleId = moduleId,
                    id = id,
                    name = t.get("name")?.optjstring("") ?: "",
                    version = t.get("version")?.optjstring("") ?: "",
                    description = t.get("description")?.optjstring("") ?: "",
                    requires = requires.toSet(),
                    replaces = replaces.toSet()
                )
            )
            return LuaValue.NIL
        }
    })

    reg.set("requirement", object : OneArgFunction() {
        override fun call(arg: LuaValue?): LuaValue? {
            val fn = arg?.checkfunction() ?: return LuaValue.NIL
            registry.registerRequirementHook(
                ScriptRequirementHook(moduleId) { subject, player, view ->
                    runQuery(moduleId, budget.formulaInstructions, null, view) { world ->
                        val st = LuaValue.tableOf()
                        st.set("kind", LuaValue.valueOf(subject.kind))
                        st.set("id", LuaValue.valueOf(subject.id))
                        st.set("name", LuaValue.valueOf(subject.name))
                        st.set("level_req", LuaValue.valueOf(subject.levelReq))
                        val result = fn.call(st, LuakSandbox.playerToTable(player), world)
                        if (result != null && result.isstring()) result.tojstring() else null
                    }
                }
            )
            return LuaValue.NIL
        }
    })

    reg.set("may_fight", object : OneArgFunction() {
        override fun call(arg: LuaValue?): LuaValue? {
            val fn = arg?.checkfunction() ?: return LuaValue.NIL
            registry.registerFightHook(
                ScriptFightHook(moduleId) { attacker, defender, view ->
                    runQuery(moduleId, budget.formulaInstructions, null, view) { world ->
                        val r = fn.call(LuakSandbox.playerToTable(attacker), LuakSandbox.playerToTable(defender), world)
                        if (r != null && r.isboolean()) r.toboolean() else null
                    }
                }
            )
            return LuaValue.NIL
        }
    })

    reg.set("tick", object : OneArgFunction() {
        override fun call(arg: LuaValue?): LuaValue? {
            val spec = arg ?: return LuaValue.NIL
            val fn: LuaFunction
            var stage = ScriptTickStage.AFTER_EVENTS
            var every = 1
            if (spec.isfunction()) {
                fn = spec as LuaFunction
            } else {
                val t = spec.checktable() ?: throw LuaError("register.tick: give a function or a table")
                val run = t.get("run")
                if (run == null || !run.isfunction()) throw LuaError("register.tick: give a run function")
                fn = run as LuaFunction
                val st = t.get("stage")
                if (st != null && !st.isnil()) {
                    stage = st.tojstring() ?: ""
                    if (stage !in ScriptTickStage.ALL) throw LuaError("register.tick: stage must be one of ${ScriptTickStage.ALL.sorted().joinToString()}")
                }
                val ev = t.get("every")
                if (ev != null && !ev.isnil()) {
                    if (!ev.isnumber() || ev.toint() < 1 || ev.toint() > 72_000) throw LuaError("register.tick: every must be a number of ticks from 1 to 72000")
                    every = ev.toint()
                }
            }
            val atStage = stage
            val period = every
            registry.registerTickHook(
                ScriptTickHook(moduleId, atStage, period) { view ->
                    val effects = mutableListOf<ScriptEffect>()
                    runQuery(moduleId, budget.actionInstructions, emptyList(), view, effects) { w ->
                        fn.call(w)
                        effects.toList()
                    }
                }
            )
            return LuaValue.NIL
        }
    })

    reg.set("item_use", object : OneArgFunction() {
        override fun call(arg: LuaValue?): LuaValue? {
            val t = arg?.checktable() ?: return LuaValue.NIL
            val use = t.get("use")
            if (use == null || !use.isfunction()) throw LuaError("register.item_use: give a use function")
            val fn = use as LuaFunction
            val itemIds = intList(t.get("items"), "register.item_use items").toSet()
            registry.registerItemUseHook(
                ScriptItemUseHook(moduleId, itemIds) { item, player, slotIndex, view ->
                    val effects = mutableListOf<ScriptEffect>()
                    runQuery(moduleId, budget.actionInstructions, ScriptItemUseResult(false), view, effects) { w ->
                        val r = fn.invoke(LuaValue.varargsOf(arrayOf(itemTable(item), LuakSandbox.playerToTable(player), LuaValue.valueOf(slotIndex + 1), w)))
                        ScriptItemUseResult(r.arg1().toboolean(), effects.toList())
                    }
                }
            )
            return LuaValue.NIL
        }
    })

    reg.set("action_gate", object : OneArgFunction() {
        override fun call(arg: LuaValue?): LuaValue? {
            val t = arg?.checktable() ?: return LuaValue.NIL
            val blocks = t.get("blocks")
            if (blocks == null || !blocks.isfunction()) throw LuaError("register.action_gate: give a blocks function")
            val fn = blocks as LuaFunction
            val activities = stringList(t.get("activities"), "register.action_gate activities").toSet()
            activities.firstOrNull { it !in ScriptActivity.ALL }?.let {
                throw LuaError("register.action_gate: '$it' is not an activity (use ${ScriptActivity.ALL.joinToString()})")
            }
            registry.registerActionGateHook(
                ScriptActionGateHook(moduleId, activities) { player, activity, view ->
                    runQuery(moduleId, budget.formulaInstructions, false, view) { w ->
                        fn.call(LuakSandbox.playerToTable(player), LuaValue.valueOf(activity), w)?.toboolean() ?: false
                    }
                }
            )
            return LuaValue.NIL
        }
    })

    reg.set("on_interrupt", object : OneArgFunction() {
        override fun call(arg: LuaValue?): LuaValue? {
            val fn = arg?.checkfunction() ?: return LuaValue.NIL
            registry.registerInterruptHook(
                ScriptInterruptHook(moduleId) { player, view ->
                    val effects = mutableListOf<ScriptEffect>()
                    runQuery(moduleId, budget.actionInstructions, emptyList(), view, effects) { w ->
                        fn.call(LuakSandbox.playerToTable(player), w)
                        effects.toList()
                    }
                }
            )
            return LuaValue.NIL
        }
    })

    reg.set("combat_observer", object : OneArgFunction() {
        override fun call(arg: LuaValue?): LuaValue? {
            val t = arg?.checktable() ?: return LuaValue.NIL
            fun fn(name: String): LuaFunction? = t.get(name).let { if (it != null && it.isfunction()) it as LuaFunction else null }
            val afterAttack = fn("after_attack")
            val afterStruck = fn("after_struck")
            val afterSkillHit = fn("after_skill_hit")
            if (afterAttack == null && afterStruck == null && afterSkillHit == null) {
                throw LuaError("register.combat_observer: give after_attack, after_struck, after_skill_hit or several")
            }
            registry.registerCombatObserverHook(
                ScriptCombatObserverHook(
                    moduleId = moduleId,
                    afterAttack = afterAttack?.let { f ->
                        { player, view ->
                            val effects = mutableListOf<ScriptEffect>()
                            runQuery(moduleId, budget.actionInstructions, emptyList(), view, effects) { w ->
                                f.call(LuakSandbox.playerToTable(player), w)
                                effects.toList()
                            }
                        }
                    },
                    afterStruck = afterStruck?.let { f ->
                        { player, view ->
                            val effects = mutableListOf<ScriptEffect>()
                            runQuery(moduleId, budget.actionInstructions, emptyList(), view, effects) { w ->
                                f.call(LuakSandbox.playerToTable(player), w)
                                effects.toList()
                            }
                        }
                    },
                    afterSkillHit = afterSkillHit?.let { f ->
                        { player, hit, view ->
                            val effects = mutableListOf<ScriptEffect>()
                            runQuery(moduleId, budget.actionInstructions, emptyList(), view, effects) { w ->
                                f.call(LuakSandbox.playerToTable(player), LuakSandbox.skillHitToTable(hit), w)
                                effects.toList()
                            }
                        }
                    }
                )
            )
            return LuaValue.NIL
        }
    })

    reg.set("warp", object : OneArgFunction() {
        override fun call(arg: LuaValue?): LuaValue? {
            val fn = arg?.checkfunction() ?: return LuaValue.NIL
            registry.registerWarpHook(
                ScriptWarpHook(moduleId) { player, warp, view ->
                    runQuery(moduleId, budget.formulaInstructions, null, view) { world ->
                        val request = LuaValue.tableOf()
                        request.set("map_id", LuaValue.valueOf(warp.mapId))
                        request.set("name", LuaValue.valueOf(warp.mapName))
                        request.set("x", LuaValue.valueOf(warp.x))
                        request.set("y", LuaValue.valueOf(warp.y))
                        request.set("instanced", LuaValue.valueOf(warp.instanced))
                        val result = fn.invoke(LuaValue.varargsOf(arrayOf(LuakSandbox.playerToTable(player), request, world)))
                        val first = result.arg1()
                        when {
                            first != null && first.isboolean() && !first.toboolean() ->
                                ScriptWarpRuling.Refuse(result.arg(2)?.takeIf { it.isstring() }?.tojstring())
                            first != null && first.isnumber() -> ScriptWarpRuling.Redirect(first.toint())
                            else -> null
                        }
                    }
                }
            )
            return LuaValue.NIL
        }
    })

    // register.on_enter_tile(fn) or register.on_enter_tile{ maps = {3, 4}, tags = {"trap"}, run = fn }: fn(player, tile, world)
    // runs when a character steps onto another tile of the same map; tile is what world.get_tile returns. It may cause effects.
    reg.set("on_enter_tile", object : OneArgFunction() {
        override fun call(arg: LuaValue?): LuaValue? {
            val spec = arg ?: return LuaValue.NIL
            val fn: LuaFunction
            val mapIds = LinkedHashSet<Int>()
            val tags = LinkedHashSet<String>()
            if (spec.isfunction()) {
                fn = spec as LuaFunction
            } else {
                val t = spec.checktable() ?: throw LuaError("register.on_enter_tile: give a function or a table")
                val run = t.get("run")
                if (run == null || !run.isfunction()) throw LuaError("register.on_enter_tile: give a run function")
                fn = run as LuaFunction
                t.get("maps").let { v ->
                    if (v != null && !v.isnil()) {
                        if (!v.istable()) throw LuaError("register.on_enter_tile: maps must be a list of map ids")
                        for (i in 1..v.length()) mapIds += (v.get(i)?.checkint() ?: continue)
                    }
                }
                t.get("tags").let { v ->
                    if (v != null && !v.isnil()) {
                        if (!v.istable()) throw LuaError("register.on_enter_tile: tags must be a list of tileset tags")
                        for (i in 1..v.length()) tags += (v.get(i)?.tojstring() ?: continue)
                    }
                }
            }
            registry.registerEnterTileHook(
                com.morgana.domain.script.ScriptEnterTileHook(moduleId, mapIds, tags) { player, tile, view ->
                    val effects = mutableListOf<ScriptEffect>()
                    runQuery(moduleId, budget.actionInstructions, emptyList(), view, effects) { w ->
                        fn.call(LuakSandbox.playerToTable(player), LuakSandbox.tileToTable(tile), w)
                        effects.toList()
                    }
                }
            )
            return LuaValue.NIL
        }
    })

    // register.boss{ npcs = { 20 }, on_phase = fn(boss, phase, world), on_enrage = fn(boss, world) }
    reg.set("boss", object : OneArgFunction() {
        override fun call(arg: LuaValue?): LuaValue? {
            val t = arg?.checktable() ?: return LuaValue.NIL
            val ids = (t.get("npcs") ?: LuaValue.NIL).takeIf { it.istable() }?.checktable()?.let { list -> (1..list.length()).map { list.get(it).checkint() }.toSet() } ?: emptySet()
            val phaseFn = (t.get("on_phase") ?: LuaValue.NIL).takeIf { it.isfunction() }?.checkfunction()
            val enrageFn = (t.get("on_enrage") ?: LuaValue.NIL).takeIf { it.isfunction() }?.checkfunction()
            if (phaseFn == null && enrageFn == null) throw LuaError("register.boss needs on_phase or on_enrage")
            registry.registerBossHook(
                ScriptBossHook(
                    moduleId, ids,
                    onPhase = phaseFn?.let { fn ->
                        { boss, phase, view ->
                            val effects = mutableListOf<ScriptEffect>()
                            runQuery(moduleId, budget.actionInstructions, emptyList(), view, effects) { w ->
                                fn.call(LuakSandbox.npcToTable(boss), LuaValue.valueOf(phase), w)
                                effects.toList()
                            }
                        }
                    },
                    onEnrage = enrageFn?.let { fn ->
                        { boss, view ->
                            val effects = mutableListOf<ScriptEffect>()
                            runQuery(moduleId, budget.actionInstructions, emptyList(), view, effects) { w ->
                                fn.call(LuakSandbox.npcToTable(boss), w)
                                effects.toList()
                            }
                        }
                    }
                )
            )
            return LuaValue.NIL
        }
    })

    reg.set("on_kill", object : OneArgFunction() {
        override fun call(arg: LuaValue?): LuaValue? {
            val fn = arg?.checkfunction() ?: return LuaValue.NIL
            registry.registerKillHook(
                ScriptKillHook(moduleId) { killer, xp, view ->
                    val effects = mutableListOf<ScriptEffect>()
                    runQuery(moduleId, budget.actionInstructions, emptyList(), view, effects) { w ->
                        fn.call(LuakSandbox.playerToTable(killer), LuaValue.valueOf(xp), w)
                        effects.toList()
                    }
                }
            )
            return LuaValue.NIL
        }
    })

    // register.schedule{ id = "weekly_reset" (or ids = {...}; omit both for every schedule), on_warning = fn(info, world), on_fire = fn(info, world) }
    reg.set("schedule", object : OneArgFunction() {
        override fun call(arg: LuaValue?): LuaValue? {
            val t = arg?.checktable() ?: return LuaValue.NIL
            val ids = LinkedHashSet<String>()
            t.get("id").let { if (it != null && !it.isnil()) ids += it.tojstring() }
            t.get("ids").let { v ->
                if (v != null && !v.isnil()) {
                    if (!v.istable()) throw LuaError("register.schedule: ids must be a list of schedule ids")
                    for (i in 1..v.length()) ids += (v.get(i)?.tojstring() ?: "")
                }
            }
            fun fn(name: String): LuaFunction? = t.get(name).let { if (it != null && it.isfunction()) it as LuaFunction else null }
            val onWarning = fn("on_warning")
            val onFire = fn("on_fire")
            if (onWarning == null && onFire == null) throw LuaError("register.schedule: give on_warning, on_fire or both")
            fun runner(f: LuaFunction) = { trigger: com.morgana.domain.script.ScriptScheduleTrigger, view: ScriptWorldView ->
                val effects = mutableListOf<ScriptEffect>()
                runQuery(moduleId, budget.actionInstructions, emptyList(), view, effects) { w ->
                    f.call(LuakSandbox.scheduleToTable(trigger), w)
                    effects.toList()
                }
            }
            registry.registerScheduleHook(ScriptScheduleHook(moduleId, ids, onWarning?.let(::runner), onFire?.let(::runner)))
            return LuaValue.NIL
        }
    })

    // register.object_gate(function(info, world) return false, "Why." end) or register.object_gate{ kinds = {"wall"}, check = fn }
    // info = { kind, map_id, x, y, owner_id }. Return false (and a reason) to refuse the placement; anything else allows it.
    reg.set("object_gate", object : OneArgFunction() {
        override fun call(arg: LuaValue?): LuaValue? {
            val spec = arg ?: return LuaValue.NIL
            val fn: LuaFunction
            val kinds = LinkedHashSet<String>()
            if (spec.isfunction()) {
                fn = spec as LuaFunction
            } else {
                val t = spec.checktable() ?: throw LuaError("register.object_gate: give a function or a table")
                val check = t.get("check")
                if (check == null || !check.isfunction()) throw LuaError("register.object_gate: give a check function")
                fn = check as LuaFunction
                val list = t.get("kinds")
                if (list != null && !list.isnil()) {
                    if (!list.istable()) throw LuaError("register.object_gate: kinds must be a list of kind ids")
                    for (i in 1..list.length()) kinds += (list.get(i)?.tojstring() ?: "")
                }
            }
            registry.registerObjectGateHook(
                ScriptObjectGateHook(moduleId, kinds) { request, view ->
                    runQuery(moduleId, budget.formulaInstructions, null, view) { world ->
                        val info = LuaValue.tableOf()
                        info.set("kind", LuaValue.valueOf(request.kind))
                        info.set("map_id", LuaValue.valueOf(request.mapId))
                        info.set("x", LuaValue.valueOf(request.x))
                        info.set("y", LuaValue.valueOf(request.y))
                        request.ownerId?.let { info.set("owner_id", LuaValue.valueOf(it)) }
                        val result = fn.invoke(LuaValue.varargsOf(arrayOf(info, world)))
                        val first = result.arg1()
                        if (first != null && first.isboolean() && !first.toboolean()) {
                            result.arg(2)?.takeIf { it.isstring() }?.tojstring() ?: "You cannot build that here."
                        } else null
                    }
                }
            )
            return LuaValue.NIL
        }
    })

    // register.object_use{ kinds = {"chest"}, gate = fn(player, obj, world) -> false, "Why." , use = fn(player, obj, world) }
    // Runs when a character faces a placed object and interacts. gate is a pure query; use may cause effects and, when present, settles the use.
    reg.set("object_use", object : OneArgFunction() {
        override fun call(arg: LuaValue?): LuaValue? {
            val t = arg?.checktable() ?: throw LuaError("register.object_use: give a table")
            fun fn(name: String): LuaFunction? = t.get(name).let { if (it != null && it.isfunction()) it as LuaFunction else null }
            val gate = fn("gate")
            val use = fn("use")
            if (gate == null && use == null) throw LuaError("register.object_use: give a gate, a use or both")
            val kinds = LinkedHashSet<String>()
            val list = t.get("kinds")
            if (list != null && !list.isnil()) {
                if (!list.istable()) throw LuaError("register.object_use: kinds must be a list of kind ids")
                for (i in 1..list.length()) kinds += (list.get(i)?.tojstring() ?: "")
            }
            registry.registerObjectUseHook(
                ScriptObjectUseHook(
                    moduleId, kinds,
                    gate = gate?.let { g ->
                        { player, obj, view ->
                            runQuery(moduleId, budget.formulaInstructions, null, view) { world ->
                                val result = g.invoke(LuaValue.varargsOf(arrayOf(LuakSandbox.playerToTable(player), LuakSandbox.objectToTable(obj), world)))
                                val first = result.arg1()
                                if (first != null && first.isboolean() && !first.toboolean()) {
                                    result.arg(2)?.takeIf { it.isstring() }?.tojstring() ?: "You cannot use that."
                                } else null
                            }
                        }
                    },
                    use = use?.let { u ->
                        { player, obj, view ->
                            val effects = mutableListOf<ScriptEffect>()
                            runQuery(moduleId, budget.actionInstructions, emptyList(), view, effects) { w ->
                                u.invoke(LuaValue.varargsOf(arrayOf(LuakSandbox.playerToTable(player), LuakSandbox.objectToTable(obj), w)))
                                effects.toList()
                            }
                        }
                    }
                )
            )
            return LuaValue.NIL
        }
    })

    // register.object_tick{ kinds = {"turret"}, interval = 20, on_tick = fn(obj, world) }
    reg.set("object_tick", object : OneArgFunction() {
        override fun call(arg: LuaValue?): LuaValue? {
            val t = arg?.checktable() ?: throw LuaError("register.object_tick: give a table")
            val onTick = t.get("on_tick").let { if (it != null && it.isfunction()) it as LuaFunction else null }
                ?: throw LuaError("register.object_tick: give an on_tick function")
            val interval = t.get("interval").let { if (it != null && it.isnumber()) it.toint() else 20 }.coerceIn(1, 72_000)
            val kinds = LinkedHashSet<String>()
            val list = t.get("kinds")
            if (list != null && !list.isnil()) {
                if (!list.istable()) throw LuaError("register.object_tick: kinds must be a list of kind ids")
                for (i in 1..list.length()) kinds += (list.get(i)?.tojstring() ?: "")
            }
            registry.registerObjectTickHook(
                com.morgana.domain.script.ScriptObjectTickHook(moduleId, kinds, interval) { obj, view ->
                    val effects = mutableListOf<ScriptEffect>()
                    runQuery(moduleId, budget.actionInstructions, emptyList(), view, effects) { w ->
                        onTick.invoke(LuaValue.varargsOf(arrayOf(LuakSandbox.objectToTable(obj), w)))
                        effects.toList()
                    }
                }
            )
            return LuaValue.NIL
        }
    })

    // register.npc_talk{ npcs = {2, 5}, talk = fn(player, npc, world) }
    // Runs when a character talks to one of those NPCs (every NPC when npcs is left out); the talk is then handled by the script.
    reg.set("npc_talk", object : OneArgFunction() {
        override fun call(arg: LuaValue?): LuaValue? {
            val t = arg?.checktable() ?: throw LuaError("register.npc_talk: give a table")
            val talk = t.get("talk").let { if (it != null && it.isfunction()) it as LuaFunction else null }
                ?: throw LuaError("register.npc_talk: give a talk function")
            val npcIds = intList(t.get("npcs"), "register.npc_talk npcs").toSet()
            registry.registerNpcTalkHook(
                com.morgana.domain.script.ScriptNpcTalkHook(moduleId, npcIds) { player, npc, view ->
                    val effects = mutableListOf<ScriptEffect>()
                    runQuery(moduleId, budget.actionInstructions, emptyList(), view, effects) { w ->
                        talk.invoke(LuaValue.varargsOf(arrayOf(LuakSandbox.playerToTable(player), LuakSandbox.npcToTable(npc), w)))
                        effects.toList()
                    }
                }
            )
            return LuaValue.NIL
        }
    })

    reg.set("monster", object : OneArgFunction() {
        override fun call(arg: LuaValue?): LuaValue? {
            val t = arg?.checktable() ?: return LuaValue.NIL
            val npcIds = intList(t.get("npcs"), "register.monster npcs").toSet()
            fun fn(name: String): LuaFunction? = t.get(name).let { if (it != null && it.isfunction()) it as LuaFunction else null }
            val holdsStill = fn("holds_still")
            val variant = fn("variant")
            val retarget = fn("retarget")
            val step = fn("step")
            val mayBeElite = fn("may_be_elite")
            val killLockout = fn("kill_lockout")
            if (listOf(holdsStill, variant, retarget, step, mayBeElite, killLockout).all { it == null }) {
                throw LuaError("register.monster: give at least one of holds_still, variant, retarget, step, may_be_elite, kill_lockout")
            }
            registry.registerMonsterHook(
                ScriptMonsterHook(
                    moduleId = moduleId,
                    npcIds = npcIds,
                    holdsStill = holdsStill?.let { f ->
                        { npc, view -> runQuery(moduleId, budget.formulaInstructions, false, view) { w -> f.call(LuakSandbox.npcToTable(npc), w)?.toboolean() ?: false } }
                    },
                    variant = variant?.let { f ->
                        { npc, view ->
                            runQuery(moduleId, budget.formulaInstructions, null, view) { w ->
                                val r = f.call(LuakSandbox.npcToTable(npc), w)
                                if (r != null && r.istable()) {
                                    ScriptVariantMultipliers(
                                        attackPercent = percentField(r, "attack_percent"),
                                        moveSpeedPercent = percentField(r, "move_speed_percent")
                                    )
                                } else null
                            }
                        }
                    },
                    retarget = retarget?.let { f ->
                        { npc, view ->
                            runQuery(moduleId, budget.formulaInstructions, null, view) { w ->
                                val r = f.call(LuakSandbox.npcToTable(npc), w)
                                if (r != null && r.isstring()) r.tojstring() else null
                            }
                        }
                    },
                    step = step?.let { f ->
                        { npc, view ->
                            val effects = mutableListOf<ScriptEffect>()
                            runQuery(moduleId, budget.actionInstructions, emptyList(), view, effects) { w ->
                                f.call(LuakSandbox.npcToTable(npc), w)
                                effects.toList()
                            }
                        }
                    },
                    mayBeElite = mayBeElite?.let { f ->
                        { npcId, view -> runQuery(moduleId, budget.formulaInstructions, true, view) { w -> f.call(LuaValue.valueOf(npcId), w)?.toboolean() ?: true } }
                    },
                    killLockoutTicks = killLockout?.let { f ->
                        { npcId, view ->
                            runQuery(moduleId, budget.formulaInstructions, null, view) { w ->
                                val r = f.call(LuaValue.valueOf(npcId), w)
                                if (r != null && r.isnumber()) r.tolong() else null
                            }
                        }
                    }
                )
            )
            return LuaValue.NIL
        }
    })

    reg.set("unit_order", object : OneArgFunction() {
        override fun call(arg: LuaValue?): LuaValue? {
            val fn = arg?.checkfunction() ?: return LuaValue.NIL
            registry.registerUnitOrderHook(
                com.morgana.domain.script.ScriptUnitOrderHook(moduleId) { player, ids, action, tx, ty, targetId, view ->
                    val effects = mutableListOf<ScriptEffect>()
                    runQuery(moduleId, budget.actionInstructions, emptyList(), view, effects) { w ->
                        val idTbl = LuaValue.tableOf(ids.size, 0)
                        ids.forEachIndexed { i, id -> idTbl.set(i + 1, LuaValue.valueOf(id)) }
                        fn.invoke(LuaValue.varargsOf(arrayOf(LuakSandbox.playerToTable(player), idTbl, LuaValue.valueOf(action), LuaValue.valueOf(tx), LuaValue.valueOf(ty), LuaValue.valueOf(targetId), w)))
                        effects.toList()
                    }
                }
            )
            return LuaValue.NIL
        }
    })

    g.set("register", reg)
}
