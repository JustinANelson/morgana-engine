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

struct LuaCallOutcome {
    LuaExecStatus status = LuaExecStatus::Ok;
    std::string error;
    int64_t instructionsUsed = 0;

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

    // Replaces the active WorldBindingContext target pointers and returns the previous values.
    // Used by LuaScriptRuntime to isolate nested/re-entrant hook invocations.
    void setWorldBindingTargets(
        domain::script::ScriptWorldView* worldView,
        std::vector<domain::script::ScriptEffect>* effectsOut,
        int spawnCounter,
        domain::script::ScriptWorldView** prevWorldViewOut,
        std::vector<domain::script::ScriptEffect>** prevEffectsOut,
        int* prevSpawnCounterOut
    );

    LuaExecResult execute(std::string_view code, std::string_view chunkName = "script");
    LuaExecResult executeWithBudget(std::string_view code, int64_t instructionBudget, std::string_view chunkName = "script");

    // Compiles source with text-only mode ("t") without executing it.
    bool checkSyntaxOnly(std::string_view code, std::string_view chunkName, std::string& errorOut);

    // Compiles source ("t"), binds its _ENV upvalue to stack index envIdx, and executes under budget.
    LuaCallOutcome loadAndRunInEnv(std::string_view code, std::string_view chunkName, int envIdx, int64_t instructionBudget);

    // Calls a function stored in LUA_REGISTRYINDEX (fnRef) with the top nargs values on the stack.
    LuaCallOutcome callFunctionRef(int fnRef, int nargs, int nresults, int64_t instructionBudget, bool trackExactInstructions = false);

    // Compiles and evaluates a snippet with exact per-instruction counting.
    LuaCallOutcome evalChunkExact(std::string_view code, std::string_view chunkName, int64_t instructionBudget, std::string& returnValueOut);

    // Forces a full garbage collection cycle so per-call allocations do not accumulate toward the memory ceiling.
    void runGc();

    lua_State* rawState() const noexcept { return L_; }
    WorldBindingContext* worldBindingContext() noexcept { return boundWorld_.get(); }
    size_t memoryUsedBytes() const noexcept { return memoryUsed_; }
    size_t maxMemoryBytes() const noexcept { return config_.maxMemoryBytes; }

    static std::string sanitizeAddresses(std::string_view raw);

private:
    static void* customAlloc(void* ud, void* ptr, size_t osize, size_t nsize);
    static void instructionHook(lua_State* L, lua_Debug* ar);

    void installHardening();
    void bindWorld();
    void armBudget(int64_t instructionBudget, bool trackExact);
    void disarmBudget();
    int64_t computeInstructionsUsed() const noexcept;

    LuaSandboxConfig config_;
    LuaWorldContext world_;
    std::unique_ptr<WorldBindingContext> boundWorld_;
    lua_State* L_ = nullptr;
    size_t memoryUsed_ = 0;
    int64_t instructionsBudgeted_ = 0;
    int64_t instructionsRemaining_ = 0;
    int64_t instructionStep_ = 1000;
    bool trackExactInstructions_ = false;
    bool budgetExhausted_ = false;
    bool oomHit_ = false;
};

} // namespace morgana::script
