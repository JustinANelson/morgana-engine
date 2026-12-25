package com.morgana.script.luak

import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.script.ScriptWorldView
import net.blueva.luak.LuaTable
import net.blueva.luak.LuaValue
import net.blueva.luak.Varargs
import net.blueva.luak.lib.TwoArgFunction
import net.blueva.luak.lib.VarArgFunction

/**
 * Registers lightweight swarm entity bindings (`world.spawn_swarm`, `world.clear_swarm`, `world.swarm_count`).
 * Kept in its own file so `LuakSandboxWorldBindings.kt` stays well under Mandate #13 limits.
 */
internal fun registerSwarmWorldBindings(
    world: LuaTable,
    worldView: ScriptWorldView,
    effectsOut: MutableList<ScriptEffect>
) {
    // world.spawn_swarm(mapId, optsTable)
    world.set("spawn_swarm", object : TwoArgFunction() {
        override fun call(arg1: LuaValue?, arg2: LuaValue?): LuaValue {
            val mapId = arg1?.checkint() ?: return LuaValue.NIL
            val opts = arg2?.takeIf { it.istable() }
            val kind = opts?.get("kind")?.let { if (it.isstring()) it.tojstring() else "swarm" } ?: "swarm"
            val spriteId = opts?.get("sprite_id")?.let { if (it.isnumber()) it.checkint() else 0 } ?: 0
            val x = opts?.get("x")?.let { if (it.isnumber()) it.todouble().toFloat() else 0f } ?: 0f
            val y = opts?.get("y")?.let { if (it.isnumber()) it.todouble().toFloat() else 0f } ?: 0f
            val count = opts?.get("count")?.let { if (it.isnumber()) it.checkint() else 1 } ?: 1
            val spread = opts?.get("spread")?.let { if (it.isnumber()) it.todouble().toFloat() else 0f } ?: 0f
            val hp = opts?.get("hp")?.let { if (it.isnumber()) it.checkint() else 10 } ?: 10
            val speed = opts?.get("speed")?.let { if (it.isnumber()) it.todouble().toFloat() else 0f } ?: 0f
            val damage = opts?.get("damage")?.let { if (it.isnumber()) it.checkint() else 5 } ?: 5
            val radius = opts?.get("radius")?.let { if (it.isnumber()) it.todouble().toFloat() else 0.35f } ?: 0.35f
            effectsOut.add(
                ScriptEffect.SpawnSwarm(
                    mapId = mapId,
                    kind = kind,
                    spriteId = spriteId,
                    x = x,
                    y = y,
                    count = count.coerceIn(1, 512),
                    spreadTiles = spread.coerceIn(0f, 64f),
                    hp = hp.coerceAtLeast(1),
                    speed = speed.coerceAtLeast(0f),
                    damage = damage.coerceAtLeast(0),
                    radiusTiles = radius.coerceIn(0.15f, 1.5f)
                )
            )
            return LuaValue.NIL
        }
    })
    // world.clear_swarm(mapId, [kind])
    world.set("clear_swarm", object : TwoArgFunction() {
        override fun call(arg1: LuaValue?, arg2: LuaValue?): LuaValue {
            val mapId = arg1?.checkint() ?: return LuaValue.NIL
            val kind = if (arg2 != null && arg2.isstring()) arg2.tojstring() else ""
            effectsOut.add(ScriptEffect.ClearSwarm(mapId, kind))
            return LuaValue.NIL
        }
    })
    // world.swarm_count(mapId, [kind])
    world.set("swarm_count", object : VarArgFunction() {
        override fun invoke(args: Varargs): Varargs {
            val mapId = args.checkint(1)
            val kind = args.optjstring(2, "")?.ifBlank { null }
            return LuaValue.valueOf(worldView.swarmCount(mapId, kind))
        }
    })
}
