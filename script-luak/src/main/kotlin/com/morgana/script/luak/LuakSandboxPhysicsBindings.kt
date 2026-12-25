package com.morgana.script.luak

import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.script.ScriptWorldView
import net.blueva.luak.LuaTable
import net.blueva.luak.LuaValue
import net.blueva.luak.lib.OneArgFunction
import net.blueva.luak.lib.ThreeArgFunction

internal fun parseTerrainCosts(opts: LuaValue?): Map<String, Int> {
    val tbl = opts?.takeIf { it.istable() }?.get("terrain_costs")?.takeIf { it.istable() } ?: return emptyMap()
    val out = LinkedHashMap<String, Int>()
    var k: LuaValue = LuaValue.NIL
    while (true) {
        val n = tbl.next(k) ?: break
        k = n.arg1() ?: break
        if (k.isnil()) break
        val v = n.arg(2)
        if (k.isstring() && v != null && v.isnumber()) {
            out[k.tojstring()] = v.toint().coerceIn(1, 16)
        }
    }
    return out
}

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
                maxDrop = optInt("max_drop", 8),
                useTerrainCost = optBool("use_terrain_cost"),
                terrainCosts = parseTerrainCosts(opts)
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
    // world.spawn_bullet_pattern(mapId, opts)
    world.set("spawn_bullet_pattern", object : net.blueva.luak.lib.TwoArgFunction() {
        override fun call(arg1: LuaValue?, arg2: LuaValue?): LuaValue {
            val mapId = arg1?.checkint() ?: return LuaValue.NIL
            val opts = arg2?.takeIf { it.istable() } ?: return LuaValue.NIL
            fun optStr(k: String, d: String) = opts.get(k)?.let { if (it.isstring()) it.tojstring() else d } ?: d
            fun optBool(k: String, d: Boolean) = opts.get(k)?.let { if (it.isboolean()) it.toboolean() else d } ?: d
            fun optInt(k: String, d: Int) = opts.get(k)?.let { if (it.isnumber()) it.toint() else d } ?: d
            fun optFloat(k: String, d: Float) = opts.get(k)?.let { if (it.isnumber()) it.todouble().toFloat() else d } ?: d
            effectsOut.add(
                ScriptEffect.SpawnBulletPattern(
                    mapId = mapId,
                    sourceEntityId = optStr("source_id", "world"),
                    isFromPlayer = optBool("is_player", false),
                    tileX = optInt("x", 0),
                    tileY = optInt("y", 0),
                    originPx = optFloat("px", -1f),
                    originPy = optFloat("py", -1f),
                    pattern = optStr("pattern", "radial"),
                    count = optInt("count", 8),
                    angleDeg = optFloat("angle_deg", 0f),
                    spreadDeg = optFloat("spread_deg", 60f),
                    arms = optInt("arms", 1),
                    spiralStepDeg = optFloat("spiral_step_deg", 15f),
                    speedPxPerTick = optFloat("speed", 6f),
                    speedStep = optFloat("speed_step", 0f),
                    rangePx = optFloat("range_px", 320f),
                    spriteId = optInt("sprite_id", 1),
                    damage = optInt("damage", 1),
                    pierce = optBool("pierce", false),
                    accel = optFloat("accel", 0f),
                    turnRateDegPerTick = optFloat("turn_rate_deg", 0f),
                    waveAmp = optFloat("wave_amp", 0f),
                    waveFreqRad = optFloat("wave_freq", 0f),
                    homingTargetId = optStr("homing_target_id", ""),
                    homingTurnDegPerTick = optFloat("homing_turn_deg", 0f),
                    hitRadiusPx = optFloat("hit_radius_px", 0f),
                    targetId = optStr("target_id", ""),
                    scaleWithSource = optBool("scale_with_source", false)
                )
            )
            return LuaValue.NIL
        }
    })
}
