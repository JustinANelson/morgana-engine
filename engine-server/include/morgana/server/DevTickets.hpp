#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace morgana::server {

// Exact port of server-app/.../DevTickets.kt.
class DevTickets {
public:
    static constexpr const char* kDir = "dev-tickets";
    static constexpr const char* kPrefix = "dev_";
    static constexpr int64_t kDefaultTtlSeconds = 600;
    static constexpr int64_t kMaxTtlSeconds = 86'400;
    static constexpr const char* kEnv = "MORGANA_DEV_LOGIN";

    explicit DevTickets(
        std::filesystem::path dataDir,
        std::function<int64_t()> clock = {},
        std::function<void(uint8_t*, size_t)> randomBytes = {}
    );

    std::string mint(std::string_view username, int64_t ttlSeconds = kDefaultTtlSeconds);
    std::optional<std::string> redeem(std::string_view ticket);
    void purgeExpired();

    static bool enabledByEnvironment();

private:
    std::filesystem::path dataDir_;
    std::function<int64_t()> clock_;
    std::function<void(uint8_t*, size_t)> randomBytes_;
};

} // namespace morgana::server
