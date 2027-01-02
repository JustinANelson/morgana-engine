#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <variant>

namespace morgana::script {

struct ScriptValidationValid {
    std::string moduleId;
    bool operator==(const ScriptValidationValid&) const = default;
};

struct ScriptValidationInvalid {
    std::string moduleId;
    std::string message;
    std::optional<int> line = std::nullopt;
    bool operator==(const ScriptValidationInvalid&) const = default;
};

using ScriptValidationResult = std::variant<ScriptValidationValid, ScriptValidationInvalid>;

// Exact port of script-luak/.../LuakScriptValidator.kt.
// Checks forbidden sandbox tokens, Lua 5.5.1 syntax, and static pattern literal limits.
struct LuaScriptValidator {
    static ScriptValidationResult validate(std::string_view moduleId, std::string_view source);
};

} // namespace morgana::script
