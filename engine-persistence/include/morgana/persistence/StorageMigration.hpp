#pragma once

#include "morgana/persistence/ServerConfig.hpp"

#include <filesystem>
#include <map>
#include <stdexcept>
#include <string>

namespace morgana::persistence {

class StorageMigrationException : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

struct StorageMigrationReport {
    PlayerDataBackend from = PlayerDataBackend::JSON;
    PlayerDataBackend to = PlayerDataBackend::SQLITE;
    std::map<std::string, int> counts;
};

// Exact port of server-persistence/.../StorageMigration.kt.
struct StorageMigration {
    static StorageMigrationReport migrate(const std::filesystem::path& dataDir, PlayerDataBackend target);
};

} // namespace morgana::persistence
