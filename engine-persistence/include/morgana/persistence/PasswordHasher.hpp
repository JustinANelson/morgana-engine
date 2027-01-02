#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace morgana::persistence {

// Exact port of server-persistence/.../PasswordHasher.kt.
// Format: pbkdf2-sha256$<iterations>$<salt b64url>$<hash b64url>
// Also accepts legacy 64-hex unsalted SHA-256 digests and flags them for upgrade.
struct PasswordHasher {
    static constexpr int kIterations = 120'000;
    static constexpr int kSaltBytes = 16;
    static constexpr int kKeyBytes = 32;

    static std::string hash(std::string_view rawPassword);
    static std::string hashWithSalt(std::string_view rawPassword, const uint8_t* salt, size_t saltLen, int iterations = kIterations);
    static bool verify(std::string_view rawPassword, std::string_view stored);
    static bool needsUpgrade(std::string_view stored);
};

} // namespace morgana::persistence
