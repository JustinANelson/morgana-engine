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


/** The table a use hook receives for the item being used. */
internal fun LuakScriptRuntime.itemTable(item: ScriptItemSubject): LuaTable {
    val t = LuaValue.tableOf()
    t.set("id", LuaValue.valueOf(item.id))
    t.set("name", LuaValue.valueOf(item.name))
    t.set("type", LuaValue.valueOf(item.type))
    t.set("level_req", LuaValue.valueOf(item.levelReq))
    return t
}

/** A Lua list of strings (nil is the empty list); anything else in it is a script error that fails the module load. */
internal fun LuakScriptRuntime.stringList(value: LuaValue?, what: String): List<String> {
    if (value == null || value.isnil()) return emptyList()
    if (!value.istable()) throw LuaError("$what must be a list of strings")
    return (1..value.length()).map { i ->
        val v = value.get(i)
        if (v == null || !v.isstring()) throw LuaError("$what must be a list of strings")
        v.tojstring() ?: ""
    }
}

/** A Lua list of whole numbers (nil is the empty list). */
internal fun LuakScriptRuntime.intList(value: LuaValue?, what: String): List<Int> {
    if (value == null || value.isnil()) return emptyList()
    if (!value.istable()) throw LuaError("$what must be a list of numbers")
    return (1..value.length()).map { i ->
        val v = value.get(i)
        if (v == null || !v.isnumber()) throw LuaError("$what must be a list of numbers")
        v.toint()
    }
}

/** A percentage field of a returned table, 100 when it is missing, kept between 0 and 1000. */
internal fun LuakScriptRuntime.percentField(table: LuaValue, name: String): Int {
    val v = table.get(name)
    return if (v != null && v.isnumber()) v.toint().coerceIn(0, 1000) else 100
}

/**
 * Runs one hook call in fresh sandbox globals under an instruction budget and returns what [call] gives, or [default] when
 * the module is switched off or the call fails (which also counts toward the module's circuit breaker). Effects the call
 * causes go to [effects] (a query passes none, so anything it tries to cause is dropped).
 */
internal fun <T> LuakScriptRuntime.runQuery(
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

internal fun LuakScriptRuntime.executeCommand(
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

internal fun LuakScriptRuntime.executeFormula(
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

internal fun LuakScriptRuntime.executeEventCommand(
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

internal fun LuakScriptRuntime.executeEventCondition(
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

internal fun LuakScriptRuntime.executeAction(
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

internal fun LuakScriptRuntime.executeCombatAttack(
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

internal fun LuakScriptRuntime.executeCombatCast(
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

internal fun LuakScriptRuntime.executeCombatTick(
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

internal fun LuakScriptRuntime.executeCombatAction(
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

internal fun LuakScriptRuntime.recordSuccess(moduleId: String) {
    moduleErrors[moduleId] = 0
}

internal fun LuakScriptRuntime.recordFailure(moduleId: String, err: Exception) {
    val count = (moduleErrors[moduleId] ?: 0) + 1
    moduleErrors[moduleId] = count
    logger.warn("Script failure in '{}' (consecutive: {}): {}", moduleId, count, err.message)

    if (count >= LuakScriptRuntime.MAX_CONSECUTIVE_FAILURES) {
        disabledModules.add(moduleId)
        logger.error("Disabled script module '{}' after {} consecutive errors", moduleId, count)
    }
}
