#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::protocol {

// Portable pure-C++20 RFC 6234 SHA-256, RFC 2104 HMAC-SHA256, RFC 2898 PBKDF2-HMAC-SHA256,
// constant-time byte comparison, and Base64URL encoding/decoding.
struct CryptoSha256 {
    static std::array<uint8_t, 32> sha256(const uint8_t* data, size_t len);
    static std::array<uint8_t, 32> sha256(std::string_view text);
    static std::array<uint8_t, 32> sha256(const std::vector<uint8_t>& bytes);

    static std::string sha256Hex(const uint8_t* data, size_t len);
    static std::string sha256Hex(std::string_view text);
    static std::string sha256Hex(const std::vector<uint8_t>& bytes);

    static std::array<uint8_t, 32> hmacSha256(
        const uint8_t* key, size_t keyLen,
        const uint8_t* msg, size_t msgLen
    );

    static std::vector<uint8_t> pbkdf2HmacSha256(
        std::string_view password,
        const uint8_t* salt, size_t saltLen,
        int iterations,
        size_t dkLen
    );

    static bool constantTimeEquals(
        const uint8_t* a, size_t aLen,
        const uint8_t* b, size_t bLen
    ) noexcept;

    static std::string base64UrlEncode(const uint8_t* data, size_t len);
    static std::string base64UrlEncode(const std::vector<uint8_t>& bytes);
    static std::optional<std::vector<uint8_t>> base64UrlDecodeOrNull(std::string_view input);
};

} // namespace morgana::protocol
