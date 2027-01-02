#include "morgana/script/LuaSandbox.hpp"
#include "morgana/script/LuaPatternLimits.hpp"
#include "morgana/script/LuaSandboxBindings.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
}

namespace morgana::script {

namespace {

constexpr std::array<const char*, 10> kForbiddenGlobals = {
    "io", "os", "package", "require", "dofile", "loadfile",
    "load", "loadstring", "debug", "collectgarbage"
};

bool isHexChar(unsigned char c) noexcept {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
           (c >= 'A' && c <= 'F') || c == 'x' || c == 'X';
}

bool startsWithAt(std::string_view hay, size_t pos, std::string_view needle) noexcept {
    return pos + needle.size() <= hay.size() && hay.substr(pos, needle.size()) == needle;
}

int sanitizedToString(lua_State* L) {
    // Upvalue 1 holds the original tostring function.
    lua_settop(L, 1);
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_insert(L, 1);
    lua_call(L, 1, 1);
    size_t len = 0;
    const char* s = lua_tolstring(L, 1, &len);
    const std::string clean = LuaSandbox::sanitizeAddresses(s ? std::string_view(s, len) : std::string_view("nil"));
    lua_pushlstring(L, clean.data(), clean.size());
    return 1;
}

int sanitizedError(lua_State* L) {
    const int top = lua_gettop(L);
    const int type = top >= 1 ? lua_type(L, 1) : LUA_TNIL;
    lua_Integer level = top >= 2 ? luaL_optinteger(L, 2, 1) : 1;

    lua_pushvalue(L, lua_upvalueindex(1));
    if (type == LUA_TTABLE || type == LUA_TUSERDATA) {
        lua_pushstring(L, lua_typename(L, type));
    } else if (top >= 1) {
        lua_pushvalue(L, 1);
    } else {
        lua_pushnil(L);
    }
    lua_pushinteger(L, level);
    lua_call(L, 2, 0);
    return 0;
}

int boundedStringPatternFn(lua_State* L) {
    // Upvalue 1: original function, upvalue 2: function name, upvalue 3: isFind flag.
    const char* funcName = lua_tostring(L, lua_upvalueindex(2));
    const bool isFind = lua_toboolean(L, lua_upvalueindex(3)) != 0;
    const int nargs = lua_gettop(L);

    if (nargs >= 2 && lua_isstring(L, 1) && lua_isstring(L, 2)) {
        const bool plain = isFind && nargs >= 4 && lua_toboolean(L, 4) != 0;
        if (!plain) {
            size_t subjLen = 0;
            size_t patLen = 0;
            const char* subj = lua_tolstring(L, 1, &subjLen);
            const char* pat = lua_tolstring(L, 2, &patLen);
            if (auto err = LuaPatternLimits::subjectViolation(funcName, std::string_view(subj, subjLen))) {
                return luaL_error(L, "%s", err->c_str());
            }
            if (auto err = LuaPatternLimits::patternViolation(funcName, std::string_view(pat, patLen))) {
                return luaL_error(L, "%s", err->c_str());
            }
        }
    }

    lua_pushvalue(L, lua_upvalueindex(1));
    lua_insert(L, 1);
    lua_call(L, nargs, LUA_MULTRET);
    return lua_gettop(L);
}

int luaWorldRandom(lua_State* L) {
    auto* ctx = static_cast<LuaWorldContext*>(lua_touserdata(L, lua_upvalueindex(1)));
    const int64_t minVal = static_cast<int64_t>(luaL_optinteger(L, 1, 1));
    const int64_t maxVal = static_cast<int64_t>(luaL_optinteger(L, 2, 100));
    if (minVal > maxVal) {
        return luaL_error(L, "world.random min (%lld) > max (%lld)",
                          static_cast<long long>(minVal), static_cast<long long>(maxVal));
    }
    if (!ctx || !ctx->randomFn) {
        return luaL_error(L, "world.random is not configured");
    }
    const int64_t out = ctx->randomFn(minVal, maxVal);
    lua_pushinteger(L, static_cast<lua_Integer>(out));
    return 1;
}

std::string popErrorString(lua_State* L) {
    size_t len = 0;
    const char* s = lua_tolstring(L, -1, &len);
    std::string out = s ? LuaSandbox::sanitizeAddresses(std::string_view(s, len)) : "unknown Lua error";
    lua_pop(L, 1);
    return out;
}

std::string valueToResultString(lua_State* L, int idx) {
    if (lua_isnil(L, idx) || lua_isnone(L, idx)) return "nil";
    if (lua_isboolean(L, idx)) return lua_toboolean(L, idx) ? "true" : "false";
    size_t len = 0;
    const char* s = luaL_tolstring(L, idx, &len);
    std::string out = s ? LuaSandbox::sanitizeAddresses(std::string_view(s, len)) : "";
    lua_pop(L, 1);
    return out;
}

} // namespace

std::string LuaSandbox::sanitizeAddresses(std::string_view raw) {
    static constexpr std::array<std::string_view, 3> kPrefixes = {
        "table:", "userdata:", "function:"
    };
    std::string out;
    out.reserve(raw.size());
    size_t i = 0;
    while (i < raw.size()) {
        bool matched = false;
        for (std::string_view p : kPrefixes) {
            if (startsWithAt(raw, i, p)) {
                size_t j = i + p.size();
                while (j < raw.size() && std::isspace(static_cast<unsigned char>(raw[j]))) ++j;
                const size_t hexStart = j;
                while (j < raw.size() && isHexChar(static_cast<unsigned char>(raw[j]))) ++j;
                if (j > hexStart) {
                    out.append(p.substr(0, p.size() - 1));
                    i = j;
                    matched = true;
                    break;
                }
            }
        }
        if (!matched) {
            out.push_back(raw[i]);
            ++i;
        }
    }
    return out;
}

void* LuaSandbox::customAlloc(void* ud, void* ptr, size_t osize, size_t nsize) {
    auto* self = static_cast<LuaSandbox*>(ud);
    if (nsize == 0) {
        if (ptr != nullptr) {
            self->memoryUsed_ = (osize <= self->memoryUsed_) ? (self->memoryUsed_ - osize) : 0;
            std::free(ptr);
        }
        return nullptr;
    }

    const size_t prev = (ptr != nullptr) ? osize : 0;
    if (nsize > prev) {
        const size_t delta = nsize - prev;
        if (self->memoryUsed_ > self->config_.maxMemoryBytes ||
            delta > self->config_.maxMemoryBytes - self->memoryUsed_) {
            self->oomHit_ = true;
            return nullptr;
        }
    }

    void* next = std::realloc(ptr, nsize);
    if (next == nullptr) {
        self->oomHit_ = true;
        return nullptr;
    }
    if (nsize >= prev) self->memoryUsed_ += (nsize - prev);
    else self->memoryUsed_ -= (prev - nsize);
    return next;
}

void LuaSandbox::instructionHook(lua_State* L, lua_Debug* /*ar*/) {
    void* ud = nullptr;
    lua_getallocf(L, &ud);
    auto* box = static_cast<LuaSandbox*>(ud);
    if (!box) return;

    if (box->budgetExhausted_ || box->instructionsRemaining_ <= 0) {
        box->budgetExhausted_ = true;
        // Drop mask count to 1 so an inner pcall cannot catch and continue looping.
        lua_sethook(L, &LuaSandbox::instructionHook, LUA_MASKCOUNT, 1);
        luaL_error(L, "script instruction budget exceeded");
        return;
    }

    const int64_t step = box->trackExactInstructions_
        ? int64_t(1)
        : std::min<int64_t>(box->instructionsRemaining_, 1000);
    box->instructionsRemaining_ -= step;
    if (box->instructionsRemaining_ <= 0) {
        box->budgetExhausted_ = true;
        lua_sethook(L, &LuaSandbox::instructionHook, LUA_MASKCOUNT, 1);
        luaL_error(L, "script instruction budget exceeded");
        return;
    }

    const int nextStep = box->trackExactInstructions_
        ? 1
        : static_cast<int>(std::min<int64_t>(box->instructionsRemaining_, 1000));
    box->instructionStep_ = nextStep;
    lua_sethook(L, &LuaSandbox::instructionHook, LUA_MASKCOUNT, std::max(1, nextStep));
}

LuaSandbox::LuaSandbox(LuaSandboxConfig config) : config_(config) {
#if LUA_VERSION_NUM >= 505
    L_ = lua_newstate(&LuaSandbox::customAlloc, this, config_.hashSeed);
#else
    L_ = lua_newstate(&LuaSandbox::customAlloc, this);
#endif
    if (!L_) {
        throw std::bad_alloc();
    }
    installHardening();
    bindWorld();
}

LuaSandbox::~LuaSandbox() {
    if (L_) {
        lua_close(L_);
        L_ = nullptr;
    }
}

void LuaSandbox::installHardening() {
    // Open only safe standard libraries; omit io, os, package, debug, coroutine.
    luaL_requiref(L_, LUA_GNAME, luaopen_base, 1);
    lua_pop(L_, 1);
    luaL_requiref(L_, LUA_TABLIBNAME, luaopen_table, 1);
    lua_pop(L_, 1);
    luaL_requiref(L_, LUA_STRLIBNAME, luaopen_string, 1);
    lua_pop(L_, 1);
    luaL_requiref(L_, LUA_MATHLIBNAME, luaopen_math, 1);
    lua_pop(L_, 1);
    luaL_requiref(L_, LUA_UTF8LIBNAME, luaopen_utf8, 1);
    lua_pop(L_, 1);

    for (const char* name : kForbiddenGlobals) {
        lua_pushnil(L_);
        lua_setglobal(L_, name);
    }

    // Remove unseeded math.random / math.randomseed.
    lua_getglobal(L_, "math");
    if (lua_istable(L_, -1)) {
        lua_pushnil(L_);
        lua_setfield(L_, -2, "random");
        lua_pushnil(L_);
        lua_setfield(L_, -2, "randomseed");
    }
    lua_pop(L_, 1);

    // Sanitize tostring().
    lua_getglobal(L_, "tostring");
    if (lua_isfunction(L_, -1)) {
        lua_pushcclosure(L_, &sanitizedToString, 1);
        lua_setglobal(L_, "tostring");
    } else {
        lua_pop(L_, 1);
    }

    // Sanitize error() so table/userdata addresses cannot leak.
    lua_getglobal(L_, "error");
    if (lua_isfunction(L_, -1)) {
        lua_pushcclosure(L_, &sanitizedError, 1);
        lua_setglobal(L_, "error");
    } else {
        lua_pop(L_, 1);
    }

    // Wrap string pattern functions against catastrophic backtracking (also protects s:match(...)).
    lua_getglobal(L_, "string");
    if (lua_istable(L_, -1)) {
        for (std::string_view fn : LuaPatternLimits::kPatternFuncs) {
            const std::string fnStr(fn);
            lua_getfield(L_, -1, fnStr.c_str());
            if (lua_isfunction(L_, -1)) {
                lua_pushlstring(L_, fn.data(), fn.size());
                lua_pushboolean(L_, fn == "find" ? 1 : 0);
                lua_pushcclosure(L_, &boundedStringPatternFn, 3);
                lua_setfield(L_, -2, fnStr.c_str());
            } else {
                lua_pop(L_, 1);
            }
        }
    }
    lua_pop(L_, 1);
}

void LuaSandbox::bindWorld() {
    lua_newtable(L_);
    lua_pushinteger(L_, static_cast<lua_Integer>(world_.currentTick));
    lua_setfield(L_, -2, "tick");

    lua_pushlightuserdata(L_, &world_);
    lua_pushcclosure(L_, &luaWorldRandom, 1);
    lua_setfield(L_, -2, "random");

    lua_setglobal(L_, "world");
}

void LuaSandbox::setWorldContext(LuaWorldContext context) {
    world_ = std::move(context);
    lua_getglobal(L_, "world");
    if (lua_istable(L_, -1)) {
        lua_pushinteger(L_, static_cast<lua_Integer>(world_.currentTick));
        lua_setfield(L_, -2, "tick");
    }
    lua_pop(L_, 1);
}

void LuaSandbox::bindWorldView(
    domain::script::ScriptWorldView& worldView,
    std::vector<domain::script::ScriptEffect>& effectsOut
) {
    if (!boundWorld_) {
        boundWorld_ = std::make_unique<WorldBindingContext>();
    }
    boundWorld_->worldView = &worldView;
    boundWorld_->effectsOut = &effectsOut;
    boundWorld_->spawnCounter = 0;
    bindWorldTable(L_, boundWorld_.get());
}

void LuaSandbox::setWorldBindingTargets(
    domain::script::ScriptWorldView* worldView,
    std::vector<domain::script::ScriptEffect>* effectsOut,
    int spawnCounter,
    domain::script::ScriptWorldView** prevWorldViewOut,
    std::vector<domain::script::ScriptEffect>** prevEffectsOut,
    int* prevSpawnCounterOut
) {
    if (!boundWorld_) {
        boundWorld_ = std::make_unique<WorldBindingContext>();
    }
    if (prevWorldViewOut) *prevWorldViewOut = boundWorld_->worldView;
    if (prevEffectsOut) *prevEffectsOut = boundWorld_->effectsOut;
    if (prevSpawnCounterOut) *prevSpawnCounterOut = boundWorld_->spawnCounter;
    boundWorld_->worldView = worldView;
    boundWorld_->effectsOut = effectsOut;
    boundWorld_->spawnCounter = spawnCounter;
}

void LuaSandbox::armBudget(int64_t instructionBudget, bool trackExact) {
    budgetExhausted_ = false;
    oomHit_ = false;
    trackExactInstructions_ = trackExact;
    instructionsBudgeted_ = instructionBudget;
    instructionsRemaining_ = instructionBudget;
    const int step = trackExact ? 1 : static_cast<int>(std::min<int64_t>(instructionBudget, 1000));
    instructionStep_ = std::max(1, step);
    lua_sethook(L_, &LuaSandbox::instructionHook, LUA_MASKCOUNT, static_cast<int>(instructionStep_));
}

void LuaSandbox::disarmBudget() {
    lua_sethook(L_, nullptr, 0, 0);
}

int64_t LuaSandbox::computeInstructionsUsed() const noexcept {
    if (instructionsBudgeted_ <= 0) return 0;
    const int64_t rem = std::clamp<int64_t>(instructionsRemaining_, 0, instructionsBudgeted_);
    return instructionsBudgeted_ - rem;
}

void LuaSandbox::runGc() {
    if (L_) {
        lua_gc(L_, LUA_GCCOLLECT, 0);
    }
}

bool LuaSandbox::checkSyntaxOnly(std::string_view code, std::string_view chunkName, std::string& errorOut) {
    const std::string chunkStr(chunkName);
    const int loadStatus = luaL_loadbufferx(L_, code.data(), code.size(), chunkStr.c_str(), "t");
    if (loadStatus != LUA_OK) {
        errorOut = popErrorString(L_);
        return false;
    }
    lua_pop(L_, 1);
    errorOut.clear();
    return true;
}

LuaCallOutcome LuaSandbox::loadAndRunInEnv(
    std::string_view code,
    std::string_view chunkName,
    int envIdx,
    int64_t instructionBudget
) {
    LuaCallOutcome outcome;
    if (instructionBudget <= 0) {
        outcome.status = LuaExecStatus::BudgetExceeded;
        outcome.error = "script instruction budget exceeded";
        return outcome;
    }
    const int absEnv = lua_absindex(L_, envIdx);
    const std::string chunkStr(chunkName);
    const int loadStatus = luaL_loadbufferx(L_, code.data(), code.size(), chunkStr.c_str(), "t");
    if (loadStatus != LUA_OK) {
        outcome.status = (loadStatus == LUA_ERRMEM || oomHit_) ? LuaExecStatus::OutOfMemory : LuaExecStatus::SyntaxError;
        outcome.error = popErrorString(L_);
        return outcome;
    }
    // Bind chunk's _ENV upvalue (upvalue #1) to the module's isolated environment table.
    lua_pushvalue(L_, absEnv);
    if (lua_setupvalue(L_, -2, 1) == nullptr) {
        lua_pop(L_, 1);
    }

    armBudget(instructionBudget, false);
    const int callStatus = lua_pcall(L_, 0, 0, 0);
    disarmBudget();
    outcome.instructionsUsed = computeInstructionsUsed();

    if (budgetExhausted_) {
        outcome.status = LuaExecStatus::BudgetExceeded;
        outcome.error = (callStatus != LUA_OK && lua_gettop(L_) > 0) ? popErrorString(L_) : "script instruction budget exceeded";
        return outcome;
    }
    if (callStatus != LUA_OK) {
        outcome.status = (callStatus == LUA_ERRMEM || oomHit_) ? LuaExecStatus::OutOfMemory : LuaExecStatus::RuntimeError;
        outcome.error = popErrorString(L_);
        return outcome;
    }
    return outcome;
}

LuaCallOutcome LuaSandbox::callFunctionRef(
    int fnRef,
    int nargs,
    int nresults,
    int64_t instructionBudget,
    bool trackExactInstructions
) {
    LuaCallOutcome outcome;
    if (instructionBudget <= 0) {
        if (nargs > 0) lua_pop(L_, nargs);
        outcome.status = LuaExecStatus::BudgetExceeded;
        outcome.error = "script instruction budget exceeded";
        return outcome;
    }
    lua_rawgeti(L_, LUA_REGISTRYINDEX, fnRef);
    lua_insert(L_, -(nargs + 1));

    armBudget(instructionBudget, trackExactInstructions);
    const int callStatus = lua_pcall(L_, nargs, nresults, 0);
    disarmBudget();
    outcome.instructionsUsed = computeInstructionsUsed();

    if (budgetExhausted_) {
        outcome.status = LuaExecStatus::BudgetExceeded;
        outcome.error = (callStatus != LUA_OK && lua_gettop(L_) > 0) ? popErrorString(L_) : "script instruction budget exceeded";
        return outcome;
    }
    if (callStatus != LUA_OK) {
        outcome.status = (callStatus == LUA_ERRMEM || oomHit_) ? LuaExecStatus::OutOfMemory : LuaExecStatus::RuntimeError;
        outcome.error = popErrorString(L_);
        return outcome;
    }
    return outcome;
}

LuaCallOutcome LuaSandbox::evalChunkExact(
    std::string_view code,
    std::string_view chunkName,
    int64_t instructionBudget,
    std::string& returnValueOut
) {
    LuaCallOutcome outcome;
    returnValueOut.clear();
    if (instructionBudget <= 0) {
        outcome.status = LuaExecStatus::BudgetExceeded;
        outcome.error = "script instruction budget exceeded";
        return outcome;
    }
    const std::string chunkStr(chunkName);
    const int loadStatus = luaL_loadbufferx(L_, code.data(), code.size(), chunkStr.c_str(), "t");
    if (loadStatus != LUA_OK) {
        outcome.status = (loadStatus == LUA_ERRMEM || oomHit_) ? LuaExecStatus::OutOfMemory : LuaExecStatus::SyntaxError;
        outcome.error = popErrorString(L_);
        return outcome;
    }

    armBudget(instructionBudget, true);
    const int callStatus = lua_pcall(L_, 0, 1, 0);
    disarmBudget();
    outcome.instructionsUsed = computeInstructionsUsed();

    if (budgetExhausted_) {
        outcome.status = LuaExecStatus::BudgetExceeded;
        outcome.error = (callStatus != LUA_OK && lua_gettop(L_) > 0) ? popErrorString(L_) : "script instruction budget exceeded";
        return outcome;
    }
    if (callStatus != LUA_OK) {
        outcome.status = (callStatus == LUA_ERRMEM || oomHit_) ? LuaExecStatus::OutOfMemory : LuaExecStatus::RuntimeError;
        outcome.error = popErrorString(L_);
        return outcome;
    }
    if (!lua_isnil(L_, -1) && !lua_isnone(L_, -1)) {
        returnValueOut = valueToResultString(L_, -1);
    }
    lua_pop(L_, 1);
    return outcome;
}

LuaExecResult LuaSandbox::execute(std::string_view code, std::string_view chunkName) {
    return executeWithBudget(code, config_.instructionBudget, chunkName);
}

LuaExecResult LuaSandbox::executeWithBudget(
    std::string_view code,
    int64_t instructionBudget,
    std::string_view chunkName
) {
    LuaExecResult result;
    if (instructionBudget <= 0) {
        result.status = LuaExecStatus::BudgetExceeded;
        result.error = "script instruction budget exceeded";
        result.memoryUsedBytes = memoryUsed_;
        return result;
    }

    const std::string chunkStr(chunkName);
    // Mode "t" strictly rejects precompiled binary bytecode chunks.
    const int loadStatus = luaL_loadbufferx(L_, code.data(), code.size(), chunkStr.c_str(), "t");
    if (loadStatus != LUA_OK) {
        if (loadStatus == LUA_ERRMEM || oomHit_) {
            result.status = LuaExecStatus::OutOfMemory;
        } else {
            result.status = LuaExecStatus::SyntaxError;
        }
        result.error = popErrorString(L_);
        result.memoryUsedBytes = memoryUsed_;
        return result;
    }

    armBudget(instructionBudget, false);
    const int callStatus = lua_pcall(L_, 0, 1, 0);
    disarmBudget();

    if (budgetExhausted_) {
        if (callStatus != LUA_OK && lua_gettop(L_) > 0) {
            result.error = popErrorString(L_);
        } else {
            if (lua_gettop(L_) > 0) lua_pop(L_, 1);
            result.error = "script instruction budget exceeded";
        }
        result.status = LuaExecStatus::BudgetExceeded;
        result.memoryUsedBytes = memoryUsed_;
        return result;
    }

    if (callStatus != LUA_OK) {
        result.status = (callStatus == LUA_ERRMEM || oomHit_)
            ? LuaExecStatus::OutOfMemory
            : LuaExecStatus::RuntimeError;
        result.error = popErrorString(L_);
        result.memoryUsedBytes = memoryUsed_;
        return result;
    }

    result.status = LuaExecStatus::Ok;
    result.value = valueToResultString(L_, -1);
    lua_pop(L_, 1);
    result.memoryUsedBytes = memoryUsed_;
    return result;
}

} // namespace morgana::script
