#include "morgana/protocol/CharacterNames.hpp"

#include <cctype>

namespace morgana::protocol {

namespace {

std::string_view trimAscii(std::string_view s) noexcept {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return s;
}

bool isAllowedChar(unsigned char c) noexcept {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
           c == ' ' || c == '\'' || c == '_' || c == '-';
}

bool isAlnumChar(unsigned char c) noexcept {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}

} // namespace

std::string CharacterNames::clean(std::string_view raw) {
    return std::string(trimAscii(raw));
}

std::optional<std::string> CharacterNames::problem(std::string_view raw) {
    const std::string_view name = trimAscii(raw);
    if (static_cast<int>(name.size()) < kMin || static_cast<int>(name.size()) > kMax) {
        return "A name must be " + std::to_string(kMin) + " to " + std::to_string(kMax) + " characters.";
    }
    bool hasAlnum = false;
    for (char ch : name) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (!isAllowedChar(c)) {
            return "A name can use letters, numbers, spaces, apostrophes, hyphens and underscores.";
        }
        if (isAlnumChar(c)) hasAlnum = true;
    }
    if (name.find("  ") != std::string_view::npos) {
        return "A name cannot have two spaces in a row.";
    }
    if (!hasAlnum) {
        return "A name needs at least one letter or number.";
    }
    return std::nullopt;
}

} // namespace morgana::protocol
