#include "morgana/persistence/PasswordHasher.hpp"
#include "morgana/protocol/CryptoSha256.hpp"

#include <array>
#include <charconv>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#else
#include <fstream>
#endif

namespace morgana::persistence {

namespace {

using protocol::CryptoSha256;

bool isLegacySha256Hex(std::string_view s) noexcept {
    if (s.size() != 64) return false;
    for (char c : s) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

std::vector<uint8_t> hexToBytes(std::string_view hex) {
    auto val = [](char c) -> uint8_t {
        if (c >= '0' && c <= '9') return static_cast<uint8_t>(c - '0');
        return static_cast<uint8_t>(c - 'a' + 10);
    };
    std::vector<uint8_t> out;
    out.reserve(hex.size() / 2);
    for (size_t i = 0; i + 1 < hex.size(); i += 2) {
        out.push_back(static_cast<uint8_t>((val(hex[i]) << 4) | val(hex[i + 1])));
    }
    return out;
}

void randomBytes(uint8_t* out, size_t len) {
#ifdef _WIN32
    if (BCryptGenRandom(nullptr, out, static_cast<ULONG>(len), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        throw std::runtime_error("BCryptGenRandom failed");
    }
#else
    std::ifstream urandom("/dev/urandom", std::ios::binary);
    if (!urandom.read(reinterpret_cast<char*>(out), static_cast<std::streamsize>(len))) {
        throw std::runtime_error("Failed to read random bytes from /dev/urandom");
    }
#endif
}

std::vector<std::string_view> splitDollar(std::string_view s) {
    std::vector<std::string_view> parts;
    size_t start = 0;
    while (true) {
        size_t pos = s.find('$', start);
        if (pos == std::string_view::npos) {
            parts.push_back(s.substr(start));
            break;
        }
        parts.push_back(s.substr(start, pos - start));
        start = pos + 1;
    }
    return parts;
}

std::optional<int> parsePosInt(std::string_view s) noexcept {
    if (s.empty()) return std::nullopt;
    int v = 0;
    const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec != std::errc{} || ptr != s.data() + s.size() || v <= 0) return std::nullopt;
    return v;
}

} // namespace

std::string PasswordHasher::hashWithSalt(std::string_view rawPassword, const uint8_t* salt, size_t saltLen, int iterations) {
    const auto key = CryptoSha256::pbkdf2HmacSha256(rawPassword, salt, saltLen, iterations, kKeyBytes);
    return "pbkdf2-sha256$" + std::to_string(iterations) + "$" +
           CryptoSha256::base64UrlEncode(salt, saltLen) + "$" +
           CryptoSha256::base64UrlEncode(key);
}

std::string PasswordHasher::hash(std::string_view rawPassword) {
    std::array<uint8_t, kSaltBytes> salt{};
    randomBytes(salt.data(), salt.size());
    return hashWithSalt(rawPassword, salt.data(), salt.size(), kIterations);
}

bool PasswordHasher::verify(std::string_view rawPassword, std::string_view stored) {
    if (isLegacySha256Hex(stored)) {
        const auto digest = CryptoSha256::sha256(rawPassword);
        const auto expected = hexToBytes(stored);
        return CryptoSha256::constantTimeEquals(digest.data(), digest.size(), expected.data(), expected.size());
    }
    const auto parts = splitDollar(stored);
    if (parts.size() != 4 || parts[0] != "pbkdf2-sha256") return false;
    const auto iterations = parsePosInt(parts[1]);
    if (!iterations.has_value()) return false;
    const auto salt = CryptoSha256::base64UrlDecodeOrNull(parts[2]);
    const auto expected = CryptoSha256::base64UrlDecodeOrNull(parts[3]);
    if (!salt.has_value() || !expected.has_value()) return false;
    const auto derived = CryptoSha256::pbkdf2HmacSha256(rawPassword, salt->data(), salt->size(), *iterations, expected->size());
    return CryptoSha256::constantTimeEquals(derived.data(), derived.size(), expected->data(), expected->size());
}

bool PasswordHasher::needsUpgrade(std::string_view stored) {
    if (isLegacySha256Hex(stored)) return true;
    const auto parts = splitDollar(stored);
    if (parts.size() != 4 || parts[0] != "pbkdf2-sha256") return true;
    const auto iterations = parsePosInt(parts[1]);
    return !iterations.has_value() || *iterations < kIterations;
}

} // namespace morgana::persistence
