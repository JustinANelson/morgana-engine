#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/chat/RolePlayChat.hpp"
#include "morgana/domain/sim/OptionalModules.hpp"
#include "morgana/domain/sim/SimAuxModels.hpp"

#include <filesystem>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace morgana::persistence {

// Exact port of server-persistence/.../ServerConfig.kt.
enum class PlayerDataBackend { JSON, SQLITE };
std::string_view playerDataBackendKey(PlayerDataBackend b) noexcept;
std::optional<PlayerDataBackend> playerDataBackendFromKey(std::string_view key) noexcept;

enum class TlsMode { OFF, OPTIONAL, REQUIRED, REMOTE };
std::string_view tlsModeKey(TlsMode m) noexcept;
std::optional<TlsMode> tlsModeFromKey(std::string_view key) noexcept;

struct TlsConfig {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.persistence.TlsConfig"; }
    std::string mode = "off";
    std::string keystore;
    std::string passwordEnv;
    bool operator==(const TlsConfig&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("mode", &TlsConfig::mode),
            domain::schema::field("keystore", &TlsConfig::keystore),
            domain::schema::field("passwordEnv", &TlsConfig::passwordEnv)
        );
    }
};

struct LimitsConfig {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.persistence.LimitsConfig"; }
    bool enabled = true;
    double scale = 1.0;
    bool operator==(const LimitsConfig&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("enabled", &LimitsConfig::enabled),
            domain::schema::field("scale", &LimitsConfig::scale)
        );
    }
};

struct ConnectionsConfig {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.persistence.ConnectionsConfig"; }
    bool enabled = true;
    int maxPerIp = 8;
    int maxTotal = 1000;
    int burst = 10;
    int newPerMinute = 30;
    int strikesToBan = 5;
    int banMinutes = 10;
    int maxBanMinutes = 1440;
    int preLoginSeconds = 30;
    std::vector<std::string> allow;
    bool operator==(const ConnectionsConfig&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("enabled", &ConnectionsConfig::enabled),
            domain::schema::field("maxPerIp", &ConnectionsConfig::maxPerIp),
            domain::schema::field("maxTotal", &ConnectionsConfig::maxTotal),
            domain::schema::field("burst", &ConnectionsConfig::burst),
            domain::schema::field("newPerMinute", &ConnectionsConfig::newPerMinute),
            domain::schema::field("strikesToBan", &ConnectionsConfig::strikesToBan),
            domain::schema::field("banMinutes", &ConnectionsConfig::banMinutes),
            domain::schema::field("maxBanMinutes", &ConnectionsConfig::maxBanMinutes),
            domain::schema::field("preLoginSeconds", &ConnectionsConfig::preLoginSeconds),
            domain::schema::field("allow", &ConnectionsConfig::allow)
        );
    }
};

struct StorageConfig {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.persistence.StorageConfig"; }
    std::string playerData = "json";
    bool operator==(const StorageConfig&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(domain::schema::field("playerData", &StorageConfig::playerData));
    }
};

struct SessionConfig {
    static constexpr int kDefaultMaxCharacters = 3;
    static constexpr int kDefaultGraceMinutes = 30;
    static constexpr int kDefaultIdleSeconds = 75;
    static constexpr int kDefaultCombatLogSeconds = 15;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.persistence.SessionConfig"; }
    bool resume = true;
    int graceMinutes = kDefaultGraceMinutes;
    int idleSeconds = kDefaultIdleSeconds;
    int combatLogSeconds = kDefaultCombatLogSeconds;
    int maxCharacters = kDefaultMaxCharacters;
    bool operator==(const SessionConfig&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("resume", &SessionConfig::resume),
            domain::schema::field("graceMinutes", &SessionConfig::graceMinutes),
            domain::schema::field("idleSeconds", &SessionConfig::idleSeconds),
            domain::schema::field("combatLogSeconds", &SessionConfig::combatLogSeconds),
            domain::schema::field("maxCharacters", &SessionConfig::maxCharacters)
        );
    }
};

struct AssetsConfig {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.persistence.AssetsConfig"; }
    std::string baseUrl;
    bool operator==(const AssetsConfig&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(domain::schema::field("baseUrl", &AssetsConfig::baseUrl));
    }
};

struct RolePlayConfig {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.persistence.RolePlayConfig"; }
    int sayRadius = 0;
    int quietRadius = domain::chat::RolePlayChatSettings::kDefaultQuietRadius;
    bool shoutReachesNeighbors = true;
    domain::chat::RolePlayChatSettings toSettings() const noexcept {
        return domain::chat::RolePlayChatSettings{sayRadius, quietRadius, shoutReachesNeighbors};
    }
    bool operator==(const RolePlayConfig&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("sayRadius", &RolePlayConfig::sayRadius),
            domain::schema::field("quietRadius", &RolePlayConfig::quietRadius),
            domain::schema::field("shoutReachesNeighbors", &RolePlayConfig::shoutReachesNeighbors)
        );
    }
};

struct AreaOfInterestConfig {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.persistence.AreaOfInterestConfig"; }
    bool enabled = false;
    int cellTiles = 30;
    int radiusCells = 1;
    int maxVisiblePlayers = 0;
    bool operator==(const AreaOfInterestConfig&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("enabled", &AreaOfInterestConfig::enabled),
            domain::schema::field("cellTiles", &AreaOfInterestConfig::cellTiles),
            domain::schema::field("radiusCells", &AreaOfInterestConfig::radiusCells),
            domain::schema::field("maxVisiblePlayers", &AreaOfInterestConfig::maxVisiblePlayers)
        );
    }
};

struct InstancesConfig {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.persistence.InstancesConfig"; }
    int emptySeconds = 60;
    int max = domain::sim::InstanceSettings::kDefaultMaxInstances;
    domain::sim::InstanceSettings toSettings(int ticksPerSecond = 20) const noexcept {
        return domain::sim::InstanceSettings{static_cast<int64_t>(emptySeconds) * ticksPerSecond, max};
    }
    bool operator==(const InstancesConfig&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("emptySeconds", &InstancesConfig::emptySeconds),
            domain::schema::field("max", &InstancesConfig::max)
        );
    }
};

struct WikiConfig {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.persistence.WikiConfig"; }
    bool enabled = true;
    bool operator==(const WikiConfig&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(domain::schema::field("enabled", &WikiConfig::enabled));
    }
};

struct AdminConfig {
    static constexpr int kDefaultPort = 7003;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.persistence.AdminConfig"; }
    bool enabled = false;
    int port = kDefaultPort;
    std::string bindAddress = "127.0.0.1";
    bool allowRemote = false;

    static bool isLoopback(std::string_view address);
    bool operator==(const AdminConfig&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("enabled", &AdminConfig::enabled),
            domain::schema::field("port", &AdminConfig::port),
            domain::schema::field("bindAddress", &AdminConfig::bindAddress),
            domain::schema::field("allowRemote", &AdminConfig::allowRemote)
        );
    }
};

class ServerConfigException : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

struct ServerConfig {
    static constexpr int kSchemaVersion = 1;
    static constexpr const char* kFileName = "server.json";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.persistence.ServerConfig"; }

    int schemaVersion = kSchemaVersion;
    std::map<std::string, bool> modules;
    StorageConfig storage;
    std::optional<TlsConfig> tls = std::nullopt;
    std::optional<LimitsConfig> limits = std::nullopt;
    std::optional<ConnectionsConfig> connections = std::nullopt;
    std::optional<SessionConfig> session = std::nullopt;
    std::optional<AssetsConfig> assets = std::nullopt;
    std::optional<RolePlayConfig> roleplay = std::nullopt;
    std::optional<InstancesConfig> instances = std::nullopt;
    std::optional<AdminConfig> admin = std::nullopt;
    std::optional<WikiConfig> wiki = std::nullopt;
    std::optional<AreaOfInterestConfig> areaOfInterest = std::nullopt;

    PlayerDataBackend playerDataBackend() const noexcept;
    ServerConfig withPlayerData(PlayerDataBackend backend) const;
    domain::sim::ModuleFlags moduleFlags() const;
    ServerConfig withModules(
        const std::vector<domain::sim::OptionalModule>& enable,
        const std::vector<domain::sim::OptionalModule>& disable
    ) const;

    bool operator==(const ServerConfig&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("schemaVersion", &ServerConfig::schemaVersion),
            domain::schema::field("modules", &ServerConfig::modules),
            domain::schema::field("storage", &ServerConfig::storage),
            domain::schema::field("tls", &ServerConfig::tls),
            domain::schema::field("limits", &ServerConfig::limits),
            domain::schema::field("connections", &ServerConfig::connections),
            domain::schema::field("session", &ServerConfig::session),
            domain::schema::field("assets", &ServerConfig::assets),
            domain::schema::field("roleplay", &ServerConfig::roleplay),
            domain::schema::field("instances", &ServerConfig::instances),
            domain::schema::field("admin", &ServerConfig::admin),
            domain::schema::field("wiki", &ServerConfig::wiki),
            domain::schema::field("areaOfInterest", &ServerConfig::areaOfInterest)
        );
    }

    static std::filesystem::path fileIn(const std::filesystem::path& dataDir);
    static ServerConfig load(const std::filesystem::path& dataDir);
    static void save(const std::filesystem::path& dataDir, const ServerConfig& config);
};

} // namespace morgana::persistence
