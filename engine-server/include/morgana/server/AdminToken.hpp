#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace morgana::server::admin {

// Exact port of server-app/.../admin/AdminToken.kt.
struct AdminToken {
    static constexpr const char* kEnv = "MORGANA_ADMIN_TOKEN";
    static constexpr const char* kFileName = "admin-token.txt";
    static constexpr size_t kMinLength = 16;

    static std::filesystem::path fileIn(const std::filesystem::path& dataDir);

    // Loads token from envOverride (or MORGANA_ADMIN_TOKEN if unset/nullopt), else <dataDir>/admin-token.txt,
    // creating a 256-bit CSPRNG hex token on first run (owner-only chmod 0600 on POSIX).
    static std::string loadOrCreate(
        const std::filesystem::path& dataDir,
        const std::optional<std::string>& envOverride = std::nullopt,
        bool readProcessEnv = true
    );

    static std::string generate();
};

} // namespace morgana::server::admin
