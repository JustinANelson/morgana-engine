#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

struct lua_State;
struct lua_Debug;

namespace morgana::domain::script {
class ScriptWorldView;
struct ScriptEffect;
}

namespace morgana::script {

struct WorldBindingContext;

enum class LuaExecStatus {
    Ok,
    SyntaxError,
    RuntimeError,
    BudgetExceeded,
    OutOfMemory,
};

struct LuaExecResult {
    LuaExecStatus status = LuaExecStatus::Ok;
    std::string value;
    std::string error;
    size_t memoryUsedBytes = 0;

    bool ok() const noexcept { return status == LuaExecStatus::Ok; }
};

struct LuaSandboxConfig {
    size_t maxMemoryBytes = 8 * 1024 * 1024;
    int64_t instructionBudget = 100'000;
    uint32_t hashSeed = 0;
};

struct LuaWorldContext {
    int64_t currentTick = 0;
    std::function<int64_t(int64_t minVal, int64_t maxVal)> randomFn;
};

// Hardened RAII C Lua 5.5.1 sandbox matching LuakSandbox security invariants:
// - hard memory ceiling via custom lua_Alloc
// - deterministic instruction budget via LUA_MASKCOUNT hook (uncatchable by pcall)
// - stripped dangerous globals (io, os, package, require, dofile, loadfile, load, loadstring, debug, collectgarbage)
// - disabled unseeded math.random / math.randomseed
// - text-only chunk loading ("t") rejecting binary bytecode
// - address-sanitized tostring() and error()
// - ReDoS-bounded string pattern matching (find, match, gmatch, gsub)
class LuaSandbox {
public:
    explicit LuaSandbox(LuaSandboxConfig config = {});
    ~LuaSandbox();

    LuaSandbox(const LuaSandbox&) = delete;
    LuaSandbox& operator=(const LuaSandbox&) = delete;
    LuaSandbox(LuaSandbox&&) = delete;
    LuaSandbox& operator=(LuaSandbox&&) = delete;

    void setWorldContext(LuaWorldContext context);

    // Binds the full domain ScriptWorldView and effect sink into the Lua global `world` table.
    // The caller must keep worldView and effectsOut alive while scripts execute against this binding.
    void bindWorldView(
        domain::script::ScriptWorldView& worldView,
        std::vector<domain::script::ScriptEffect>& effectsOut
    );

    LuaExecResult execute(std::string_view code, std::string_view chunkName = "script");
    LuaExecResult executeWithBudget(std::string_view code, int64_t instructionBudget, std::string_view chunkName = "script");

    lua_State* rawState() const noexcept { return L_; }
    size_t memoryUsedBytes() const noexcept { return memoryUsed_; }
    size_t maxMemoryBytes() const noexcept { return config_.maxMemoryBytes; }

    static std::string sanitizeAddresses(std::string_view raw);

private:
    static void* customAlloc(void* ud, void* ptr, size_t osize, size_t nsize);
    static void instructionHook(lua_State* L, lua_Debug* ar);

    void installHardening();
    void bindWorld();

    LuaSandboxConfig config_;
    LuaWorldContext world_;
    std::unique_ptr<WorldBindingContext> boundWorld_;
    lua_State* L_ = nullptr;
    size_t memoryUsed_ = 0;
    int64_t instructionsRemaining_ = 0;
    bool budgetExhausted_ = false;
    bool oomHit_ = false;
};

} // namespace morgana::script
