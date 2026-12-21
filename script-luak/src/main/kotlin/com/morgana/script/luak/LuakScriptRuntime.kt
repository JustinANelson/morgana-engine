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

/**
 * Sandboxed Lua script runtime powered by Luak.
 *
 * Implements [ScriptRuntime] with strict isolation, deterministic instruction-based
 * budgets, memory ceilings, circuit breakers, and zero Luak type leakage.
 */
class LuakScriptRuntime(
    override val budget: ScriptBudget = ScriptBudget(),
    override val registry: ScriptRegistry = ScriptRegistry()
) : ScriptRuntime {

    private val logger = LoggerFactory.getLogger(LuakScriptRuntime::class.java)

    /** Optional profiler hook supplied by the server host to measure Lua hook execution time. */
    var hookProfiler: ((hookName: String, block: () -> Unit) -> Unit)? = null

    private inline fun <T> profileLua(moduleId: String, crossinline block: () -> T): T {
        val profiler = hookProfiler ?: return block()
        var result: T? = null
        profiler("lua:$moduleId") {
            result = block()
        }
        @Suppress("UNCHECKED_CAST")
        return result as T
    }

    private val compiledPrototypes = mutableMapOf<String, Prototype>()

    /**
     * Each module's load-time globals. Its functions run under these (Luak charges an allocation to the state the running
     * closure belongs to, not to the per-call globals), so their memory tally must start again with every call; left alone it
     * kept growing for the life of the server until every hook failed with "not enough memory" and the module was disabled.
     */
    private val moduleGlobals = mutableMapOf<String, Globals>()
    private var sharedTable = LuaTable()

    /**
     * Applies per-call instruction and memory limits to both the per-call globals [g] and every loaded module's
     * load-time globals (Luak charges instructions and allocations to the Globals that owns the running closure).
     */
    private fun armLimits(g: Globals, instructions: Long) {
        g.budget = Budget().apply { this.instructions = instructions }
        g.memoryceiling = budget.memoryCeilingBytes
        g.startmemorycount()
        for (mg in moduleGlobals.values) {
            mg.budget = Budget().apply { this.instructions = instructions }
            mg.memoryceiling = budget.memoryCeilingBytes
            mg.startmemorycount()
        }
    }
    private val moduleErrors = mutableMapOf<String, Int>()
    private val disabledModules = mutableSetOf<String>()

    companion object {
        const val MAX_CONSECUTIVE_FAILURES = 5
        private val PLUGIN_ID = Regex("[a-z][a-z0-9_-]{1,31}")
        private const val HEALTH_PROBE_SOURCE = "local s = 0; for i = 1, 5 do s = s + i end; return s == 15"
        private const val HEALTH_PROBE_INSTRUCTIONS = 1_000L
    }

    override fun loadModule(moduleId: String, source: String, world: ScriptWorldView): ScriptCompilationResult {
        if (disabledModules.contains(moduleId)) {
            return ScriptCompilationResult.Error(moduleId, "Module is disabled due to repeated errors")
        }

        val g = LuakSandbox.createGlobals()
        g.set("shared", sharedTable)
        val proto = try {
            g.compile(source, moduleId)
        } catch (e: Exception) {
            val msg = e.message ?: "Compilation error"
            logger.warn("Failed to compile script module {}: {}", moduleId, msg)
            return ScriptCompilationResult.Error(moduleId, msg)
        }

        compiledPrototypes[moduleId] = proto
        moduleGlobals[moduleId] = g

        // Execute module initialization with the registration table
        val effects = mutableListOf<ScriptEffect>()
        LuakSandbox.bindWorld(g, world, effects)
        bindRegistrar(g, moduleId)

        // Set budget for module execution/initialization
        g.budget = Budget().apply { instructions = budget.actionInstructions }
        g.memoryceiling = budget.memoryCeilingBytes
        g.startmemorycount()

        val fn = g.bind(proto, g)
        return try {
            fn.call()
            logger.info("Loaded script module '{}'", moduleId)
            ScriptCompilationResult.Success(moduleId)
        } catch (e: LuaError) {
            val msg = e.message ?: "Execution error"
            logger.warn("Error initializing script module {}: {}", moduleId, msg)
            ScriptCompilationResult.Error(moduleId, msg)
        }
    }

    private fun bindRegistrar(g: Globals, moduleId: String) {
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
                if (!PLUGIN_ID.matches(id)) throw LuaError("register.plugin: id '$id' must be 2-32 characters: lowercase letters, digits, - and _, starting with a letter")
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

        g.set("register", reg)
    }

    /** The table a use hook receives for the item being used. */
    private fun itemTable(item: ScriptItemSubject): LuaTable {
        val t = LuaValue.tableOf()
        t.set("id", LuaValue.valueOf(item.id))
        t.set("name", LuaValue.valueOf(item.name))
        t.set("type", LuaValue.valueOf(item.type))
        t.set("level_req", LuaValue.valueOf(item.levelReq))
        return t
    }

    /** A Lua list of strings (nil is the empty list); anything else in it is a script error that fails the module load. */
    private fun stringList(value: LuaValue?, what: String): List<String> {
        if (value == null || value.isnil()) return emptyList()
        if (!value.istable()) throw LuaError("$what must be a list of strings")
        return (1..value.length()).map { i ->
            val v = value.get(i)
            if (v == null || !v.isstring()) throw LuaError("$what must be a list of strings")
            v.tojstring() ?: ""
        }
    }

    /** A Lua list of whole numbers (nil is the empty list). */
    private fun intList(value: LuaValue?, what: String): List<Int> {
        if (value == null || value.isnil()) return emptyList()
        if (!value.istable()) throw LuaError("$what must be a list of numbers")
        return (1..value.length()).map { i ->
            val v = value.get(i)
            if (v == null || !v.isnumber()) throw LuaError("$what must be a list of numbers")
            v.toint()
        }
    }

    /** A percentage field of a returned table, 100 when it is missing, kept between 0 and 1000. */
    private fun percentField(table: LuaValue, name: String): Int {
        val v = table.get(name)
        return if (v != null && v.isnumber()) v.toint().coerceIn(0, 1000) else 100
    }

    /**
     * Runs one hook call in fresh sandbox globals under an instruction budget and returns what [call] gives, or [default] when
     * the module is switched off or the call fails (which also counts toward the module's circuit breaker). Effects the call
     * causes go to [effects] (a query passes none, so anything it tries to cause is dropped).
     */
    private fun <T> runQuery(
        moduleId: String,
        instructions: Long,
        default: T,
        worldView: ScriptWorldView,
        effects: MutableList<ScriptEffect> = mutableListOf(),
        call: (world: LuaTable) -> T
    ): T {
        if (disabledModules.contains(moduleId)) return default
        val g = LuakSandbox.createGlobals()
        g.set("shared", sharedTable)
        val worldTable = LuakSandbox.bindWorld(g, worldView, effects)
        armLimits(g, instructions)
        return try {
            val result = profileLua(moduleId) { call(worldTable) }
            recordSuccess(moduleId)
            result
        } catch (e: Exception) {
            recordFailure(moduleId, e)
            default
        }
    }

    private fun executeCommand(
        moduleId: String,
        fn: LuaFunction,
        player: ScriptPlayerSnapshot,
        args: List<String>,
        worldView: ScriptWorldView
    ): ScriptCommandResult {
        if (disabledModules.contains(moduleId)) {
            return ScriptCommandResult(handled = false, feedbackMessage = "Module '$moduleId' is disabled")
        }

        val g = LuakSandbox.createGlobals()
        g.set("shared", sharedTable)
        val effects = mutableListOf<ScriptEffect>()
        val worldTable = LuakSandbox.bindWorld(g, worldView, effects)
        val playerTable = LuakSandbox.playerToTable(player)

        val argsTable = LuaValue.tableOf(args.size, 0)
        args.forEachIndexed { i, arg -> argsTable.set(i + 1, LuaValue.valueOf(arg)) }

        armLimits(g, budget.commandInstructions)

        return try {
            val result = profileLua(moduleId) { fn.call(playerTable, argsTable, worldTable) }
            recordSuccess(moduleId)
            val msg = if (result != null && result.isstring()) result.tojstring() else null
            ScriptCommandResult(handled = true, feedbackMessage = msg, effects = effects)
        } catch (e: Exception) {
            recordFailure(moduleId, e)
            ScriptCommandResult(handled = false, feedbackMessage = "Script error in $moduleId: ${e.message}")
        }
    }

    private fun executeFormula(
        moduleId: String,
        fn: LuaFunction,
        params: Map<String, Long>,
        worldView: ScriptWorldView
    ): Long {
        if (disabledModules.contains(moduleId)) {
            return 0L
        }

        val g = LuakSandbox.createGlobals()
        g.set("shared", sharedTable)
        val effects = mutableListOf<ScriptEffect>()
        val worldTable = LuakSandbox.bindWorld(g, worldView, effects)

        val paramsTable = LuaValue.tableOf()
        for ((k, v) in params) {
            paramsTable.set(k, LuaValue.valueOf(v))
        }

        armLimits(g, budget.formulaInstructions)

        return try {
            val result = profileLua(moduleId) { fn.call(paramsTable, worldTable) }
            recordSuccess(moduleId)
            result?.tolong() ?: 0L
        } catch (e: Exception) {
            recordFailure(moduleId, e)
            0L
        }
    }

    private fun executeEventCommand(
        moduleId: String,
        fn: LuaFunction,
        player: ScriptPlayerSnapshot,
        eventId: Int,
        params: Map<String, String>,
        worldView: ScriptWorldView
    ): List<ScriptEffect> {
        if (disabledModules.contains(moduleId)) {
            return emptyList()
        }

        val g = LuakSandbox.createGlobals()
        g.set("shared", sharedTable)
        val effects = mutableListOf<ScriptEffect>()
        val worldTable = LuakSandbox.bindWorld(g, worldView, effects)
        val playerTable = LuakSandbox.playerToTable(player)

        val paramsTable = LuaValue.tableOf()
        for ((k, v) in params) {
            paramsTable.set(k, LuaValue.valueOf(v))
        }

        armLimits(g, budget.eventInstructions)

        return try {
            profileLua(moduleId) {
                fn.invoke(LuaValue.varargsOf(arrayOf(playerTable, LuaValue.valueOf(eventId), paramsTable, worldTable)))
            }
            recordSuccess(moduleId)
            effects
        } catch (e: Exception) {
            recordFailure(moduleId, e)
            emptyList()
        }
    }

    private fun executeEventCondition(
        moduleId: String,
        fn: LuaFunction,
        player: ScriptPlayerSnapshot,
        eventId: Int,
        params: Map<String, String>,
        worldView: ScriptWorldView
    ): Boolean {
        if (disabledModules.contains(moduleId)) {
            return false
        }

        val g = LuakSandbox.createGlobals()
        g.set("shared", sharedTable)
        val effects = mutableListOf<ScriptEffect>()
        val worldTable = LuakSandbox.bindWorld(g, worldView, effects)
        val playerTable = LuakSandbox.playerToTable(player)

        val paramsTable = LuaValue.tableOf()
        for ((k, v) in params) {
            paramsTable.set(k, LuaValue.valueOf(v))
        }

        armLimits(g, budget.eventInstructions)

        return try {
            val res = profileLua(moduleId) {
                fn.invoke(LuaValue.varargsOf(arrayOf(playerTable, LuaValue.valueOf(eventId), paramsTable, worldTable)))
            }
            recordSuccess(moduleId)
            res.arg1().toboolean()
        } catch (e: Exception) {
            recordFailure(moduleId, e)
            false
        }
    }

    private fun executeAction(
        moduleId: String,
        fn: LuaFunction,
        characterId: String,
        params: Map<String, String>,
        worldView: ScriptWorldView
    ): List<ScriptEffect> {
        if (disabledModules.contains(moduleId)) {
            return emptyList()
        }

        val g = LuakSandbox.createGlobals()
        g.set("shared", sharedTable)
        val effects = mutableListOf<ScriptEffect>()
        val worldTable = LuakSandbox.bindWorld(g, worldView, effects)

        val paramsTable = LuaValue.tableOf()
        for ((k, v) in params) {
            paramsTable.set(k, LuaValue.valueOf(v))
        }

        armLimits(g, budget.actionInstructions)

        return try {
            profileLua(moduleId) { fn.call(LuaValue.valueOf(characterId), paramsTable, worldTable) }
            recordSuccess(moduleId)
            effects
        } catch (e: Exception) {
            recordFailure(moduleId, e)
            emptyList()
        }
    }

    private fun executeCombatAttack(
        moduleId: String,
        fn: LuaFunction,
        characterId: String,
        worldView: ScriptWorldView
    ): List<ScriptEffect> {
        if (disabledModules.contains(moduleId)) {
            return emptyList()
        }

        val g = LuakSandbox.createGlobals()
        g.set("shared", sharedTable)
        val effects = mutableListOf<ScriptEffect>()
        val worldTable = LuakSandbox.bindWorld(g, worldView, effects)

        armLimits(g, budget.actionInstructions)

        return try {
            profileLua(moduleId) { fn.call(LuaValue.valueOf(characterId), worldTable) }
            recordSuccess(moduleId)
            effects
        } catch (e: Exception) {
            recordFailure(moduleId, e)
            emptyList()
        }
    }

    private fun executeCombatCast(
        moduleId: String,
        fn: LuaFunction,
        characterId: String,
        spellId: Int,
        targetEntityId: String?,
        targetTileX: Int,
        targetTileY: Int,
        worldView: ScriptWorldView
    ): List<ScriptEffect> {
        if (disabledModules.contains(moduleId)) {
            return emptyList()
        }

        val g = LuakSandbox.createGlobals()
        g.set("shared", sharedTable)
        val effects = mutableListOf<ScriptEffect>()
        val worldTable = LuakSandbox.bindWorld(g, worldView, effects)

        armLimits(g, budget.actionInstructions)

        return try {
            val targetVal = if (targetEntityId != null) LuaValue.valueOf(targetEntityId) else LuaValue.NIL
            fn.invoke(
                LuaValue.varargsOf(
                    arrayOf(
                        LuaValue.valueOf(characterId),
                        LuaValue.valueOf(spellId),
                        targetVal,
                        LuaValue.valueOf(targetTileX),
                        LuaValue.valueOf(targetTileY),
                        worldTable
                    )
                )
            )
            recordSuccess(moduleId)
            effects
        } catch (e: Exception) {
            recordFailure(moduleId, e)
            emptyList()
        }
    }

    private fun executeCombatTick(
        moduleId: String,
        fn: LuaFunction,
        worldView: ScriptWorldView
    ): List<ScriptEffect> {
        if (disabledModules.contains(moduleId)) {
            return emptyList()
        }

        val g = LuakSandbox.createGlobals()
        g.set("shared", sharedTable)
        val effects = mutableListOf<ScriptEffect>()
        val worldTable = LuakSandbox.bindWorld(g, worldView, effects)

        armLimits(g, budget.actionInstructions)

        return try {
            profileLua(moduleId) { fn.call(worldTable) }
            recordSuccess(moduleId)
            effects
        } catch (e: Exception) {
            recordFailure(moduleId, e)
            emptyList()
        }
    }

    private fun executeCombatAction(
        moduleId: String,
        fn: LuaFunction,
        characterId: String,
        actionId: String,
        params: Map<String, String>,
        worldView: ScriptWorldView
    ): List<ScriptEffect> {
        if (disabledModules.contains(moduleId)) {
            return emptyList()
        }

        val g = LuakSandbox.createGlobals()
        g.set("shared", sharedTable)
        val effects = mutableListOf<ScriptEffect>()
        val worldTable = LuakSandbox.bindWorld(g, worldView, effects)

        val paramsTable = LuaValue.tableOf()
        for ((k, v) in params) {
            paramsTable.set(k, LuaValue.valueOf(v))
        }

        armLimits(g, budget.actionInstructions)

        return try {
            profileLua(moduleId) {
                fn.invoke(
                    LuaValue.varargsOf(
                        arrayOf(
                            LuaValue.valueOf(characterId),
                            LuaValue.valueOf(actionId),
                            paramsTable,
                            worldTable
                        )
                    )
                )
            }
            recordSuccess(moduleId)
            effects
        } catch (e: Exception) {
            recordFailure(moduleId, e)
            emptyList()
        }
    }

    private fun recordSuccess(moduleId: String) {
        moduleErrors[moduleId] = 0
    }

    private fun recordFailure(moduleId: String, err: Exception) {
        val count = (moduleErrors[moduleId] ?: 0) + 1
        moduleErrors[moduleId] = count
        logger.warn("Script failure in '{}' (consecutive: {}): {}", moduleId, count, err.message)

        if (count >= MAX_CONSECUTIVE_FAILURES) {
            disabledModules.add(moduleId)
            logger.error("Disabled script module '{}' after {} consecutive errors", moduleId, count)
        }
    }

    override fun reset() {
        compiledPrototypes.clear()
        moduleGlobals.clear()
        sharedTable = LuaTable()
        moduleErrors.clear()
        disabledModules.clear()
        registry.clear()
    }

    override fun hasModule(moduleId: String): Boolean = compiledPrototypes.containsKey(moduleId)
    override fun loadedModules(): List<String> = compiledPrototypes.keys.toList()

    override fun evalSnippet(source: String, world: ScriptWorldView, maxInstructions: Int): ScriptEvalResult {
        val g = LuakSandbox.createGlobals()
        val effects = mutableListOf<ScriptEffect>()
        LuakSandbox.bindWorld(g, world, effects)
        val limit = maxInstructions.coerceIn(100, 500_000).toLong()
        val b = Budget().apply { instructions = limit }
        g.budget = b
        g.memoryceiling = budget.memoryCeilingBytes
        g.startmemorycount()
        val proto = try {
            g.compile(source, "<eval>")
        } catch (e: Exception) {
            return ScriptEvalResult(ok = false, error = e.message ?: "Compilation error")
        }
        return try {
            val res = g.bind(proto, g).call()
            val ret = if (res == null || res.isnil()) "" else res.tojstring()
            val used = (limit - b.remaining).coerceIn(0L, Int.MAX_VALUE.toLong()).toInt()
            ScriptEvalResult(ok = true, effects = effects.map { it.toString() }, instructionsUsed = used, returnValue = ret)
        } catch (e: LuaError) {
            val used = (limit - b.remaining).coerceIn(0L, Int.MAX_VALUE.toLong()).toInt()
            ScriptEvalResult(ok = false, effects = effects.map { it.toString() }, instructionsUsed = used, error = e.message ?: "Execution error")
        }
    }
    override fun isModuleDisabled(moduleId: String): Boolean = disabledModules.contains(moduleId)

    override fun probeHealth(): ScriptHealthStatus {
        val disabled = disabledModules.sorted()
        if (disabled.isNotEmpty()) {
            return ScriptHealthStatus(
                healthy = false,
                disabledModules = disabled,
                lastError = "Disabled script module(s): ${disabled.joinToString(", ")}"
            )
        }
        val g = LuakSandbox.createGlobals()
        g.set("shared", sharedTable)
        val proto = try {
            g.compile(HEALTH_PROBE_SOURCE, "__health_probe__")
        } catch (e: Exception) {
            return ScriptHealthStatus(
                healthy = false,
                lastError = e.message ?: "Health probe compile error"
            )
        }
        armLimits(g, HEALTH_PROBE_INSTRUCTIONS)
        val targets = if (moduleGlobals.isEmpty()) listOf("__runtime__" to g) else moduleGlobals.entries.map { it.key to it.value }
        for ((moduleId, targetGlobals) in targets) {
            try {
                val res = targetGlobals.bind(proto, targetGlobals).call()
                if (res != LuaValue.TRUE) {
                    return ScriptHealthStatus(
                        healthy = false,
                        lastError = "Health probe returned unexpected result in '$moduleId': $res"
                    )
                }
            } catch (e: Exception) {
                return ScriptHealthStatus(
                    healthy = false,
                    lastError = "Health probe failed in '$moduleId': ${e.message ?: e::class.simpleName}"
                )
            }
        }
        return ScriptHealthStatus(healthy = true)
    }
}
