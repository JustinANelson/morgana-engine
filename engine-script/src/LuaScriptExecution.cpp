#include "LuaScriptRuntimeInternal.hpp"

#include <algorithm>
#include <cctype>

namespace morgana::script {

using namespace domain::script;

void pushItemTable(lua_State* L, const ScriptItemSubject& item) {
    lua_newtable(L);
    detail::setInt(L, "id", item.id);
    detail::setStr(L, "name", item.name);
    detail::setStr(L, "type", item.type);
    detail::setInt(L, "level_req", item.levelReq);
}

std::vector<std::string> luaStringList(lua_State* L, int idx, std::string_view what) {
    if (detail::isNilOrNone(L, idx)) return {};
    if (!lua_istable(L, idx)) {
        throw std::runtime_error(std::string(what) + " must be a list of strings");
    }
    const int absI = detail::absIdx(L, idx);
    const lua_Unsigned len = lua_rawlen(L, absI);
    std::vector<std::string> out;
    out.reserve(static_cast<size_t>(len));
    for (lua_Unsigned i = 1; i <= len; ++i) {
        lua_rawgeti(L, absI, static_cast<lua_Integer>(i));
        const int t = lua_type(L, -1);
        if (t != LUA_TSTRING && t != LUA_TNUMBER) {
            lua_pop(L, 1);
            throw std::runtime_error(std::string(what) + " must be a list of strings");
        }
        out.push_back(detail::luaValueToText(L, -1));
        lua_pop(L, 1);
    }
    return out;
}

std::vector<int> luaIntList(lua_State* L, int idx, std::string_view what) {
    if (detail::isNilOrNone(L, idx)) return {};
    if (!lua_istable(L, idx)) {
        throw std::runtime_error(std::string(what) + " must be a list of numbers");
    }
    const int absI = detail::absIdx(L, idx);
    const lua_Unsigned len = lua_rawlen(L, absI);
    std::vector<int> out;
    out.reserve(static_cast<size_t>(len));
    for (lua_Unsigned i = 1; i <= len; ++i) {
        lua_rawgeti(L, absI, static_cast<lua_Integer>(i));
        if (lua_type(L, -1) != LUA_TNUMBER) {
            lua_pop(L, 1);
            throw std::runtime_error(std::string(what) + " must be a list of numbers");
        }
        out.push_back(detail::toIntSafe(L, -1));
        lua_pop(L, 1);
    }
    return out;
}

int luaPercentField(lua_State* L, int tblIdx, const char* name) {
    lua_getfield(L, detail::absIdx(L, tblIdx), name);
    int out = 100;
    if (lua_type(L, -1) == LUA_TNUMBER) {
        out = std::clamp(detail::toIntSafe(L, -1), 0, 1000);
    }
    lua_pop(L, 1);
    return out;
}

bool isValidPluginId(std::string_view id) noexcept {
    if (id.size() < 2 || id.size() > 32) return false;
    const unsigned char first = static_cast<unsigned char>(id[0]);
    if (first < 'a' || first > 'z') return false;
    for (size_t i = 1; i < id.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(id[i]);
        const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
        if (!ok) return false;
    }
    return true;
}

void pushStringMapTable(lua_State* L, const std::map<std::string, std::string>& values) {
    lua_newtable(L);
    for (const auto& [k, v] : values) {
        detail::setStr(L, k.c_str(), v);
    }
}

void pushLongMapTable(lua_State* L, const std::map<std::string, int64_t>& values) {
    lua_newtable(L);
    for (const auto& [k, v] : values) {
        detail::setInt(L, k.c_str(), v);
    }
}

void pushStringVecTable(lua_State* L, const std::vector<std::string>& values) {
    lua_createtable(L, static_cast<int>(values.size()), 0);
    for (size_t i = 0; i < values.size(); ++i) {
        lua_pushlstring(L, values[i].data(), values[i].size());
        lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
    }
}

bool invokeLuaHook(
    LuaScriptRuntime& rt,
    std::string_view moduleId,
    int fnRef,
    int64_t instructionBudget,
    int nresults,
    ScriptWorldView& worldView,
    std::vector<ScriptEffect>& effectsOut,
    const std::function<int(lua_State*)>& pushArgs,
    const std::function<void(lua_State*)>& readResult,
    std::string* errorOut
) {
    if (rt.isModuleDisabled(moduleId)) {
        if (errorOut) *errorOut = "Module '" + std::string(moduleId) + "' is disabled";
        return false;
    }

    auto& sb = LuaScriptRuntimeAccess::sandbox(rt);
    ScopedLuaCall scope(sb, worldView, effectsOut);
    lua_State* L = scope.L;

    // Refresh _G.world so both the passed `world` argument and implicit global reads see this call's context.
    bindWorldTable(L, sb.worldBindingContext());

    int pushed = 0;
    if (pushArgs) {
        pushed = pushArgs(L);
    }
    lua_getglobal(L, "world");
    ++pushed;

    LuaCallOutcome outcome;
    LuaScriptRuntimeAccess::profile(rt, moduleId, [&]() {
        outcome = sb.callFunctionRef(fnRef, pushed, nresults, instructionBudget, false);
    });

    if (!outcome.ok()) {
        LuaScriptRuntimeAccess::recordFailure(rt, moduleId, outcome.error);
        if (errorOut) *errorOut = outcome.error;
        return false;
    }

    LuaScriptRuntimeAccess::recordSuccess(rt, moduleId);
    if (readResult) {
        readResult(L);
    }
    return true;
}

ScriptCommandResult executeLuaCommand(
    LuaScriptRuntime& rt, std::string_view moduleId, int fnRef,
    const ScriptPlayerSnapshot& player, const std::vector<std::string>& args,
    ScriptWorldView& worldView
) {
    ScriptCommandResult res;
    if (rt.isModuleDisabled(moduleId)) {
        res.handled = false;
        res.feedbackMessage = "Module '" + std::string(moduleId) + "' is disabled";
        return res;
    }
    std::vector<ScriptEffect> effects;
    std::string err;
    std::optional<std::string> feedback;
    const bool ok = invokeLuaHook(
        rt, moduleId, fnRef, rt.budget().commandInstructions, 1, worldView, effects,
        [&](lua_State* L) {
            pushPlayerTable(L, player);
            pushStringVecTable(L, args);
            return 2;
        },
        [&](lua_State* L) {
            if (lua_type(L, -1) == LUA_TSTRING) {
                size_t len = 0;
                const char* s = lua_tolstring(L, -1, &len);
                feedback = s ? std::string(s, len) : std::string{};
            }
        },
        &err
    );
    if (ok) {
        res.handled = true;
        res.feedbackMessage = std::move(feedback);
        res.effects = std::move(effects);
    } else {
        res.handled = false;
        res.feedbackMessage = "Script error in " + std::string(moduleId) + ": " + err;
    }
    return res;
}

int64_t executeLuaFormula(
    LuaScriptRuntime& rt, std::string_view moduleId, int fnRef,
    const std::map<std::string, int64_t>& params, ScriptWorldView& worldView
) {
    std::vector<ScriptEffect> effects;
    int64_t value = 0;
    (void)invokeLuaHook(
        rt, moduleId, fnRef, rt.budget().formulaInstructions, 1, worldView, effects,
        [&](lua_State* L) {
            pushLongMapTable(L, params);
            return 1;
        },
        [&](lua_State* L) {
            if (lua_type(L, -1) == LUA_TNUMBER) {
                value = detail::toLongSafe(L, -1);
            }
        }
    );
    return value;
}

std::vector<ScriptEffect> executeLuaEventCommand(
    LuaScriptRuntime& rt, std::string_view moduleId, int fnRef,
    const ScriptPlayerSnapshot& player, int eventId,
    const std::map<std::string, std::string>& params, ScriptWorldView& worldView
) {
    std::vector<ScriptEffect> effects;
    const bool ok = invokeLuaHook(
        rt, moduleId, fnRef, rt.budget().eventInstructions, 0, worldView, effects,
        [&](lua_State* L) {
            pushPlayerTable(L, player);
            lua_pushinteger(L, static_cast<lua_Integer>(eventId));
            pushStringMapTable(L, params);
            return 3;
        },
        nullptr
    );
    return ok ? effects : std::vector<ScriptEffect>{};
}

bool executeLuaEventCondition(
    LuaScriptRuntime& rt, std::string_view moduleId, int fnRef,
    const ScriptPlayerSnapshot& player, int eventId,
    const std::map<std::string, std::string>& params, ScriptWorldView& worldView
) {
    std::vector<ScriptEffect> effects;
    bool result = false;
    const bool ok = invokeLuaHook(
        rt, moduleId, fnRef, rt.budget().eventInstructions, 1, worldView, effects,
        [&](lua_State* L) {
            pushPlayerTable(L, player);
            lua_pushinteger(L, static_cast<lua_Integer>(eventId));
            pushStringMapTable(L, params);
            return 3;
        },
        [&](lua_State* L) {
            result = lua_toboolean(L, -1) != 0;
        }
    );
    return ok ? result : false;
}

std::vector<ScriptEffect> executeLuaAction(
    LuaScriptRuntime& rt, std::string_view moduleId, int fnRef,
    std::string_view characterId,
    const std::map<std::string, std::string>& params, ScriptWorldView& worldView
) {
    std::vector<ScriptEffect> effects;
    const bool ok = invokeLuaHook(
        rt, moduleId, fnRef, rt.budget().actionInstructions, 0, worldView, effects,
        [&](lua_State* L) {
            lua_pushlstring(L, characterId.data(), characterId.size());
            pushStringMapTable(L, params);
            return 2;
        },
        nullptr
    );
    return ok ? effects : std::vector<ScriptEffect>{};
}

std::vector<ScriptEffect> executeLuaCombatAttack(
    LuaScriptRuntime& rt, std::string_view moduleId, int fnRef,
    std::string_view characterId, ScriptWorldView& worldView
) {
    std::vector<ScriptEffect> effects;
    const bool ok = invokeLuaHook(
        rt, moduleId, fnRef, rt.budget().actionInstructions, 0, worldView, effects,
        [&](lua_State* L) {
            lua_pushlstring(L, characterId.data(), characterId.size());
            return 1;
        },
        nullptr
    );
    return ok ? effects : std::vector<ScriptEffect>{};
}

std::vector<ScriptEffect> executeLuaCombatCast(
    LuaScriptRuntime& rt, std::string_view moduleId, int fnRef,
    std::string_view characterId, int spellId,
    std::optional<std::string_view> targetEntityId,
    int targetTileX, int targetTileY, ScriptWorldView& worldView
) {
    std::vector<ScriptEffect> effects;
    const bool ok = invokeLuaHook(
        rt, moduleId, fnRef, rt.budget().actionInstructions, 0, worldView, effects,
        [&](lua_State* L) {
            lua_pushlstring(L, characterId.data(), characterId.size());
            lua_pushinteger(L, static_cast<lua_Integer>(spellId));
            if (targetEntityId.has_value()) {
                lua_pushlstring(L, targetEntityId->data(), targetEntityId->size());
            } else {
                lua_pushnil(L);
            }
            lua_pushinteger(L, static_cast<lua_Integer>(targetTileX));
            lua_pushinteger(L, static_cast<lua_Integer>(targetTileY));
            return 5;
        },
        nullptr
    );
    return ok ? effects : std::vector<ScriptEffect>{};
}

std::vector<ScriptEffect> executeLuaCombatTick(
    LuaScriptRuntime& rt, std::string_view moduleId, int fnRef,
    ScriptWorldView& worldView
) {
    std::vector<ScriptEffect> effects;
    const bool ok = invokeLuaHook(
        rt, moduleId, fnRef, rt.budget().actionInstructions, 0, worldView, effects,
        nullptr, nullptr
    );
    return ok ? effects : std::vector<ScriptEffect>{};
}

std::vector<ScriptEffect> executeLuaCombatAction(
    LuaScriptRuntime& rt, std::string_view moduleId, int fnRef,
    std::string_view characterId, std::string_view actionId,
    const std::map<std::string, std::string>& params, ScriptWorldView& worldView
) {
    std::vector<ScriptEffect> effects;
    const bool ok = invokeLuaHook(
        rt, moduleId, fnRef, rt.budget().actionInstructions, 0, worldView, effects,
        [&](lua_State* L) {
            lua_pushlstring(L, characterId.data(), characterId.size());
            lua_pushlstring(L, actionId.data(), actionId.size());
            pushStringMapTable(L, params);
            return 3;
        },
        nullptr
    );
    return ok ? effects : std::vector<ScriptEffect>{};
}

} // namespace morgana::script
