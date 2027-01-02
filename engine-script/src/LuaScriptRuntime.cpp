#include "LuaScriptRuntimeInternal.hpp"
#include "morgana/domain/SchemaReflect.hpp"

#include <algorithm>
#include <limits>

namespace morgana::script {

using namespace domain::script;

namespace {

constexpr std::string_view kHealthProbeSource =
    "local s = 0; for i = 1, 5 do s = s + i end; return s == 15";
constexpr int64_t kHealthProbeInstructions = 1'000LL;

} // namespace

int LuaScriptRuntimeAccess::storeFnRef(LuaScriptRuntime& rt, lua_State* L, int idx) {
    lua_pushvalue(L, idx);
    const int ref = luaL_ref(L, LUA_REGISTRYINDEX);
    rt.fnRefs_.push_back(ref);
    return ref;
}

LuaScriptRuntime::LuaScriptRuntime(ScriptBudget budget, ScriptRegistry registry)
    : budget_(budget), registry_(std::move(registry)) {
    initSandbox();
}

LuaScriptRuntime::~LuaScriptRuntime() = default;

void LuaScriptRuntime::initSandbox() {
    LuaSandboxConfig cfg;
    cfg.maxMemoryBytes = budget_.memoryCeilingBytes > 0
        ? static_cast<size_t>(budget_.memoryCeilingBytes)
        : (8ULL * 1024 * 1024);
    cfg.instructionBudget = budget_.actionInstructions;
    sandbox_ = std::make_unique<LuaSandbox>(cfg);

    lua_State* L = sandbox_->rawState();
    lua_newtable(L);
    sharedRef_ = luaL_ref(L, LUA_REGISTRYINDEX);
    moduleEnvRefs_.clear();
    moduleLoadOrder_.clear();
    fnRefs_.clear();
}

ScriptCompilationResult LuaScriptRuntime::loadModule(
    std::string_view moduleId,
    std::string_view source,
    ScriptWorldView& world
) {
    const std::string modId(moduleId);
    if (disabledModules_.contains(modId)) {
        return ScriptCompileError{modId, "Module is disabled due to repeated errors", std::nullopt};
    }

    std::string syntaxErr;
    if (!sandbox_->checkSyntaxOnly(source, modId, syntaxErr)) {
        return ScriptCompileError{modId, syntaxErr.empty() ? "Compilation error" : syntaxErr, std::nullopt};
    }

    std::vector<ScriptEffect> initEffects;
    ScopedLuaCall scope(*sandbox_, world, initEffects);
    lua_State* L = scope.L;

    // Bind global `world` table for initialization (and refresh live _G.world).
    bindWorldTable(L, sandbox_->worldBindingContext());

    // Build isolated module _ENV with metatable { __index = _G }.
    lua_newtable(L);
    const int envIdx = lua_gettop(L);

    lua_newtable(L);
    lua_pushglobaltable(L);
    lua_setfield(L, -2, "__index");
    lua_setmetatable(L, envIdx);

    // env.shared = sharedTable
    lua_rawgeti(L, LUA_REGISTRYINDEX, sharedRef_);
    lua_setfield(L, envIdx, "shared");

    // env.register = { ... }
    lua_newtable(L);
    const int regIdx = lua_gettop(L);
    bindRegistrarCore(L, regIdx, this, modId);
    bindRegistrarHooks(L, regIdx, this, modId);
    lua_setfield(L, envIdx, "register");

    // Track module env in registry so closures stay anchored across GC sweeps.
    lua_pushvalue(L, envIdx);
    const int envRef = luaL_ref(L, LUA_REGISTRYINDEX);

    const auto outcome = sandbox_->loadAndRunInEnv(source, modId, envIdx, budget_.actionInstructions);

    // Remove temporary `register` and any `world` shadow from module _ENV so hooks always see live _G.world.
    lua_pushnil(L);
    lua_setfield(L, envIdx, "register");
    lua_pushnil(L);
    lua_setfield(L, envIdx, "world");

    if (!moduleEnvRefs_.contains(modId)) {
        moduleLoadOrder_.push_back(modId);
    } else {
        luaL_unref(L, LUA_REGISTRYINDEX, moduleEnvRefs_[modId]);
    }
    moduleEnvRefs_[modId] = envRef;

    if (!outcome.ok()) {
        return ScriptCompileError{
            modId,
            outcome.error.empty() ? "Execution error" : outcome.error,
            std::nullopt
        };
    }

    return ScriptCompileSuccess{modId};
}

void LuaScriptRuntime::reset() {
    moduleErrors_.clear();
    disabledModules_.clear();
    registry_.clear();
    initSandbox();
}

bool LuaScriptRuntime::hasModule(std::string_view moduleId) const {
    return moduleEnvRefs_.contains(std::string(moduleId));
}

std::vector<std::string> LuaScriptRuntime::loadedModules() const {
    return moduleLoadOrder_;
}

bool LuaScriptRuntime::isModuleDisabled(std::string_view moduleId) const {
    return disabledModules_.contains(std::string(moduleId));
}

ScriptEvalResult LuaScriptRuntime::evalSnippet(
    std::string_view source,
    ScriptWorldView& world,
    int maxInstructions
) {
    ScriptEvalResult result;
    const int64_t limit = std::clamp<int>(maxInstructions, 100, 500'000);

    LuaSandboxConfig cfg;
    cfg.maxMemoryBytes = budget_.memoryCeilingBytes > 0
        ? static_cast<size_t>(budget_.memoryCeilingBytes)
        : (8ULL * 1024 * 1024);
    cfg.instructionBudget = limit;
    LuaSandbox evalBox(cfg);

    std::vector<ScriptEffect> effects;
    evalBox.bindWorldView(world, effects);

    std::string retVal;
    const auto outcome = evalBox.evalChunkExact(source, "<eval>", limit, retVal);

    result.instructionsUsed = static_cast<int>(
        std::clamp<int64_t>(outcome.instructionsUsed, 0, std::numeric_limits<int>::max())
    );
    result.effects.reserve(effects.size());
    for (const auto& e : effects) {
        result.effects.push_back(domain::schema::toJson(e).dump());
    }

    if (outcome.ok()) {
        result.ok = true;
        result.returnValue = std::move(retVal);
    } else {
        result.ok = false;
        result.error = outcome.error.empty() ? "Execution error" : outcome.error;
    }
    return result;
}

ScriptHealthStatus LuaScriptRuntime::probeHealth() const {
    ScriptHealthStatus status;
    if (!disabledModules_.empty()) {
        status.healthy = false;
        status.disabledModules.assign(disabledModules_.begin(), disabledModules_.end());
        std::string msg = "Disabled script module(s): ";
        for (size_t i = 0; i < status.disabledModules.size(); ++i) {
            if (i > 0) msg += ", ";
            msg += status.disabledModules[i];
        }
        status.lastError = std::move(msg);
        return status;
    }

    LuaSandboxConfig cfg;
    cfg.maxMemoryBytes = budget_.memoryCeilingBytes > 0
        ? static_cast<size_t>(budget_.memoryCeilingBytes)
        : (8ULL * 1024 * 1024);
    cfg.instructionBudget = kHealthProbeInstructions;
    LuaSandbox probeBox(cfg);

    std::string retVal;
    const auto outcome = probeBox.evalChunkExact(kHealthProbeSource, "__health_probe__", kHealthProbeInstructions, retVal);
    if (!outcome.ok()) {
        status.healthy = false;
        status.lastError = "Health probe failed in '__runtime__': " + outcome.error;
        return status;
    }
    if (retVal != "true") {
        status.healthy = false;
        status.lastError = "Health probe returned unexpected result in '__runtime__': " + retVal;
        return status;
    }
    status.healthy = true;
    return status;
}

void LuaScriptRuntime::recordSuccess(std::string_view moduleId) {
    moduleErrors_[std::string(moduleId)] = 0;
}

void LuaScriptRuntime::recordFailure(std::string_view moduleId, std::string_view /*errorMessage*/) {
    const std::string key(moduleId);
    const int count = moduleErrors_[key] + 1;
    moduleErrors_[key] = count;
    if (count >= kMaxConsecutiveFailures) {
        disabledModules_.insert(key);
    }
}

} // namespace morgana::script
