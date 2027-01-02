#include "LuaScriptRuntimeInternal.hpp"

#include <algorithm>
#include <stdexcept>

namespace morgana::script {

namespace {

using namespace domain::script;

int optFnField(LuaScriptRuntime& rt, lua_State* L, int tblIdx, const char* name) {
    lua_getfield(L, detail::absIdx(L, tblIdx), name);
    int ref = -1;
    if (lua_isfunction(L, -1)) {
        ref = LuaScriptRuntimeAccess::storeFnRef(rt, L, -1);
    }
    lua_pop(L, 1);
    return ref;
}

std::vector<std::string> optStringListField(lua_State* L, int tblIdx, const char* field, std::string_view errMsg) {
    std::vector<std::string> out;
    lua_getfield(L, detail::absIdx(L, tblIdx), field);
    if (!detail::isNilOrNone(L, -1)) {
        if (!lua_istable(L, -1)) {
            lua_pop(L, 1);
            throw std::runtime_error(std::string(errMsg));
        }
        const int aIdx = lua_gettop(L);
        const lua_Unsigned len = lua_rawlen(L, aIdx);
        for (lua_Unsigned i = 1; i <= len; ++i) {
            lua_rawgeti(L, aIdx, static_cast<lua_Integer>(i));
            out.push_back(detail::isNilOrNone(L, -1) ? std::string{} : detail::luaValueToText(L, -1));
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    return out;
}

int rCombatObserver(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        if (!lua_istable(L, 1)) throw std::runtime_error("bad argument #1 (table expected)");
        const int afterAttack = optFnField(*rt, L, 1, "after_attack");
        const int afterStruck = optFnField(*rt, L, 1, "after_struck");
        const int afterSkillHit = optFnField(*rt, L, 1, "after_skill_hit");
        if (afterAttack < 0 && afterStruck < 0 && afterSkillHit < 0) {
            throw std::runtime_error("register.combat_observer: give after_attack, after_struck, after_skill_hit or several");
        }

        ScriptCombatObserverHook hook;
        hook.moduleId = modId;
        if (afterAttack >= 0) {
            hook.afterAttack = [rt, modId, afterAttack](const ScriptPlayerSnapshot& p, ScriptWorldView& wv) {
                std::vector<ScriptEffect> effects;
                const bool ok = invokeLuaHook(
                    *rt, modId, afterAttack, rt->budget().actionInstructions, 0, wv, effects,
                    [&](lua_State* Ls) { pushPlayerTable(Ls, p); return 1; }, nullptr
                );
                return ok ? effects : std::vector<ScriptEffect>{};
            };
        }
        if (afterStruck >= 0) {
            hook.afterStruck = [rt, modId, afterStruck](const ScriptPlayerSnapshot& p, ScriptWorldView& wv) {
                std::vector<ScriptEffect> effects;
                const bool ok = invokeLuaHook(
                    *rt, modId, afterStruck, rt->budget().actionInstructions, 0, wv, effects,
                    [&](lua_State* Ls) { pushPlayerTable(Ls, p); return 1; }, nullptr
                );
                return ok ? effects : std::vector<ScriptEffect>{};
            };
        }
        if (afterSkillHit >= 0) {
            hook.afterSkillHit = [rt, modId, afterSkillHit](
                const ScriptPlayerSnapshot& p, const ScriptSkillHit& hit, ScriptWorldView& wv
            ) {
                std::vector<ScriptEffect> effects;
                const bool ok = invokeLuaHook(
                    *rt, modId, afterSkillHit, rt->budget().actionInstructions, 0, wv, effects,
                    [&](lua_State* Ls) {
                        pushPlayerTable(Ls, p);
                        pushSkillHitTable(Ls, hit);
                        return 2;
                    },
                    nullptr
                );
                return ok ? effects : std::vector<ScriptEffect>{};
            };
        }
        rt->registry().registerCombatObserverHook(std::move(hook));
        return 0;
    });
}

int rWarp(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        if (!lua_isfunction(L, 1)) throw std::runtime_error("bad argument #1 (function expected)");
        const int fnRef = LuaScriptRuntimeAccess::storeFnRef(*rt, L, 1);

        ScriptWarpHook hook;
        hook.moduleId = modId;
        hook.check = [rt, modId, fnRef](
            const ScriptPlayerSnapshot& p, const ScriptWarpRequest& req, ScriptWorldView& wv
        ) -> std::optional<ScriptWarpRuling> {
            std::vector<ScriptEffect> effects;
            std::optional<ScriptWarpRuling> ruling;
            (void)invokeLuaHook(
                *rt, modId, fnRef, rt->budget().formulaInstructions, 2, wv, effects,
                [&](lua_State* Ls) {
                    pushPlayerTable(Ls, p);
                    lua_newtable(Ls);
                    detail::setInt(Ls, "map_id", req.mapId);
                    detail::setStr(Ls, "name", req.mapName);
                    detail::setInt(Ls, "x", req.x);
                    detail::setInt(Ls, "y", req.y);
                    detail::setBool(Ls, "instanced", req.instanced);
                    return 2;
                },
                [&](lua_State* Ls) {
                    if (lua_type(Ls, -2) == LUA_TBOOLEAN && lua_toboolean(Ls, -2) == 0) {
                        std::optional<std::string> msg;
                        if (lua_type(Ls, -1) == LUA_TSTRING) {
                            size_t len = 0;
                            const char* s = lua_tolstring(Ls, -1, &len);
                            msg = s ? std::string(s, len) : std::string{};
                        }
                        ruling = ScriptWarpRulingRefuse{std::move(msg)};
                    } else if (lua_type(Ls, -2) == LUA_TNUMBER) {
                        ruling = ScriptWarpRulingRedirect{detail::toIntSafe(Ls, -2)};
                    }
                }
            );
            return ruling;
        };
        rt->registry().registerWarpHook(std::move(hook));
        return 0;
    });
}

int rOnEnterTile(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        int fnRef = -1;
        std::set<int> mapIds;
        std::set<std::string> tags;
        if (lua_isfunction(L, 1)) {
            fnRef = LuaScriptRuntimeAccess::storeFnRef(*rt, L, 1);
        } else if (lua_istable(L, 1)) {
            fnRef = optFnField(*rt, L, 1, "run");
            if (fnRef < 0) throw std::runtime_error("register.on_enter_tile: give a run function");
            lua_getfield(L, 1, "maps");
            const auto ms = luaIntList(L, -1, "register.on_enter_tile: maps");
            lua_pop(L, 1);
            mapIds.insert(ms.begin(), ms.end());
            const auto ts = optStringListField(L, 1, "tags", "register.on_enter_tile: tags must be a list of tileset tags");
            tags.insert(ts.begin(), ts.end());
        } else {
            throw std::runtime_error("register.on_enter_tile: give a function or a table");
        }

        ScriptEnterTileHook hook;
        hook.moduleId = modId;
        hook.mapIds = std::move(mapIds);
        hook.tags = std::move(tags);
        hook.run = [rt, modId, fnRef](
            const ScriptPlayerSnapshot& p, const ScriptTileSnapshot& tile, ScriptWorldView& wv
        ) {
            std::vector<ScriptEffect> effects;
            const bool ok = invokeLuaHook(
                *rt, modId, fnRef, rt->budget().actionInstructions, 0, wv, effects,
                [&](lua_State* Ls) {
                    pushPlayerTable(Ls, p);
                    pushTileTable(Ls, tile);
                    return 2;
                },
                nullptr
            );
            return ok ? effects : std::vector<ScriptEffect>{};
        };
        rt->registry().registerEnterTileHook(std::move(hook));
        return 0;
    });
}

int rBoss(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        if (!lua_istable(L, 1)) throw std::runtime_error("bad argument #1 (table expected)");
        lua_getfield(L, 1, "npcs");
        std::set<int> ids;
        if (lua_istable(L, -1)) {
            const auto list = luaIntList(L, -1, "register.boss npcs");
            ids.insert(list.begin(), list.end());
        }
        lua_pop(L, 1);
        const int phaseFn = optFnField(*rt, L, 1, "on_phase");
        const int enrageFn = optFnField(*rt, L, 1, "on_enrage");
        if (phaseFn < 0 && enrageFn < 0) throw std::runtime_error("register.boss needs on_phase or on_enrage");

        ScriptBossHook hook;
        hook.moduleId = modId;
        hook.npcIds = std::move(ids);
        if (phaseFn >= 0) {
            hook.onPhase = [rt, modId, phaseFn](
                const ScriptNpcSnapshot& boss, int phase, ScriptWorldView& wv
            ) {
                std::vector<ScriptEffect> effects;
                const bool ok = invokeLuaHook(
                    *rt, modId, phaseFn, rt->budget().actionInstructions, 0, wv, effects,
                    [&](lua_State* Ls) {
                        pushNpcTable(Ls, boss);
                        lua_pushinteger(Ls, static_cast<lua_Integer>(phase));
                        return 2;
                    },
                    nullptr
                );
                return ok ? effects : std::vector<ScriptEffect>{};
            };
        }
        if (enrageFn >= 0) {
            hook.onEnrage = [rt, modId, enrageFn](const ScriptNpcSnapshot& boss, ScriptWorldView& wv) {
                std::vector<ScriptEffect> effects;
                const bool ok = invokeLuaHook(
                    *rt, modId, enrageFn, rt->budget().actionInstructions, 0, wv, effects,
                    [&](lua_State* Ls) { pushNpcTable(Ls, boss); return 1; }, nullptr
                );
                return ok ? effects : std::vector<ScriptEffect>{};
            };
        }
        rt->registry().registerBossHook(std::move(hook));
        return 0;
    });
}

int rOnKill(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        if (!lua_isfunction(L, 1)) throw std::runtime_error("bad argument #1 (function expected)");
        const int fnRef = LuaScriptRuntimeAccess::storeFnRef(*rt, L, 1);

        ScriptKillHook hook;
        hook.moduleId = modId;
        hook.run = [rt, modId, fnRef](const ScriptPlayerSnapshot& killer, int64_t xp, ScriptWorldView& wv) {
            std::vector<ScriptEffect> effects;
            const bool ok = invokeLuaHook(
                *rt, modId, fnRef, rt->budget().actionInstructions, 0, wv, effects,
                [&](lua_State* Ls) {
                    pushPlayerTable(Ls, killer);
                    lua_pushinteger(Ls, static_cast<lua_Integer>(xp));
                    return 2;
                },
                nullptr
            );
            return ok ? effects : std::vector<ScriptEffect>{};
        };
        rt->registry().registerKillHook(std::move(hook));
        return 0;
    });
}

int rSchedule(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        if (!lua_istable(L, 1)) throw std::runtime_error("bad argument #1 (table expected)");
        std::set<std::string> ids;
        lua_getfield(L, 1, "id");
        if (!detail::isNilOrNone(L, -1)) ids.insert(detail::luaValueToText(L, -1));
        lua_pop(L, 1);
        const auto more = optStringListField(L, 1, "ids", "register.schedule: ids must be a list of schedule ids");
        ids.insert(more.begin(), more.end());

        const int onWarning = optFnField(*rt, L, 1, "on_warning");
        const int onFire = optFnField(*rt, L, 1, "on_fire");
        if (onWarning < 0 && onFire < 0) throw std::runtime_error("register.schedule: give on_warning, on_fire or both");

        auto makeRunner = [rt, modId](int fnRef) {
            return [rt, modId, fnRef](const ScriptScheduleTrigger& trig, ScriptWorldView& wv) {
                std::vector<ScriptEffect> effects;
                const bool ok = invokeLuaHook(
                    *rt, modId, fnRef, rt->budget().actionInstructions, 0, wv, effects,
                    [&](lua_State* Ls) { pushScheduleTable(Ls, trig); return 1; }, nullptr
                );
                return ok ? effects : std::vector<ScriptEffect>{};
            };
        };

        ScriptScheduleHook hook;
        hook.moduleId = modId;
        hook.scheduleIds = std::move(ids);
        if (onWarning >= 0) hook.onWarning = makeRunner(onWarning);
        if (onFire >= 0) hook.onFire = makeRunner(onFire);
        rt->registry().registerScheduleHook(std::move(hook));
        return 0;
    });
}

int rObjectGate(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        int fnRef = -1;
        std::set<std::string> kinds;
        if (lua_isfunction(L, 1)) {
            fnRef = LuaScriptRuntimeAccess::storeFnRef(*rt, L, 1);
        } else if (lua_istable(L, 1)) {
            fnRef = optFnField(*rt, L, 1, "check");
            if (fnRef < 0) throw std::runtime_error("register.object_gate: give a check function");
            const auto ks = optStringListField(L, 1, "kinds", "register.object_gate: kinds must be a list of kind ids");
            kinds.insert(ks.begin(), ks.end());
        } else {
            throw std::runtime_error("register.object_gate: give a function or a table");
        }

        ScriptObjectGateHook hook;
        hook.moduleId = modId;
        hook.kinds = std::move(kinds);
        hook.check = [rt, modId, fnRef](
            const ScriptObjectRequest& req, ScriptWorldView& wv
        ) -> std::optional<std::string> {
            std::vector<ScriptEffect> effects;
            std::optional<std::string> refusal;
            (void)invokeLuaHook(
                *rt, modId, fnRef, rt->budget().formulaInstructions, 2, wv, effects,
                [&](lua_State* Ls) {
                    lua_newtable(Ls);
                    detail::setStr(Ls, "kind", req.kind);
                    detail::setInt(Ls, "map_id", req.mapId);
                    detail::setInt(Ls, "x", req.x);
                    detail::setInt(Ls, "y", req.y);
                    if (req.ownerId.has_value()) detail::setStr(Ls, "owner_id", *req.ownerId);
                    return 1;
                },
                [&](lua_State* Ls) {
                    if (lua_type(Ls, -2) == LUA_TBOOLEAN && lua_toboolean(Ls, -2) == 0) {
                        if (lua_type(Ls, -1) == LUA_TSTRING) {
                            size_t len = 0;
                            const char* s = lua_tolstring(Ls, -1, &len);
                            refusal = s ? std::string(s, len) : std::string("You cannot build that here.");
                        } else {
                            refusal = "You cannot build that here.";
                        }
                    }
                }
            );
            return refusal;
        };
        rt->registry().registerObjectGateHook(std::move(hook));
        return 0;
    });
}

int rObjectUse(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        if (!lua_istable(L, 1)) throw std::runtime_error("register.object_use: give a table");
        const int gateFn = optFnField(*rt, L, 1, "gate");
        const int useFn = optFnField(*rt, L, 1, "use");
        if (gateFn < 0 && useFn < 0) throw std::runtime_error("register.object_use: give a gate, a use or both");
        const auto ks = optStringListField(L, 1, "kinds", "register.object_use: kinds must be a list of kind ids");

        ScriptObjectUseHook hook;
        hook.moduleId = modId;
        hook.kinds.insert(ks.begin(), ks.end());
        if (gateFn >= 0) {
            hook.gate = [rt, modId, gateFn](
                const ScriptPlayerSnapshot& p, const ScriptObjectSnapshot& o, ScriptWorldView& wv
            ) -> std::optional<std::string> {
                std::vector<ScriptEffect> effects;
                std::optional<std::string> refusal;
                (void)invokeLuaHook(
                    *rt, modId, gateFn, rt->budget().formulaInstructions, 2, wv, effects,
                    [&](lua_State* Ls) { pushPlayerTable(Ls, p); pushObjectTable(Ls, o); return 2; },
                    [&](lua_State* Ls) {
                        if (lua_type(Ls, -2) == LUA_TBOOLEAN && lua_toboolean(Ls, -2) == 0) {
                            if (lua_type(Ls, -1) == LUA_TSTRING) {
                                size_t len = 0;
                                const char* s = lua_tolstring(Ls, -1, &len);
                                refusal = s ? std::string(s, len) : std::string("You cannot use that.");
                            } else {
                                refusal = "You cannot use that.";
                            }
                        }
                    }
                );
                return refusal;
            };
        }
        if (useFn >= 0) {
            hook.use = [rt, modId, useFn](
                const ScriptPlayerSnapshot& p, const ScriptObjectSnapshot& o, ScriptWorldView& wv
            ) {
                std::vector<ScriptEffect> effects;
                const bool ok = invokeLuaHook(
                    *rt, modId, useFn, rt->budget().actionInstructions, 0, wv, effects,
                    [&](lua_State* Ls) { pushPlayerTable(Ls, p); pushObjectTable(Ls, o); return 2; },
                    nullptr
                );
                return ok ? effects : std::vector<ScriptEffect>{};
            };
        }
        rt->registry().registerObjectUseHook(std::move(hook));
        return 0;
    });
}

int rObjectTick(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        if (!lua_istable(L, 1)) throw std::runtime_error("register.object_tick: give a table");
        const int onTick = optFnField(*rt, L, 1, "on_tick");
        if (onTick < 0) throw std::runtime_error("register.object_tick: give an on_tick function");
        const int interval = std::clamp(detail::fieldInt(L, 1, "interval", 20), 1, 72'000);
        const auto ks = optStringListField(L, 1, "kinds", "register.object_tick: kinds must be a list of kind ids");

        ScriptObjectTickHook hook;
        hook.moduleId = modId;
        hook.kinds.insert(ks.begin(), ks.end());
        hook.intervalTicks = interval;
        hook.onTick = [rt, modId, onTick](const ScriptObjectSnapshot& o, ScriptWorldView& wv) {
            std::vector<ScriptEffect> effects;
            const bool ok = invokeLuaHook(
                *rt, modId, onTick, rt->budget().actionInstructions, 0, wv, effects,
                [&](lua_State* Ls) { pushObjectTable(Ls, o); return 1; }, nullptr
            );
            return ok ? effects : std::vector<ScriptEffect>{};
        };
        rt->registry().registerObjectTickHook(std::move(hook));
        return 0;
    });
}

int rNpcTalk(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        if (!lua_istable(L, 1)) throw std::runtime_error("register.npc_talk: give a table");
        const int talkFn = optFnField(*rt, L, 1, "talk");
        if (talkFn < 0) throw std::runtime_error("register.npc_talk: give a talk function");
        lua_getfield(L, 1, "npcs");
        const auto ids = luaIntList(L, -1, "register.npc_talk npcs");
        lua_pop(L, 1);

        ScriptNpcTalkHook hook;
        hook.moduleId = modId;
        hook.npcIds.insert(ids.begin(), ids.end());
        hook.talk = [rt, modId, talkFn](
            const ScriptPlayerSnapshot& p, const ScriptNpcSnapshot& n, ScriptWorldView& wv
        ) {
            std::vector<ScriptEffect> effects;
            const bool ok = invokeLuaHook(
                *rt, modId, talkFn, rt->budget().actionInstructions, 0, wv, effects,
                [&](lua_State* Ls) { pushPlayerTable(Ls, p); pushNpcTable(Ls, n); return 2; },
                nullptr
            );
            return ok ? effects : std::vector<ScriptEffect>{};
        };
        rt->registry().registerNpcTalkHook(std::move(hook));
        return 0;
    });
}

int rMonster(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        if (!lua_istable(L, 1)) throw std::runtime_error("bad argument #1 (table expected)");
        lua_getfield(L, 1, "npcs");
        const auto ids = luaIntList(L, -1, "register.monster npcs");
        lua_pop(L, 1);
        const int holdsStill = optFnField(*rt, L, 1, "holds_still");
        const int variant = optFnField(*rt, L, 1, "variant");
        const int retarget = optFnField(*rt, L, 1, "retarget");
        const int step = optFnField(*rt, L, 1, "step");
        const int mayBeElite = optFnField(*rt, L, 1, "may_be_elite");
        const int killLockout = optFnField(*rt, L, 1, "kill_lockout");
        if (holdsStill < 0 && variant < 0 && retarget < 0 && step < 0 && mayBeElite < 0 && killLockout < 0) {
            throw std::runtime_error(
                "register.monster: give at least one of holds_still, variant, retarget, step, may_be_elite, kill_lockout"
            );
        }

        ScriptMonsterHook hook;
        hook.moduleId = modId;
        hook.npcIds.insert(ids.begin(), ids.end());
        if (holdsStill >= 0) {
            hook.holdsStill = [rt, modId, holdsStill](const ScriptNpcSnapshot& n, ScriptWorldView& wv) {
                std::vector<ScriptEffect> effects;
                bool out = false;
                const bool ok = invokeLuaHook(
                    *rt, modId, holdsStill, rt->budget().formulaInstructions, 1, wv, effects,
                    [&](lua_State* Ls) { pushNpcTable(Ls, n); return 1; },
                    [&](lua_State* Ls) { out = lua_toboolean(Ls, -1) != 0; }
                );
                return ok ? out : false;
            };
        }
        if (variant >= 0) {
            hook.variant = [rt, modId, variant](
                const ScriptNpcSnapshot& n, ScriptWorldView& wv
            ) -> std::optional<ScriptVariantMultipliers> {
                std::vector<ScriptEffect> effects;
                std::optional<ScriptVariantMultipliers> out;
                (void)invokeLuaHook(
                    *rt, modId, variant, rt->budget().formulaInstructions, 1, wv, effects,
                    [&](lua_State* Ls) { pushNpcTable(Ls, n); return 1; },
                    [&](lua_State* Ls) {
                        if (lua_istable(Ls, -1)) {
                            out = ScriptVariantMultipliers{
                                luaPercentField(Ls, -1, "attack_percent"),
                                luaPercentField(Ls, -1, "move_speed_percent")
                            };
                        }
                    }
                );
                return out;
            };
        }
        if (retarget >= 0) {
            hook.retarget = [rt, modId, retarget](
                const ScriptNpcSnapshot& n, ScriptWorldView& wv
            ) -> std::optional<std::string> {
                std::vector<ScriptEffect> effects;
                std::optional<std::string> out;
                (void)invokeLuaHook(
                    *rt, modId, retarget, rt->budget().formulaInstructions, 1, wv, effects,
                    [&](lua_State* Ls) { pushNpcTable(Ls, n); return 1; },
                    [&](lua_State* Ls) {
                        if (lua_type(Ls, -1) == LUA_TSTRING) {
                            size_t len = 0;
                            const char* s = lua_tolstring(Ls, -1, &len);
                            out = s ? std::string(s, len) : std::string{};
                        }
                    }
                );
                return out;
            };
        }
        if (step >= 0) {
            hook.step = [rt, modId, step](const ScriptNpcSnapshot& n, ScriptWorldView& wv) {
                std::vector<ScriptEffect> effects;
                const bool ok = invokeLuaHook(
                    *rt, modId, step, rt->budget().actionInstructions, 0, wv, effects,
                    [&](lua_State* Ls) { pushNpcTable(Ls, n); return 1; }, nullptr
                );
                return ok ? effects : std::vector<ScriptEffect>{};
            };
        }
        if (mayBeElite >= 0) {
            hook.mayBeElite = [rt, modId, mayBeElite](int npcId, ScriptWorldView& wv) {
                std::vector<ScriptEffect> effects;
                bool out = true;
                const bool ok = invokeLuaHook(
                    *rt, modId, mayBeElite, rt->budget().formulaInstructions, 1, wv, effects,
                    [&](lua_State* Ls) { lua_pushinteger(Ls, static_cast<lua_Integer>(npcId)); return 1; },
                    [&](lua_State* Ls) { out = detail::isNilOrNone(Ls, -1) ? true : (lua_toboolean(Ls, -1) != 0); }
                );
                return ok ? out : true;
            };
        }
        if (killLockout >= 0) {
            hook.killLockoutTicks = [rt, modId, killLockout](int npcId, ScriptWorldView& wv) -> std::optional<int64_t> {
                std::vector<ScriptEffect> effects;
                std::optional<int64_t> out;
                (void)invokeLuaHook(
                    *rt, modId, killLockout, rt->budget().formulaInstructions, 1, wv, effects,
                    [&](lua_State* Ls) { lua_pushinteger(Ls, static_cast<lua_Integer>(npcId)); return 1; },
                    [&](lua_State* Ls) {
                        if (lua_type(Ls, -1) == LUA_TNUMBER) {
                            out = detail::toLongSafe(Ls, -1);
                        }
                    }
                );
                return out;
            };
        }
        rt->registry().registerMonsterHook(std::move(hook));
        return 0;
    });
}

int rUnitOrder(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        if (!lua_isfunction(L, 1)) throw std::runtime_error("bad argument #1 (function expected)");
        const int fnRef = LuaScriptRuntimeAccess::storeFnRef(*rt, L, 1);

        ScriptUnitOrderHook hook;
        hook.moduleId = modId;
        hook.onOrder = [rt, modId, fnRef](
            const ScriptPlayerSnapshot& p, const std::vector<std::string>& ids,
            std::string_view action, int tx, int ty, std::string_view targetId, ScriptWorldView& wv
        ) {
            std::vector<ScriptEffect> effects;
            const bool ok = invokeLuaHook(
                *rt, modId, fnRef, rt->budget().actionInstructions, 0, wv, effects,
                [&](lua_State* Ls) {
                    pushPlayerTable(Ls, p);
                    pushStringVecTable(Ls, ids);
                    lua_pushlstring(Ls, action.data(), action.size());
                    lua_pushinteger(Ls, static_cast<lua_Integer>(tx));
                    lua_pushinteger(Ls, static_cast<lua_Integer>(ty));
                    lua_pushlstring(Ls, targetId.data(), targetId.size());
                    return 6;
                },
                nullptr
            );
            return ok ? effects : std::vector<ScriptEffect>{};
        };
        rt->registry().registerUnitOrderHook(std::move(hook));
        return 0;
    });
}

} // namespace

void bindRegistrarHooks(lua_State* L, int regIdx, LuaScriptRuntime* rt, std::string_view moduleId) {
    setRegFn(L, regIdx, "combat_observer", &rCombatObserver, rt, moduleId);
    setRegFn(L, regIdx, "warp", &rWarp, rt, moduleId);
    setRegFn(L, regIdx, "on_enter_tile", &rOnEnterTile, rt, moduleId);
    setRegFn(L, regIdx, "boss", &rBoss, rt, moduleId);
    setRegFn(L, regIdx, "on_kill", &rOnKill, rt, moduleId);
    setRegFn(L, regIdx, "schedule", &rSchedule, rt, moduleId);
    setRegFn(L, regIdx, "object_gate", &rObjectGate, rt, moduleId);
    setRegFn(L, regIdx, "object_use", &rObjectUse, rt, moduleId);
    setRegFn(L, regIdx, "object_tick", &rObjectTick, rt, moduleId);
    setRegFn(L, regIdx, "npc_talk", &rNpcTalk, rt, moduleId);
    setRegFn(L, regIdx, "monster", &rMonster, rt, moduleId);
    setRegFn(L, regIdx, "unit_order", &rUnitOrder, rt, moduleId);
}

} // namespace morgana::script
