package com.morgana.script.luak

import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.script.ScriptWorldView
import net.blueva.luak.LuaTable
import net.blueva.luak.LuaValue
import net.blueva.luak.lib.OneArgFunction
import net.blueva.luak.lib.ThreeArgFunction

/**
 * Registers deterministic kinematic physics bindings (`world.physics_impulse`, `world.physics_state`).
 */
internal fun registerPhysicsWorldBindings(
    world: LuaTable,
    worldView: ScriptWorldView,
    effectsOut: MutableList<ScriptEffect>
) {
    // world.physics_impulse(entityId, vx, vy)
    world.set("physics_impulse", object : ThreeArgFunction() {
        override fun call(arg1: LuaValue?, arg2: LuaValue?, arg3: LuaValue?): LuaValue {
            val entityId = arg1?.takeIf { it.isstring() }?.tojstring() ?: return LuaValue.NIL
            val vx = arg2?.takeIf { it.isnumber() }?.todouble()?.toFloat() ?: 0f
            val vy = arg3?.takeIf { it.isnumber() }?.todouble()?.toFloat() ?: 0f
            effectsOut.add(ScriptEffect.PhysicsImpulse(entityId, vx, vy))
            return LuaValue.NIL
        }
    })
    // world.physics_state(entityId) -> { vx, vy, altitude_px, grounded, on_ladder } | nil
    world.set("physics_state", object : OneArgFunction() {
        override fun call(arg: LuaValue?): LuaValue {
            val entityId = arg?.takeIf { it.isstring() }?.tojstring() ?: return LuaValue.NIL
            val body = worldView.physicsState(entityId) ?: return LuaValue.NIL
            val t = LuaTable()
            t.set("vx", LuaValue.valueOf(body.vx.toDouble()))
            t.set("vy", LuaValue.valueOf(body.vy.toDouble()))
            t.set("altitude_px", LuaValue.valueOf(body.altitudePx.toDouble()))
            t.set("grounded", LuaValue.valueOf(body.grounded))
            t.set("on_ladder", LuaValue.valueOf(body.onLadder))
            return t
        }
    })
    // world.reachable_tiles(mapId, x, y, range, [opts]) -> { { x, y, cost }, ... }
    world.set("reachable_tiles", object : net.blueva.luak.lib.VarArgFunction() {
        override fun invoke(args: net.blueva.luak.Varargs): net.blueva.luak.Varargs {
            val mapId = args.checkint(1)
            val fx = args.checkint(2)
            val fy = args.checkint(3)
            val range = args.checkint(4).coerceIn(0, 64)
            val opts = args.arg(5)?.takeIf { it.istable() }
            fun optBool(k: String) = opts?.get(k)?.let { it.isboolean() && it.toboolean() } ?: false
            fun optInt(k: String, d: Int) = opts?.get(k)?.let { if (it.isnumber()) it.toint() else d } ?: d
            val reached = worldView.reachableTiles(
                mapId, fx, fy, range,
                allowDiagonal = optBool("diagonal"),
                ignoreEntities = optBool("ignore_entities"),
                ignoreObjects = optBool("ignore_objects"),
                maxClimb = optInt("max_climb", 8),
                maxDrop = optInt("max_drop", 8)
            )
            val out = LuaTable()
            var idx = 1
            for ((coord, cost) in reached) {
                val entry = LuaTable()
                entry.set("x", LuaValue.valueOf(coord.x))
                entry.set("y", LuaValue.valueOf(coord.y))
                entry.set("cost", LuaValue.valueOf(cost))
                out.set(idx++, entry)
            }
            return out
        }
    })
}
