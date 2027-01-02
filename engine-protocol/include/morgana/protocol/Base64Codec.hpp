#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::protocol {

// Exact port of shared-protocol/.../Base64Codec.kt.
struct Base64Codec {
    static std::string encode(const uint8_t* bytes, size_t len);
    static std::string encode(const std::vector<uint8_t>& bytes);
    static std::optional<std::vector<uint8_t>> decodeOrNull(std::string_view input);
};

} // namespace morgana::protocol
