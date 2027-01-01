#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace morgana::domain {

// Exact port of StateHasher.fnv1a64 (core-domain/.../replay/ReplayEngine.kt).
inline uint64_t fnv1a64Raw(std::string_view text) noexcept {
    constexpr uint64_t kOffsetBasis = 0xcbf29ce484222325ULL;
    constexpr uint64_t kPrime = 0x100000001b3ULL;
    uint64_t h = kOffsetBasis;
    for (unsigned char b : text) {
        h ^= static_cast<uint64_t>(b);
        h *= kPrime;
    }
    return h;
}

inline std::string fnv1a64Hex(std::string_view text) {
    static constexpr char kHex[] = "0123456789abcdef";
    const uint64_t value = fnv1a64Raw(text);
    std::string out(16, '0');
    for (int i = 15; i >= 0; --i) {
        out[static_cast<size_t>(i)] = kHex[(value >> ((15 - i) * 4)) & 0x0fULL];
    }
    return out;
}

} // namespace morgana::domain
