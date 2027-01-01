#pragma once

#include "morgana/domain/script/ScriptBudget.hpp"
#include "morgana/domain/script/ScriptRegistry.hpp"
#include "morgana/domain/script/ScriptWorldView.hpp"

#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace morgana::domain::script {

struct ScriptCompileSuccess {
    std::string moduleId;
};

struct ScriptCompileError {
    std::string moduleId;
    std::string message;
    std::optional<int> line = std::nullopt;
};

using ScriptCompilationResult = std::variant<ScriptCompileSuccess, ScriptCompileError>;

struct ScriptEvalResult {
    bool ok = false;
    std::vector<std::string> effects;
    int instructionsUsed = 0;
    std::string returnValue;
    std::string error;
};

struct ScriptHealthStatus {
    bool healthy = true;
    std::vector<std::string> disabledModules;
    std::optional<std::string> lastError = std::nullopt;
};

class ScriptRuntime {
public:
    virtual ~ScriptRuntime() = default;

    virtual const ScriptBudget& budget() const noexcept = 0;
    virtual ScriptRegistry& registry() noexcept = 0;
    virtual const ScriptRegistry& registry() const noexcept = 0;

    virtual ScriptCompilationResult loadModule(std::string_view moduleId, std::string_view source, ScriptWorldView& world) = 0;
    virtual void reset() = 0;
    virtual bool hasModule(std::string_view moduleId) const = 0;
    virtual std::vector<std::string> loadedModules() const = 0;
    virtual bool isModuleDisabled(std::string_view /*moduleId*/) const { return false; }
    virtual ScriptHealthStatus probeHealth() const { return ScriptHealthStatus{true, {}, std::nullopt}; }
    virtual ScriptEvalResult evalSnippet(std::string_view /*source*/, ScriptWorldView& /*world*/, int /*maxInstructions*/ = 50000) {
        return ScriptEvalResult{false, {}, 0, "", "evalSnippet not supported"};
    }
};

class NoOpScriptRuntime final : public ScriptRuntime {
public:
    explicit NoOpScriptRuntime(ScriptBudget budget = {}) : budget_(budget) {}

    const ScriptBudget& budget() const noexcept override { return budget_; }
    ScriptRegistry& registry() noexcept override { return registry_; }
    const ScriptRegistry& registry() const noexcept override { return registry_; }

    ScriptCompilationResult loadModule(std::string_view moduleId, std::string_view /*source*/, ScriptWorldView& /*world*/) override {
        std::string id(moduleId);
        modules_.insert(id);
        return ScriptCompileSuccess{std::move(id)};
    }

    void reset() override {
        modules_.clear();
        registry_.clear();
    }

    bool hasModule(std::string_view moduleId) const override {
        return modules_.contains(std::string(moduleId));
    }

    std::vector<std::string> loadedModules() const override {
        return {modules_.begin(), modules_.end()};
    }

private:
    ScriptBudget budget_;
    ScriptRegistry registry_;
    std::set<std::string> modules_;
};

} // namespace morgana::domain::script
