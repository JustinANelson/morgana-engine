#include "LuaScriptRuntimeInternal.hpp"
#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <stdexcept>

namespace morgana::script {

namespace {

using namespace domain::script;

int rCommand(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        const std::string name = detail::checkStr(L, 1);
        const std::string desc = detail::optStr(L, 2, "");
        const int minAccess = detail::optInt(L, 3, 0);
        if (!lua_isfunction(L, 4)) {
            throw std::runtime_error("bad argument #4 (function expected)");
        }
        const int fnRef = LuaScriptRuntimeAccess::storeFnRef(*rt, L, 4);
        ScriptCommandDefinition def;
        def.name = name;
        def.description = desc;
        def.minAccessLevel = minAccess;
        def.handler = [rt, modId, fnRef](
            const ScriptPlayerSnapshot& p, const std::vector<std::string>& args, ScriptWorldView& wv
        ) {
            return executeLuaCommand(*rt, modId, fnRef, p, args, wv);
        };
        rt->registry().registerCommand(std::move(def));
        return 0;
    });
}

int rFormula(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        if (detail::isNilOrNone(L, 1) || detail::isNilOrNone(L, 2)) return 0;
        const std::string name = detail::checkStr(L, 1);
        if (!lua_isfunction(L, 2)) throw std::runtime_error("bad argument #2 (function expected)");
        const int fnRef = LuaScriptRuntimeAccess::storeFnRef(*rt, L, 2);
        rt->registry().registerFormula(name, [rt, modId, fnRef](
            const std::map<std::string, int64_t>& params, ScriptWorldView& wv
        ) {
            return executeLuaFormula(*rt, modId, fnRef, params, wv);
        });
        return 0;
    });
}

int rEventCommand(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        if (detail::isNilOrNone(L, 1) || detail::isNilOrNone(L, 2)) return 0;
        const std::string id = detail::checkStr(L, 1);
        if (!lua_isfunction(L, 2)) throw std::runtime_error("bad argument #2 (function expected)");
        const int fnRef = LuaScriptRuntimeAccess::storeFnRef(*rt, L, 2);
        rt->registry().registerEventCommand(id, [rt, modId, fnRef](
            const ScriptPlayerSnapshot& p, int eventId,
            const std::map<std::string, std::string>& params, ScriptWorldView& wv
        ) {
            return executeLuaEventCommand(*rt, modId, fnRef, p, eventId, params, wv);
        });
        return 0;
    });
}

int rEventCondition(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        if (detail::isNilOrNone(L, 1) || detail::isNilOrNone(L, 2)) return 0;
        const std::string id = detail::checkStr(L, 1);
        if (!lua_isfunction(L, 2)) throw std::runtime_error("bad argument #2 (function expected)");
        const int fnRef = LuaScriptRuntimeAccess::storeFnRef(*rt, L, 2);
        rt->registry().registerEventCondition(id, [rt, modId, fnRef](
            const ScriptPlayerSnapshot& p, int eventId,
            const std::map<std::string, std::string>& params, ScriptWorldView& wv
        ) {
            return executeLuaEventCondition(*rt, modId, fnRef, p, eventId, params, wv);
        });
        return 0;
    });
}

int rAction(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        if (detail::isNilOrNone(L, 1) || detail::isNilOrNone(L, 2)) return 0;
        const std::string id = detail::checkStr(L, 1);
        if (!lua_isfunction(L, 2)) throw std::runtime_error("bad argument #2 (function expected)");
        const int fnRef = LuaScriptRuntimeAccess::storeFnRef(*rt, L, 2);
        rt->registry().registerAction(id, [rt, modId, fnRef](
            std::string_view charId, const std::map<std::string, std::string>& params, ScriptWorldView& wv
        ) {
            return executeLuaAction(*rt, modId, fnRef, charId, params, wv);
        });
        return 0;
    });
}

int optFnField(LuaScriptRuntime& rt, lua_State* L, int tblIdx, const char* name) {
    lua_getfield(L, detail::absIdx(L, tblIdx), name);
    int ref = -1;
    if (lua_isfunction(L, -1)) {
        ref = LuaScriptRuntimeAccess::storeFnRef(rt, L, -1);
    }
    lua_pop(L, 1);
    return ref;
}

int rCombat(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        if (!lua_istable(L, 1)) throw std::runtime_error("bad argument #1 (table expected)");
        const int onAttack = optFnField(*rt, L, 1, "on_attack");
        const int onCast = optFnField(*rt, L, 1, "on_cast");
        const int onTickProj = optFnField(*rt, L, 1, "on_tick_projectiles");
        const int onTickPlayers = optFnField(*rt, L, 1, "on_tick_players");
        const int handleAction = optFnField(*rt, L, 1, "handle_action");

        ScriptCombatHooks hooks;
        if (onAttack >= 0) {
            hooks.onPlayerAttack = [rt, modId, onAttack](std::string_view charId, ScriptWorldView& wv) {
                return executeLuaCombatAttack(*rt, modId, onAttack, charId, wv);
            };
        }
        if (onCast >= 0) {
            hooks.onPlayerCastSpell = [rt, modId, onCast](
                std::string_view charId, int spellId, std::optional<std::string_view> targetId,
                int tx, int ty, ScriptWorldView& wv
            ) {
                return executeLuaCombatCast(*rt, modId, onCast, charId, spellId, targetId, tx, ty, wv);
            };
        }
        if (onTickProj >= 0) {
            hooks.onTickProjectiles = [rt, modId, onTickProj](ScriptWorldView& wv) {
                return executeLuaCombatTick(*rt, modId, onTickProj, wv);
            };
        }
        if (onTickPlayers >= 0) {
            hooks.onTickPlayers = [rt, modId, onTickPlayers](ScriptWorldView& wv) {
                return executeLuaCombatTick(*rt, modId, onTickPlayers, wv);
            };
        }
        if (handleAction >= 0) {
            hooks.handleAction = [rt, modId, handleAction](
                std::string_view charId, std::string_view actionId,
                const std::map<std::string, std::string>& params, ScriptWorldView& wv
            ) {
                return executeLuaCombatAction(*rt, modId, handleAction, charId, actionId, params, wv);
            };
        }
        rt->registry().registerCombatHooks(std::move(hooks));
        return 0;
    });
}

int rPlugin(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        if (!lua_istable(L, 1)) throw std::runtime_error("register.plugin: table expected");

        lua_getfield(L, 1, "id");
        if (detail::isNilOrNone(L, -1)) {
            lua_pop(L, 1);
            throw std::runtime_error("register.plugin: id is required");
        }
        const std::string id = detail::checkStr(L, -1);
        lua_pop(L, 1);

        if (!isValidPluginId(id)) {
            throw std::runtime_error(
                "register.plugin: id '" + id +
                "' must be 2-32 characters: lowercase letters, digits, - and _, starting with a letter"
            );
        }

        lua_getfield(L, 1, "replaces");
        const auto replacesVec = luaStringList(L, -1, "register.plugin replaces");
        lua_pop(L, 1);

        const std::string_view luaPluginsKey = domain::sim::optionalModuleKey(domain::sim::OptionalModule::LUA_PLUGINS);
        for (const auto& r : replacesVec) {
            if (!domain::sim::optionalModuleFromConfigKey(r).has_value() || r == luaPluginsKey) {
                throw std::runtime_error(
                    "register.plugin: '" + r +
                    "' is not an engine system a plugin can replace (use a name from server.json modules, such as threat or promotion)"
                );
            }
        }

        lua_getfield(L, 1, "requires");
        const auto requiresVec = luaStringList(L, -1, "register.plugin requires");
        lua_pop(L, 1);

        for (const auto& r : requiresVec) {
            if (!domain::sim::optionalModuleFromConfigKey(r).has_value() &&
                !domain::sim::ModuleRegistry::isCustomId(r)) {
                throw std::runtime_error(
                    "register.plugin: '" + r +
                    "' is not a system (use the names in server.json modules, such as parties or instancing)"
                );
            }
        }

        ScriptPluginManifest manifest;
        manifest.moduleId = modId;
        manifest.id = id;
        manifest.name = detail::fieldExactStr(L, 1, "name", "");
        manifest.version = detail::fieldExactStr(L, 1, "version", "");
        manifest.description = detail::fieldExactStr(L, 1, "description", "");
        manifest.requiresModules.insert(requiresVec.begin(), requiresVec.end());
        manifest.replaces.insert(replacesVec.begin(), replacesVec.end());
        rt->registry().registerPlugin(std::move(manifest));
        return 0;
    });
}

int rRequirement(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        if (!lua_isfunction(L, 1)) throw std::runtime_error("bad argument #1 (function expected)");
        const int fnRef = LuaScriptRuntimeAccess::storeFnRef(*rt, L, 1);

        ScriptRequirementHook hook;
        hook.moduleId = modId;
        hook.check = [rt, modId, fnRef](
            const ScriptRequirementSubject& subject, const ScriptPlayerSnapshot& player, ScriptWorldView& wv
        ) -> std::optional<std::string> {
            std::vector<ScriptEffect> effects;
            std::optional<std::string> out;
            (void)invokeLuaHook(
                *rt, modId, fnRef, rt->budget().formulaInstructions, 1, wv, effects,
                [&](lua_State* Ls) {
                    lua_newtable(Ls);
                    detail::setStr(Ls, "kind", subject.kind);
                    detail::setInt(Ls, "id", subject.id);
                    detail::setStr(Ls, "name", subject.name);
                    detail::setInt(Ls, "level_req", subject.levelReq);
                    pushPlayerTable(Ls, player);
                    return 2;
                },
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
        rt->registry().registerRequirementHook(std::move(hook));
        return 0;
    });
}

int rMayFight(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        if (!lua_isfunction(L, 1)) throw std::runtime_error("bad argument #1 (function expected)");
        const int fnRef = LuaScriptRuntimeAccess::storeFnRef(*rt, L, 1);

        ScriptFightHook hook;
        hook.moduleId = modId;
        hook.check = [rt, modId, fnRef](
            const ScriptPlayerSnapshot& a, const ScriptPlayerSnapshot& b, ScriptWorldView& wv
        ) -> std::optional<bool> {
            std::vector<ScriptEffect> effects;
            std::optional<bool> out;
            (void)invokeLuaHook(
                *rt, modId, fnRef, rt->budget().formulaInstructions, 1, wv, effects,
                [&](lua_State* Ls) {
                    pushPlayerTable(Ls, a);
                    pushPlayerTable(Ls, b);
                    return 2;
                },
                [&](lua_State* Ls) {
                    if (lua_type(Ls, -1) == LUA_TBOOLEAN) {
                        out = lua_toboolean(Ls, -1) != 0;
                    }
                }
            );
            return out;
        };
        rt->registry().registerFightHook(std::move(hook));
        return 0;
    });
}

int rTick(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        if (detail::isNilOrNone(L, 1)) return 0;

        int fnRef = -1;
        std::string stage(ScriptTickStage::kAfterEvents);
        int every = 1;
        if (lua_isfunction(L, 1)) {
            fnRef = LuaScriptRuntimeAccess::storeFnRef(*rt, L, 1);
        } else if (lua_istable(L, 1)) {
            fnRef = optFnField(*rt, L, 1, "run");
            if (fnRef < 0) throw std::runtime_error("register.tick: give a run function");
            lua_getfield(L, 1, "stage");
            if (!detail::isNilOrNone(L, -1)) {
                stage = detail::luaValueToText(L, -1);
                lua_pop(L, 1);
                if (!ScriptTickStage::isValid(stage)) {
                    throw std::runtime_error("register.tick: stage must be one of after_events, after_npcs");
                }
            } else {
                lua_pop(L, 1);
            }
            lua_getfield(L, 1, "every");
            if (!detail::isNilOrNone(L, -1)) {
                const bool badType = (lua_type(L, -1) != LUA_TNUMBER);
                const int val = badType ? 0 : detail::toIntSafe(L, -1);
                lua_pop(L, 1);
                if (badType || val < 1 || val > 72'000) {
                    throw std::runtime_error("register.tick: every must be a number of ticks from 1 to 72000");
                }
                every = val;
            } else {
                lua_pop(L, 1);
            }
        } else {
            throw std::runtime_error("register.tick: give a function or a table");
        }

        ScriptTickHook hook;
        hook.moduleId = modId;
        hook.stage = std::move(stage);
        hook.everyTicks = every;
        hook.run = [rt, modId, fnRef](ScriptWorldView& wv) {
            std::vector<ScriptEffect> effects;
            const bool ok = invokeLuaHook(
                *rt, modId, fnRef, rt->budget().actionInstructions, 0, wv, effects, nullptr, nullptr
            );
            return ok ? effects : std::vector<ScriptEffect>{};
        };
        rt->registry().registerTickHook(std::move(hook));
        return 0;
    });
}

int rItemUse(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        if (!lua_istable(L, 1)) throw std::runtime_error("bad argument #1 (table expected)");
        const int fnRef = optFnField(*rt, L, 1, "use");
        if (fnRef < 0) throw std::runtime_error("register.item_use: give a use function");
        lua_getfield(L, 1, "items");
        const auto ids = luaIntList(L, -1, "register.item_use items");
        lua_pop(L, 1);

        ScriptItemUseHook hook;
        hook.moduleId = modId;
        hook.itemIds.insert(ids.begin(), ids.end());
        hook.use = [rt, modId, fnRef](
            const ScriptItemSubject& item, const ScriptPlayerSnapshot& player, int slotIndex, ScriptWorldView& wv
        ) {
            std::vector<ScriptEffect> effects;
            bool handled = false;
            const bool ok = invokeLuaHook(
                *rt, modId, fnRef, rt->budget().actionInstructions, 1, wv, effects,
                [&](lua_State* Ls) {
                    pushItemTable(Ls, item);
                    pushPlayerTable(Ls, player);
                    lua_pushinteger(Ls, static_cast<lua_Integer>(slotIndex + 1));
                    return 3;
                },
                [&](lua_State* Ls) {
                    handled = lua_toboolean(Ls, -1) != 0;
                }
            );
            return ok ? ScriptItemUseResult{handled, std::move(effects)} : ScriptItemUseResult{false, {}};
        };
        rt->registry().registerItemUseHook(std::move(hook));
        return 0;
    });
}

int rActionGate(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        if (!lua_istable(L, 1)) throw std::runtime_error("bad argument #1 (table expected)");
        const int fnRef = optFnField(*rt, L, 1, "blocks");
        if (fnRef < 0) throw std::runtime_error("register.action_gate: give a blocks function");
        lua_getfield(L, 1, "activities");
        const auto acts = luaStringList(L, -1, "register.action_gate activities");
        lua_pop(L, 1);
        for (const auto& a : acts) {
            if (!ScriptActivity::isValid(a)) {
                throw std::runtime_error(
                    "register.action_gate: '" + a +
                    "' is not an activity (use move, attack, cast, use_item, trade)"
                );
            }
        }

        ScriptActionGateHook hook;
        hook.moduleId = modId;
        hook.activities.insert(acts.begin(), acts.end());
        hook.blocks = [rt, modId, fnRef](
            const ScriptPlayerSnapshot& player, std::string_view activity, ScriptWorldView& wv
        ) {
            std::vector<ScriptEffect> effects;
            bool blocked = false;
            const bool ok = invokeLuaHook(
                *rt, modId, fnRef, rt->budget().formulaInstructions, 1, wv, effects,
                [&](lua_State* Ls) {
                    pushPlayerTable(Ls, player);
                    lua_pushlstring(Ls, activity.data(), activity.size());
                    return 2;
                },
                [&](lua_State* Ls) {
                    blocked = lua_toboolean(Ls, -1) != 0;
                }
            );
            return ok ? blocked : false;
        };
        rt->registry().registerActionGateHook(std::move(hook));
        return 0;
    });
}

int rOnInterrupt(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* rt = regRuntime(L);
        const std::string modId = regModuleId(L);
        if (!lua_isfunction(L, 1)) throw std::runtime_error("bad argument #1 (function expected)");
        const int fnRef = LuaScriptRuntimeAccess::storeFnRef(*rt, L, 1);

        ScriptInterruptHook hook;
        hook.moduleId = modId;
        hook.run = [rt, modId, fnRef](const ScriptPlayerSnapshot& player, ScriptWorldView& wv) {
            std::vector<ScriptEffect> effects;
            const bool ok = invokeLuaHook(
                *rt, modId, fnRef, rt->budget().actionInstructions, 0, wv, effects,
                [&](lua_State* Ls) {
                    pushPlayerTable(Ls, player);
                    return 1;
                },
                nullptr
            );
            return ok ? effects : std::vector<ScriptEffect>{};
        };
        rt->registry().registerInterruptHook(std::move(hook));
        return 0;
    });
}

} // namespace

void bindRegistrarCore(lua_State* L, int regIdx, LuaScriptRuntime* rt, std::string_view moduleId) {
    setRegFn(L, regIdx, "command", &rCommand, rt, moduleId);
    setRegFn(L, regIdx, "formula", &rFormula, rt, moduleId);
    setRegFn(L, regIdx, "event_command", &rEventCommand, rt, moduleId);
    setRegFn(L, regIdx, "event_condition", &rEventCondition, rt, moduleId);
    setRegFn(L, regIdx, "action", &rAction, rt, moduleId);
    setRegFn(L, regIdx, "combat", &rCombat, rt, moduleId);
    setRegFn(L, regIdx, "plugin", &rPlugin, rt, moduleId);
    setRegFn(L, regIdx, "requirement", &rRequirement, rt, moduleId);
    setRegFn(L, regIdx, "may_fight", &rMayFight, rt, moduleId);
    setRegFn(L, regIdx, "tick", &rTick, rt, moduleId);
    setRegFn(L, regIdx, "item_use", &rItemUse, rt, moduleId);
    setRegFn(L, regIdx, "action_gate", &rActionGate, rt, moduleId);
    setRegFn(L, regIdx, "on_interrupt", &rOnInterrupt, rt, moduleId);
}

} // namespace morgana::script
