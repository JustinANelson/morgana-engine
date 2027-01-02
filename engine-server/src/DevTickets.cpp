#include "morgana/server/DevTickets.hpp"
#include "morgana/persistence/DocumentStore.hpp"
#include "morgana/protocol/CryptoSha256.hpp"

#include <array>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <nlohmann/json.hpp>
#include <stdexcept>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>
#else
#include <fstream>
#endif

namespace morgana::server {

namespace {

int64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()
    ).count();
}

void sysRandomBytes(uint8_t* out, size_t len) {
#ifdef _WIN32
    if (BCryptGenRandom(nullptr, out, static_cast<ULONG>(len), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        throw std::runtime_error("BCryptGenRandom failed");
    }
#else
    std::ifstream urandom("/dev/urandom", std::ios::binary);
    if (!urandom.read(reinterpret_cast<char*>(out), static_cast<std::streamsize>(len))) {
        throw std::runtime_error("Failed to read /dev/urandom");
    }
#endif
}

std::string trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return std::string(s);
}

} // namespace

DevTickets::DevTickets(
    std::filesystem::path dataDir,
    std::function<int64_t()> clock,
    std::function<void(uint8_t*, size_t)> randomBytes
) : dataDir_(std::move(dataDir)),
    clock_(clock ? std::move(clock) : std::function<int64_t()>(nowMs)),
    randomBytes_(randomBytes ? std::move(randomBytes) : std::function<void(uint8_t*, size_t)>(sysRandomBytes)) {}

std::string DevTickets::mint(std::string_view username, int64_t ttlSeconds) {
    const std::string name = trim(username);
    if (name.size() < 2 || name.size() > 20) {
        throw std::invalid_argument("Username must be 2-20 characters");
    }
    if (ttlSeconds < 1 || ttlSeconds > kMaxTtlSeconds) {
        throw std::invalid_argument("ttl must be 1 to 86400 seconds");
    }
    const auto dir = dataDir_ / kDir;
    std::filesystem::create_directories(dir);
    purgeExpired();

    std::array<uint8_t, 24> bytes{};
    randomBytes_(bytes.data(), bytes.size());
    const std::string ticket = std::string(kPrefix) + protocol::CryptoSha256::base64UrlEncode(bytes.data(), bytes.size());
    const std::string fileHash = protocol::CryptoSha256::sha256Hex(ticket);
    nlohmann::json body = {
        {"username", name},
        {"expiresAtMs", clock_() + ttlSeconds * 1000LL}
    };
    persistence::detail::atomicWriteText(dir / (fileHash + ".json"), body.dump());
    return ticket;
}

std::optional<std::string> DevTickets::redeem(std::string_view ticket) {
    if (ticket.rfind(kPrefix, 0) != 0 || ticket.size() > 80) return std::nullopt;
    const auto file = (dataDir_ / kDir) / (protocol::CryptoSha256::sha256Hex(ticket) + ".json");
    if (!std::filesystem::is_regular_file(file)) return std::nullopt;
    std::string text;
    try {
        text = persistence::detail::readAllText(file);
    } catch (...) {
        return std::nullopt;
    }
    std::error_code ec;
    const bool claimed = std::filesystem::remove(file, ec);
    if (ec || !claimed) return std::nullopt;
    try {
        const auto j = nlohmann::json::parse(text);
        if (!j.contains("expiresAtMs") || !j["expiresAtMs"].is_number_integer()) return std::nullopt;
        if (j["expiresAtMs"].get<int64_t>() < clock_()) return std::nullopt;
        if (!j.contains("username") || !j["username"].is_string()) return std::nullopt;
        return j["username"].get<std::string>();
    } catch (...) {
        return std::nullopt;
    }
}

void DevTickets::purgeExpired() {
    const auto dir = dataDir_ / kDir;
    if (!std::filesystem::is_directory(dir)) return;
    const int64_t now = clock_();
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
        bool expired = true;
        try {
            const auto j = nlohmann::json::parse(persistence::detail::readAllText(entry.path()));
            if (j.contains("expiresAtMs") && j["expiresAtMs"].is_number_integer()) {
                expired = j["expiresAtMs"].get<int64_t>() < now;
            }
        } catch (...) {
            expired = true;
        }
        if (expired) {
            std::error_code ec;
            std::filesystem::remove(entry.path(), ec);
        }
    }
}

bool DevTickets::enabledByEnvironment() {
    const char* raw = std::getenv(kEnv);
    if (!raw) return false;
    std::string s = trim(raw);
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s == "1" || s == "true" || s == "on";
}

} // namespace morgana::server
