#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace morgana::protocol {

// Exact port of shared-protocol/.../CharacterNames.kt.
struct CharacterNames {
    static constexpr int kMin = 2;
    static constexpr int kMax = 20;
    static constexpr int kDefaultMaxCharacters = 3;

    static std::optional<std::string> problem(std::string_view raw);
    static std::string clean(std::string_view raw);
};

} // namespace morgana::protocol
