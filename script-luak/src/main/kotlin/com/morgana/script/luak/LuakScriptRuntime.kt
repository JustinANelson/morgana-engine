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

    internal val logger = LoggerFactory.getLogger(LuakScriptRuntime::class.java)

    /** Optional profiler hook supplied by the server host to measure Lua hook execution time. */
    var hookProfiler: ((hookName: String, block: () -> Unit) -> Unit)? = null

    internal inline fun <T> profileLua(moduleId: String, crossinline block: () -> T): T {
        val profiler = hookProfiler ?: return block()
        var result: T? = null
        profiler("lua:$moduleId") {
            result = block()
        }
        @Suppress("UNCHECKED_CAST")
        return result as T
    }

    internal val compiledPrototypes = mutableMapOf<String, Prototype>()

    /**
     * Each module's load-time globals. Its functions run under these (Luak charges an allocation to the state the running
     * closure belongs to, not to the per-call globals), so their memory tally must start again with every call; left alone it
     * kept growing for the life of the server until every hook failed with "not enough memory" and the module was disabled.
     */
    internal val moduleGlobals = mutableMapOf<String, Globals>()
    internal var sharedTable = LuaTable()

    /**
     * Applies per-call instruction and memory limits to both the per-call globals [g] and every loaded module's
     * load-time globals (Luak charges instructions and allocations to the Globals that owns the running closure).
     */
    internal fun armLimits(g: Globals, instructions: Long) {
        g.budget = Budget().apply { this.instructions = instructions }
        g.memoryceiling = budget.memoryCeilingBytes
        g.startmemorycount()
        for (mg in moduleGlobals.values) {
            mg.budget = Budget().apply { this.instructions = instructions }
            mg.memoryceiling = budget.memoryCeilingBytes
            mg.startmemorycount()
        }
    }
    internal val moduleErrors = mutableMapOf<String, Int>()
    internal val disabledModules = mutableSetOf<String>()

    companion object {
        const val MAX_CONSECUTIVE_FAILURES = 5
        internal val PLUGIN_ID = Regex("[a-z][a-z0-9_-]{1,31}")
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
