#include "morgana/domain/content/ActionCombatModels.hpp"

#include <algorithm>
#include <cctype>

namespace morgana::domain::content {

namespace {

bool isAsciiSpace(unsigned char c) noexcept {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v';
}

std::string trimAndUpper(std::string_view sv) {
    size_t start = 0;
    while (start < sv.size() && isAsciiSpace(static_cast<unsigned char>(sv[start]))) ++start;
    size_t end = sv.size();
    while (end > start && isAsciiSpace(static_cast<unsigned char>(sv[end - 1]))) --end;
    std::string out;
    out.reserve(end - start);
    for (size_t i = start; i < end; ++i) {
        out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(sv[i]))));
    }
    return out;
}

template <size_t N>
bool containsLiteral(const std::array<const char*, N>& arr, std::string_view s) noexcept {
    for (const char* item : arr) {
        if (s == item) return true;
    }
    return false;
}

} // namespace

bool ActionSkillDefinition::isFree() const noexcept {
    if (cooldownTicks > 0) return false;
    for (const auto& [k, v] : costs) {
        (void)k;
        if (v > 0) return false;
    }
    return true;
}

std::optional<std::string> InputTokens::canonical(std::string_view text) {
    const std::string normalized = trimAndUpper(text);
    std::vector<std::string> parts;
    size_t pos = 0;
    while (true) {
        const size_t plus = normalized.find('+', pos);
        const std::string_view seg = (plus == std::string::npos)
            ? std::string_view(normalized).substr(pos)
            : std::string_view(normalized).substr(pos, plus - pos);
        std::string trimmed = trimAndUpper(seg);
        if (trimmed.empty()) return std::nullopt;
        parts.push_back(std::move(trimmed));
        if (plus == std::string::npos) break;
        pos = plus + 1;
    }
    if (parts.empty()) return std::nullopt;

    std::set<std::string> uniqueParts(parts.begin(), parts.end());
    if (uniqueParts.size() != parts.size()) return std::nullopt;

    std::vector<std::string_view> keys;
    std::vector<std::string_view> directions;
    for (const std::string& p : parts) {
        const bool isKey = containsLiteral(kKeys, p);
        const bool isDir = containsLiteral(kDirections, p);
        const bool isMod = containsLiteral(kModifiers, p);
        if (!isKey && !isDir && !isMod) return std::nullopt;
        if (isKey) keys.push_back(p);
        if (isDir) directions.push_back(p);
    }
    if (keys.size() != 1 || directions.size() > 1) return std::nullopt;

    std::string out;
    auto appendPart = [&](std::string_view p) {
        if (!out.empty()) out.push_back('+');
        out.append(p);
    };
    for (const char* mod : kModifiers) {
        if (uniqueParts.contains(mod)) appendPart(mod);
    }
    for (std::string_view d : directions) appendPart(d);
    appendPart(keys.front());
    return out;
}

bool InputTokens::isValid(std::string_view text) {
    const auto c = canonical(text);
    return c.has_value() && *c == text;
}

} // namespace morgana::domain::content
