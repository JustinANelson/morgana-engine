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


internal fun LuakSandbox.bindWorldExtended(world: LuaTable, worldView: ScriptWorldView, effectsOut: MutableList<ScriptEffect>) {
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
}

/**
 * The tile functions of `world`: reading tiles (`get_tile`, `is_walkable`, `find_path`, `line_of_sight`) and changing them at
 * runtime (`set_tile`, `set_tile_attribute`, `restore_tile`, effects that need the `tiles` capability). Coordinates are tiles.
 */
internal fun LuakSandbox.bindTiles(world: LuaTable, worldView: ScriptWorldView, effectsOut: MutableList<ScriptEffect>) {
    // world.get_tile(map_id, x, y): { map_id, x, y, layers = { ground = { tileset, x, y, frames, speed_ms, frame_step, roof_group, flip_x, flip_y, rotation }, ... }, attributes = { ... },
    // attribute = { type = "blocked", ... }, tags = { door = true }, material, blocks, edited }, or nil off the map.
    world.set("get_tile", object : ThreeArgFunction() {
        override fun call(a: LuaValue?, b: LuaValue?, c: LuaValue?): LuaValue? =
            worldView.getTile(a?.checkint() ?: return LuaValue.NIL, b?.checkint() ?: return LuaValue.NIL, c?.checkint() ?: return LuaValue.NIL)
                ?.let(LuakSandbox::tileToTable) ?: LuaValue.NIL
    })
    world.set("is_walkable", object : ThreeArgFunction() {
        override fun call(a: LuaValue?, b: LuaValue?, c: LuaValue?): LuaValue? =
            LuaValue.valueOf(worldView.isWalkable(a?.checkint() ?: return LuaValue.FALSE, b?.checkint() ?: return LuaValue.FALSE, c?.checkint() ?: return LuaValue.FALSE))
    })
    // world.find_path(map_id, from_x, from_y, to_x, to_y, [max_nodes | opts]): { {x=, y=}, ... } without the start, or nil.
    world.set("find_path", object : VarArgFunction() {
        override fun invoke(args: Varargs): Varargs {
            val mapId = args.checkint(1)
            val fx = args.checkint(2)
            val fy = args.checkint(3)
            val tx = args.checkint(4)
            val ty = args.checkint(5)
            val arg6 = args.arg(6)
            val path = if (arg6 != null && arg6.istable()) {
                val opts = arg6
                fun optInt(k: String, d: Int) = opts.get(k).let { if (it != null && it.isnumber()) it.toint() else d }
                fun optBool(k: String) = opts.get(k).let { it != null && it.isboolean() && it.toboolean() }
                worldView.findPathEx(
                    mapId, fx, fy, tx, ty,
                    maxNodes = optInt("max_nodes", com.morgana.domain.spatial.GridPathfinder.DEFAULT_MAX_NODES),
                    diagonal = optBool("diagonal"),
                    ignoreEntities = optBool("ignore_entities"),
                    ignoreObjects = optBool("ignore_objects"),
                    stopDistance = optInt("stop_distance", 0),
                    maxClimb = optInt("max_climb", 8),
                    maxDrop = optInt("max_drop", 8),
                    useTerrainCost = optBool("use_terrain_cost"),
                    terrainCosts = parseTerrainCosts(opts)
                )
            } else {
                val maxNodes = args.optint(6, com.morgana.domain.script.ScriptTileQueries.DEFAULT_PATH_NODES)
                worldView.findPath(mapId, fx, fy, tx, ty, maxNodes)
            } ?: return LuaValue.NIL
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
    // world.next_step(map_id, from_x, from_y, to_x, to_y, [opts]): { x, y, dir } or nil.
    world.set("next_step", object : VarArgFunction() {
        override fun invoke(args: Varargs): Varargs {
            val mapId = args.checkint(1)
            val fx = args.checkint(2)
            val fy = args.checkint(3)
            val tx = args.checkint(4)
            val ty = args.checkint(5)
            val arg6 = args.arg(6)
            val path = if (arg6 != null && arg6.istable()) {
                val opts = arg6
                fun optInt(k: String, d: Int) = opts.get(k).let { if (it != null && it.isnumber()) it.toint() else d }
                fun optBool(k: String) = opts.get(k).let { it != null && it.isboolean() && it.toboolean() }
                worldView.findPathEx(
                    mapId, fx, fy, tx, ty,
                    maxNodes = optInt("max_nodes", com.morgana.domain.spatial.GridPathfinder.DEFAULT_MAX_NODES),
                    diagonal = optBool("diagonal"),
                    ignoreEntities = optBool("ignore_entities"),
                    ignoreObjects = optBool("ignore_objects"),
                    stopDistance = optInt("stop_distance", 0),
                    maxClimb = optInt("max_climb", 8),
                    maxDrop = optInt("max_drop", 8),
                    useTerrainCost = optBool("use_terrain_cost"),
                    terrainCosts = parseTerrainCosts(opts)
                )
            } else {
                val maxNodes = args.optint(6, com.morgana.domain.spatial.GridPathfinder.DEFAULT_MAX_NODES)
                worldView.findPathEx(mapId, fx, fy, tx, ty, maxNodes = maxNodes)
            } ?: return LuaValue.NIL
            val first = path.firstOrNull() ?: return LuaValue.NIL
            val dir = Direction.fromDelta((first.x - fx).coerceIn(-1, 1), (first.y - fy).coerceIn(-1, 1)) ?: return LuaValue.NIL
            val out = LuaValue.tableOf()
            out.set("x", LuaValue.valueOf(first.x))
            out.set("y", LuaValue.valueOf(first.y))
            out.set("dir", LuaValue.valueOf(dir.name))
            return out
        }
    })
    // world.flow_step(map_id, from_x, from_y, goals, [max_range]): { x, y, dir, dist } or nil.
    world.set("flow_step", object : VarArgFunction() {
        override fun invoke(args: Varargs): Varargs {
            val mapId = args.checkint(1)
            val fx = args.checkint(2)
            val fy = args.checkint(3)
            val goalsVal = args.arg(4)
            if (goalsVal == null || !goalsVal.istable()) return LuaValue.NIL
            val goals = mutableListOf<com.morgana.domain.spatial.TileCoord>()
            for (i in 1..goalsVal.length()) {
                val g = goalsVal.get(i)
                if (g != null && g.istable()) {
                    val gx = g.get("x")
                    val gy = g.get("y")
                    if (gx != null && gx.isnumber() && gy != null && gy.isnumber()) {
                        goals += com.morgana.domain.spatial.TileCoord(gx.toint(), gy.toint())
                    }
                }
            }
            val maxRange = args.optint(5, com.morgana.domain.spatial.GridPathfinder.DEFAULT_FLOW_MAX_RANGE)
            val (dir, dist) = worldView.flowStep(mapId, fx, fy, goals, maxRange) ?: return LuaValue.NIL
            val out = LuaValue.tableOf()
            out.set("x", LuaValue.valueOf(fx + dir.dx))
            out.set("y", LuaValue.valueOf(fy + dir.dy))
            out.set("dir", LuaValue.valueOf(dir.name))
            out.set("dist", LuaValue.valueOf(dist))
            return out
        }
    })
    world.set("line_of_sight", object : VarArgFunction() {
        override fun invoke(args: Varargs): Varargs =
            LuaValue.valueOf(worldView.lineOfSight(args.checkint(1), args.checkint(2), args.checkint(3), args.checkint(4), args.checkint(5))) ?: LuaValue.FALSE
    })
    // world.raycast(map_id, x0, y0, x1, y1, [max_steps]): { hit, x, y, last_open_x, last_open_y, steps } or nil.
    world.set("raycast", object : VarArgFunction() {
        override fun invoke(args: Varargs): Varargs {
            val maxSteps = args.optint(6, com.morgana.domain.spatial.GridVisibility.DEFAULT_MAX_RAY_STEPS)
            val res = worldView.raycast(args.checkint(1), args.checkint(2), args.checkint(3), args.checkint(4), args.checkint(5), maxSteps)
                ?: return LuaValue.NIL
            val out = LuaValue.tableOf()
            out.set("hit", LuaValue.valueOf(res.hit))
            out.set("x", LuaValue.valueOf(res.tileX))
            out.set("y", LuaValue.valueOf(res.tileY))
            out.set("last_open_x", LuaValue.valueOf(res.lastOpenX))
            out.set("last_open_y", LuaValue.valueOf(res.lastOpenY))
            out.set("steps", LuaValue.valueOf(res.steps))
            return out
        }
    })
    // world.visible_tiles(map_id, x, y, radius, [facing], [cone_deg]): { { x =, y = }, ... }
    world.set("visible_tiles", object : VarArgFunction() {
        override fun invoke(args: Varargs): Varargs {
            val facingStr = args.optjstring(5, null)
            val facing = if (facingStr.isNullOrBlank()) null else Direction.entries.firstOrNull { it.name.equals(facingStr, ignoreCase = true) }
            val coneDeg = args.optint(6, 180)
            val tiles = worldView.visibleTiles(args.checkint(1), args.checkint(2), args.checkint(3), args.checkint(4), facing, coneDeg)
            val out = LuaValue.tableOf(tiles.size, 0)
            tiles.forEachIndexed { i, tc ->
                val t = LuaValue.tableOf()
                t.set("x", LuaValue.valueOf(tc.x))
                t.set("y", LuaValue.valueOf(tc.y))
                out.set(i + 1, t)
            }
            return out
        }
    })
    // world.set_tile(map_id, x, y, layer, { tileset =, x =, y =, frames =, speed_ms =, frame_step =, roof_group =, flip_x =, flip_y =, rotation = }) or nil to clear the layer.
    world.set("set_tile", object : VarArgFunction() {
        override fun invoke(args: Varargs): Varargs {
            val layer = LuakSandbox.layerOf(args.checkjstring(4))
            val spec = args.arg(5)
            val placement = if (spec == null || spec.isnil()) null else LuakSandbox.placementOf(spec.checktable() ?: throw LuaError("world.set_tile: give a tile table or nil"))
            effectsOut.add(ScriptEffect.SetTileLayer(args.checkint(1), args.checkint(2), args.checkint(3), layer, placement))
            return LuaValue.NIL
        }
    })
    // world.set_tile_attribute(map_id, x, y, "blocked") or (..., { type = "warp", targetMapId = 2, targetX = 3, targetY = 4 }).
    world.set("set_tile_attribute", object : VarArgFunction() {
        override fun invoke(args: Varargs): Varargs {
            val attribute = try {
                com.morgana.domain.script.ScriptTileAttributes.fromTree(LuakSandbox.luaToTree(args.arg(4) ?: LuaValue.NIL))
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
    world.set("turn_state", object : OneArgFunction() {
        override fun call(arg: LuaValue?): LuaValue {
            val st = worldView.turnState(arg?.checkint() ?: return LuaValue.NIL) ?: return LuaValue.NIL
            val t = LuaValue.tableOf()
            t.set("round", LuaValue.valueOf(st.round))
            t.set("phase_index", LuaValue.valueOf(st.phaseIndex))
            t.set("phase", LuaValue.valueOf(st.phase))
            t.set("active_id", LuaValue.valueOf(st.activeParticipantId))
            t.set("ticks_remaining", LuaValue.valueOf(st.ticksRemaining))
            val ps = LuaValue.tableOf(st.participants.size, 0)
            st.participants.forEachIndexed { i, id -> ps.set(i + 1, LuaValue.valueOf(id)) }
            t.set("participants", ps)
            return t
        }
    })
    world.set("start_turns", object : VarArgFunction() {
        override fun invoke(args: Varargs): Varargs {
            val mapId = args.checkint(1)
            val ids = mutableListOf<String>()
            val tbl = args.arg(2)
            if (tbl != null && tbl.istable()) for (i in 1..tbl.length()) ids += tbl.get(i)?.tojstring().orEmpty()
            effectsOut.add(ScriptEffect.StartTurns(mapId, ids, args.optjstring(3, "") ?: ""))
            return LuaValue.NIL
        }
    })
    world.set("advance_turn", object : OneArgFunction() {
        override fun call(arg: LuaValue?): LuaValue {
            effectsOut.add(ScriptEffect.AdvanceTurn(arg?.checkint() ?: return LuaValue.NIL))
            return LuaValue.NIL
        }
    })
    world.set("end_turns", object : OneArgFunction() {
        override fun call(arg: LuaValue?): LuaValue {
            effectsOut.add(ScriptEffect.EndTurns(arg?.checkint() ?: return LuaValue.NIL))
            return LuaValue.NIL
        }
    })
    world.set("set_tile_highlights", object : VarArgFunction() {
        override fun invoke(args: Varargs): Varargs {
            val charId = args.checkjstring(1)
            val mapId = args.checkint(2)
            val group = args.optjstring(3, "default") ?: "default"
            val tbl = args.arg(4)
            val tiles = mutableListOf<com.morgana.domain.game.TileHighlight>()
            if (tbl != null && tbl.istable()) {
                for (i in 1..minOf(tbl.length(), 256)) {
                    val e = tbl.get(i) ?: continue
                    if (!e.istable()) continue
                    tiles += com.morgana.domain.game.TileHighlight(
                        x = e.get("x")?.checkint() ?: 0,
                        y = e.get("y")?.checkint() ?: 0,
                        colorHex = e.get("color").let { if (it != null && it.isstring()) it.tojstring() else "#38bdf8" },
                        alpha = e.get("alpha").let { if (it != null && it.isnumber()) it.todouble().toFloat().coerceIn(0f, 1f) else 0.35f },
                        label = e.get("label").let { if (it != null && it.isstring()) it.tojstring() else "" }
                    )
                }
            }
            effectsOut.add(ScriptEffect.SetTileHighlights(charId, mapId, group, tiles))
            return LuaValue.NIL
        }
    })
    world.set("clear_tile_highlights", object : TwoArgFunction() {
        override fun call(a: LuaValue?, b: LuaValue?): LuaValue {
            effectsOut.add(ScriptEffect.ClearTileHighlights(a?.checkjstring() ?: return LuaValue.NIL, b?.optjstring("") ?: ""))
            return LuaValue.NIL
        }
    })
    registerSwarmWorldBindings(world, worldView, effectsOut)
    registerPhysicsWorldBindings(world, worldView, effectsOut)
}
