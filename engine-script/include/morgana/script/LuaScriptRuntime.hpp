#pragma once

#include "morgana/domain/script/ScriptBudget.hpp"
#include "morgana/domain/script/ScriptRegistry.hpp"
#include "morgana/domain/script/ScriptRuntime.hpp"
#include "morgana/domain/script/ScriptWorldView.hpp"

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::script {

class LuaSandbox;
struct LuaScriptRuntimeAccess;

// Sandboxed Lua 5.5.1 script runtime matching script-luak/.../LuakScriptRuntime.kt.
// Owns one hardened Lua VM with a shared `shared` table and an isolated `_ENV` per loaded module.
class LuaScriptRuntime final : public domain::script::ScriptRuntime {
public:
    static constexpr int kMaxConsecutiveFailures = 5;

    explicit LuaScriptRuntime(
        domain::script::ScriptBudget budget = {},
        domain::script::ScriptRegistry registry = {}
    );
    ~LuaScriptRuntime() override;

    LuaScriptRuntime(const LuaScriptRuntime&) = delete;
    LuaScriptRuntime& operator=(const LuaScriptRuntime&) = delete;
    LuaScriptRuntime(LuaScriptRuntime&&) = delete;
    LuaScriptRuntime& operator=(LuaScriptRuntime&&) = delete;

    // Optional profiler hook invoked as hookProfiler("lua:<moduleId>", block).
    std::function<void(std::string_view, const std::function<void()>&)> hookProfiler;

    const domain::script::ScriptBudget& budget() const noexcept override { return budget_; }
    domain::script::ScriptRegistry& registry() noexcept override { return registry_; }
    const domain::script::ScriptRegistry& registry() const noexcept override { return registry_; }

    domain::script::ScriptCompilationResult loadModule(
        std::string_view moduleId,
        std::string_view source,
        domain::script::ScriptWorldView& world
    ) override;

    void reset() override;
    bool hasModule(std::string_view moduleId) const override;
    std::vector<std::string> loadedModules() const override;
    bool isModuleDisabled(std::string_view moduleId) const override;
    domain::script::ScriptHealthStatus probeHealth() const override;
    domain::script::ScriptEvalResult evalSnippet(
        std::string_view source,
        domain::script::ScriptWorldView& world,
        int maxInstructions = 50'000
    ) override;

private:
    friend struct LuaScriptRuntimeAccess;

    void initSandbox();
    void recordSuccess(std::string_view moduleId);
    void recordFailure(std::string_view moduleId, std::string_view errorMessage);

    domain::script::ScriptBudget budget_;
    domain::script::ScriptRegistry registry_;
    std::unique_ptr<LuaSandbox> sandbox_;
    int sharedRef_ = -1;
    std::map<std::string, int> moduleEnvRefs_;
    std::vector<std::string> moduleLoadOrder_;
    std::map<std::string, int> moduleErrors_;
    std::set<std::string> disabledModules_;
    std::vector<int> fnRefs_;
};

} // namespace morgana::script
