#pragma once

#include "LuaBindingHelpers.hpp"
#include "morgana/script/LuaSandbox.hpp"
#include "morgana/script/LuaScriptRuntime.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::script {

struct LuaScriptRuntimeAccess {
    static LuaSandbox& sandbox(LuaScriptRuntime& rt) noexcept { return *rt.sandbox_; }
    static int sharedRef(const LuaScriptRuntime& rt) noexcept { return rt.sharedRef_; }
    static int storeFnRef(LuaScriptRuntime& rt, lua_State* L, int idx);
    static void recordSuccess(LuaScriptRuntime& rt, std::string_view moduleId) { rt.recordSuccess(moduleId); }
    static void recordFailure(LuaScriptRuntime& rt, std::string_view moduleId, std::string_view err) {
        rt.recordFailure(moduleId, err);
    }

    template <typename Fn>
    static void profile(LuaScriptRuntime& rt, std::string_view moduleId, Fn&& fn) {
        if (!rt.hookProfiler) {
            fn();
            return;
        }
        const std::string tag = "lua:" + std::string(moduleId);
        rt.hookProfiler(tag, std::forward<Fn>(fn));
    }
};

// Shared RAII scope that saves & restores LuaSandbox's WorldBindingContext targets and Lua stack top,
// and triggers a GC sweep on exit so temporary allocations never accumulate across calls.
struct ScopedLuaCall {
    LuaSandbox& sb;
    lua_State* L = nullptr;
    int savedTop = 0;
    domain::script::ScriptWorldView* prevWorld = nullptr;
    std::vector<domain::script::ScriptEffect>* prevEffects = nullptr;
    int prevSpawnCounter = 0;

    ScopedLuaCall(
        LuaSandbox& sandboxIn,
        domain::script::ScriptWorldView& worldView,
        std::vector<domain::script::ScriptEffect>& effectsOut
    ) : sb(sandboxIn), L(sandboxIn.rawState()), savedTop(lua_gettop(L)) {
        sb.setWorldBindingTargets(&worldView, &effectsOut, 0, &prevWorld, &prevEffects, &prevSpawnCounter);
    }

    ~ScopedLuaCall() {
        sb.setWorldBindingTargets(prevWorld, prevEffects, prevSpawnCounter, nullptr, nullptr, nullptr);
        lua_settop(L, savedTop);
        sb.runGc();
    }
};

// Small helpers shared across execution & registrar files.
void pushItemTable(lua_State* L, const domain::script::ScriptItemSubject& item);
std::vector<std::string> luaStringList(lua_State* L, int idx, std::string_view what);
std::vector<int> luaIntList(lua_State* L, int idx, std::string_view what);
int luaPercentField(lua_State* L, int tblIdx, const char* name);
bool isValidPluginId(std::string_view id) noexcept;
void pushStringMapTable(lua_State* L, const std::map<std::string, std::string>& values);
void pushLongMapTable(lua_State* L, const std::map<std::string, int64_t>& values);
void pushStringVecTable(lua_State* L, const std::vector<std::string>& values);

// Core execution entry points (LuaScriptExecution.cpp)
domain::script::ScriptCommandResult executeLuaCommand(
    LuaScriptRuntime& rt, std::string_view moduleId, int fnRef,
    const domain::script::ScriptPlayerSnapshot& player,
    const std::vector<std::string>& args,
    domain::script::ScriptWorldView& worldView
);
int64_t executeLuaFormula(
    LuaScriptRuntime& rt, std::string_view moduleId, int fnRef,
    const std::map<std::string, int64_t>& params,
    domain::script::ScriptWorldView& worldView
);
std::vector<domain::script::ScriptEffect> executeLuaEventCommand(
    LuaScriptRuntime& rt, std::string_view moduleId, int fnRef,
    const domain::script::ScriptPlayerSnapshot& player, int eventId,
    const std::map<std::string, std::string>& params,
    domain::script::ScriptWorldView& worldView
);
bool executeLuaEventCondition(
    LuaScriptRuntime& rt, std::string_view moduleId, int fnRef,
    const domain::script::ScriptPlayerSnapshot& player, int eventId,
    const std::map<std::string, std::string>& params,
    domain::script::ScriptWorldView& worldView
);
std::vector<domain::script::ScriptEffect> executeLuaAction(
    LuaScriptRuntime& rt, std::string_view moduleId, int fnRef,
    std::string_view characterId,
    const std::map<std::string, std::string>& params,
    domain::script::ScriptWorldView& worldView
);
std::vector<domain::script::ScriptEffect> executeLuaCombatAttack(
    LuaScriptRuntime& rt, std::string_view moduleId, int fnRef,
    std::string_view characterId, domain::script::ScriptWorldView& worldView
);
std::vector<domain::script::ScriptEffect> executeLuaCombatCast(
    LuaScriptRuntime& rt, std::string_view moduleId, int fnRef,
    std::string_view characterId, int spellId,
    std::optional<std::string_view> targetEntityId,
    int targetTileX, int targetTileY,
    domain::script::ScriptWorldView& worldView
);
std::vector<domain::script::ScriptEffect> executeLuaCombatTick(
    LuaScriptRuntime& rt, std::string_view moduleId, int fnRef,
    domain::script::ScriptWorldView& worldView
);
std::vector<domain::script::ScriptEffect> executeLuaCombatAction(
    LuaScriptRuntime& rt, std::string_view moduleId, int fnRef,
    std::string_view characterId, std::string_view actionId,
    const std::map<std::string, std::string>& params,
    domain::script::ScriptWorldView& worldView
);

// Helper to invoke a Lua hook closure with pushed arguments and a freshly bound world table.
// `pushArgs(L)` pushes all arguments before the trailing `world` argument and returns their count.
// `readResult(L, nresults)` reads the Lua return values while the call frame is still intact.
bool invokeLuaHook(
    LuaScriptRuntime& rt,
    std::string_view moduleId,
    int fnRef,
    int64_t instructionBudget,
    int nresults,
    domain::script::ScriptWorldView& worldView,
    std::vector<domain::script::ScriptEffect>& effectsOut,
    const std::function<int(lua_State*)>& pushArgs,
    const std::function<void(lua_State*)>& readResult,
    std::string* errorOut = nullptr
);

inline void setRegFn(
    lua_State* L, int regIdx, const char* name, lua_CFunction fn,
    LuaScriptRuntime* rt, std::string_view moduleId
) {
    lua_pushlightuserdata(L, rt);
    lua_pushlstring(L, moduleId.data(), moduleId.size());
    lua_pushcclosure(L, fn, 2);
    lua_setfield(L, regIdx, name);
}

inline LuaScriptRuntime* regRuntime(lua_State* L) {
    return static_cast<LuaScriptRuntime*>(lua_touserdata(L, lua_upvalueindex(1)));
}

inline std::string regModuleId(lua_State* L) {
    size_t len = 0;
    const char* s = lua_tolstring(L, lua_upvalueindex(2), &len);
    return s ? std::string(s, len) : std::string{};
}

// Registrar installers
void bindRegistrarCore(lua_State* L, int regIdx, LuaScriptRuntime* rt, std::string_view moduleId);
void bindRegistrarHooks(lua_State* L, int regIdx, LuaScriptRuntime* rt, std::string_view moduleId);

} // namespace morgana::script
