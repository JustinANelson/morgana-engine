#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace morgana::script {

// Exact port of script-luak/.../LuaPatternLimits.kt.
struct LuaPatternLimits {
    static constexpr std::array<std::string_view, 4> kPatternFuncs = {
        "find", "match", "gmatch", "gsub"
    };

    static constexpr size_t kMaxSubjectLength = 4096;
    static constexpr size_t kMaxPatternLength = 256;
    static constexpr size_t kMaxPatternQuantifiers = 3;

    static size_t countQuantifiers(std::string_view pattern) noexcept {
        size_t count = 0;
        for (char c : pattern) {
            if (c == '*' || c == '+' || c == '-') ++count;
        }
        return count;
    }

    static std::optional<std::string> patternViolation(std::string_view funcName, std::string_view pattern) {
        if (pattern.size() > kMaxPatternLength) {
            return "string." + std::string(funcName) + " pattern exceeded max length of " +
                   std::to_string(kMaxPatternLength) + " (was " + std::to_string(pattern.size()) + ")";
        }
        const size_t quantifiers = countQuantifiers(pattern);
        if (quantifiers > kMaxPatternQuantifiers) {
            return "string." + std::string(funcName) + " pattern exceeded max quantifiers of " +
                   std::to_string(kMaxPatternQuantifiers) + " (had " + std::to_string(quantifiers) + ")";
        }
        return std::nullopt;
    }

    static std::optional<std::string> subjectViolation(std::string_view funcName, std::string_view subject) {
        if (subject.size() > kMaxSubjectLength) {
            return "string." + std::string(funcName) + " subject exceeded max length of " +
                   std::to_string(kMaxSubjectLength) + " (was " + std::to_string(subject.size()) + ")";
        }
        return std::nullopt;
    }
};

} // namespace morgana::script
