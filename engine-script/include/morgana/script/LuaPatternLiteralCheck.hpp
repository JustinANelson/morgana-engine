#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace morgana::script {

struct PatternLiteralViolation {
    int line = 0;
    std::string message;

    bool operator==(const PatternLiteralViolation&) const = default;
};

// Exact port of script-luak/.../LuaPatternLiteralCheck.kt.
// Finds Lua string patterns written as string literals that LuaPatternLimits
// would refuse at run time so validation catches them before play.
struct LuaPatternLiteralCheck {
    static std::vector<PatternLiteralViolation> check(std::string_view source);
};

} // namespace morgana::script
