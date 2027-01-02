#pragma once

#include <cstddef>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <string_view>
#include <vector>

namespace morgana::protocol {

// Exact port of shared-protocol/.../JsonCbor.kt (RFC 8949 JSON <-> CBOR transcoder and codec).
// `transcode` writes indefinite-length maps and arrays matching the JVM server fast path;
// `encode` writes deterministic definite-length CBOR; `decode` reads both.
struct JsonCbor {
    static std::vector<uint8_t> transcode(std::string_view jsonText);
    static std::vector<uint8_t> encode(const nlohmann::json& element);
    static nlohmann::json decode(const uint8_t* bytes, size_t len);
    static nlohmann::json decode(const std::vector<uint8_t>& bytes);
};

} // namespace morgana::protocol
