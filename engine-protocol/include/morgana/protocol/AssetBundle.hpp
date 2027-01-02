#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::protocol::realms {

// Exact port of shared-protocol/.../realms/AssetBundle.kt (MAB1 binary batch format).
struct AssetBundle {
    static constexpr std::string_view kBatchPath = "_batch";
    static constexpr int32_t kNotIncluded = -1;
    static constexpr size_t kMaxFiles = 128;
    static constexpr size_t kMaxBytes = 4 * 1024 * 1024;

    static std::vector<uint8_t> encode(const std::vector<std::optional<std::vector<uint8_t>>>& files);
    static std::vector<std::optional<std::vector<uint8_t>>> decode(const uint8_t* bytes, size_t len, size_t expected);
    static std::vector<std::optional<std::vector<uint8_t>>> decode(const std::vector<uint8_t>& bytes, size_t expected);
    static std::string encodeQueryValue(std::string_view text);
};

} // namespace morgana::protocol::realms
