#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>

namespace morgana::server {

// Exact port of server-app/.../OwnerPolicy.kt.
class OwnerPolicy {
public:
    static constexpr const char* kOwnersFile = "owners.txt";

    explicit OwnerPolicy(
        std::filesystem::path dataDir,
        std::function<std::optional<std::string>()> environment = {}
    );

    std::set<std::string> configuredOwners() const;
    bool isConfiguredOwner(std::string_view username) const;
    bool grantsOwnerOnRegistration(std::string_view username, bool firstAccount, bool loopbackConnection) const;

    static bool grant(const std::filesystem::path& dataDir, std::string_view username);

private:
    std::filesystem::path dataDir_;
    std::function<std::optional<std::string>()> env_;
};

} // namespace morgana::server
