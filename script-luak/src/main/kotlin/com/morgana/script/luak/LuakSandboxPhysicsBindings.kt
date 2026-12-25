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
}
