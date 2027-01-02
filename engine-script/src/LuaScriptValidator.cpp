#include "morgana/script/LuaScriptValidator.hpp"
#include "morgana/script/LuaPatternLiteralCheck.hpp"
#include "morgana/script/LuaSandbox.hpp"

#include <array>
#include <cctype>

namespace morgana::script {

namespace {

constexpr std::array<std::string_view, 8> kForbiddenTokens = {
    "io.", "os.", "package.", "debug.", "dofile", "loadfile", "loadstring", "collectgarbage"
};

std::optional<int> extractLineNumber(std::string_view msg) noexcept {
    for (size_t i = 0; i < msg.size(); ++i) {
        if (msg[i] == ':' && i + 1 < msg.size() && std::isdigit(static_cast<unsigned char>(msg[i + 1]))) {
            size_t j = i + 1;
            int val = 0;
            bool overflow = false;
            while (j < msg.size() && std::isdigit(static_cast<unsigned char>(msg[j]))) {
                const int d = msg[j] - '0';
                if (val > 200'000'000) overflow = true;
                else val = val * 10 + d;
                ++j;
            }
            if (!overflow && j < msg.size() && msg[j] == ':') {
                return val;
            }
        }
    }
    return std::nullopt;
}

} // namespace

ScriptValidationResult LuaScriptValidator::validate(std::string_view moduleId, std::string_view source) {
    for (std::string_view token : kForbiddenTokens) {
        if (source.find(token) != std::string_view::npos) {
            return ScriptValidationInvalid{
                std::string(moduleId),
                "Forbidden sandbox symbol '" + std::string(token) + "' found in script source",
                std::nullopt
            };
        }
    }

    LuaSandbox sandbox;
    std::string err;
    if (!sandbox.checkSyntaxOnly(source, moduleId, err)) {
        return ScriptValidationInvalid{
            std::string(moduleId),
            err.empty() ? "Syntax error" : err,
            extractLineNumber(err)
        };
    }

    const auto violations = LuaPatternLiteralCheck::check(source);
    if (!violations.empty()) {
        std::string msg;
        if (violations.size() == 1) {
            msg = violations.front().message;
        } else {
            for (size_t i = 0; i < violations.size(); ++i) {
                if (i > 0) msg += "; ";
                msg += "line " + std::to_string(violations[i].line) + ": " + violations[i].message;
            }
        }
        return ScriptValidationInvalid{
            std::string(moduleId),
            std::move(msg),
            violations.front().line
        };
    }

    return ScriptValidationValid{std::string(moduleId)};
}

} // namespace morgana::script
