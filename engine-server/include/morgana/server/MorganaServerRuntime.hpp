#pragma once

#include "morgana/persistence/MorganaRepositories.hpp"
#include "morgana/persistence/ServerConfig.hpp"
#include "morgana/server/AdminApi.hpp"
#include "morgana/server/AdminHttpServer.hpp"
#include "morgana/server/ConnectionGate.hpp"
#include "morgana/server/ContentWatcher.hpp"
#include "morgana/server/CoordinatorAdminBackend.hpp"
#include "morgana/server/DevTickets.hpp"
#include "morgana/server/MorganaTcpServer.hpp"
#include "morgana/server/MorganaWorldCoordinator.hpp"
#include "morgana/server/ServerTls.hpp"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace morgana::server {

// Exact port of server-app/.../MorganaServerRuntime.kt.
class MorganaServerRuntime {
public:
    static constexpr const char* kWatchEnv = "MORGANA_CONTENT_WATCH";
    static constexpr const char* kRecordReplayEnv = "MORGANA_RECORD_REPLAY";
    static constexpr const char* kGameEnv = "MORGANA_GAME";

    struct Options {
        std::filesystem::path dataDir;
        int port = MorganaTcpServer::kDefaultPort;
        bool watchContent = true;
        std::optional<std::filesystem::path> recordReplayTo = std::nullopt;
        persistence::TlsMode defaultTlsMode = persistence::TlsMode::OFF;
        std::optional<int> webSocketPort = std::nullopt;
        std::optional<std::filesystem::path> gameDir = std::nullopt;
        std::optional<std::filesystem::path> pluginsDir = std::nullopt;
        std::optional<std::filesystem::path> webClientDir = std::nullopt;
        bool devLogin = false;
        std::optional<int> adminPort = std::nullopt;
        bool startAdminServer = true;
        std::optional<std::filesystem::path> executableDir = std::nullopt;

        static Options withEnvDefaults(std::filesystem::path dataDir, int port = MorganaTcpServer::kDefaultPort);
    };

    ~MorganaServerRuntime();

    MorganaServerRuntime(const MorganaServerRuntime&) = delete;
    MorganaServerRuntime& operator=(const MorganaServerRuntime&) = delete;

    static std::optional<std::string> resolveAssetBaseUrl(
        const std::optional<persistence::AssetsConfig>& config,
        std::optional<int> webSocketPort,
        const std::shared_ptr<tls::ServerTls>& tls
    );

    static std::filesystem::path resolveDefaultGameDir(const std::filesystem::path& dataDir);

    static std::unique_ptr<MorganaServerRuntime> start(const Options& options);

    static admin::AdminApi::ResourceFn defaultAdminResourceLoader(
        const std::optional<std::filesystem::path>& executableDir = std::nullopt
    );

    void close();

    MorganaWorldCoordinator& coordinator() noexcept { return *coordinator_; }
    const MorganaWorldCoordinator& coordinator() const noexcept { return *coordinator_; }
    int port() const noexcept { return server_->boundPort(); }
    std::optional<int> adminPort() const noexcept;
    std::optional<int> webSocketPort() const noexcept { return server_->boundWebSocketPort(); }
    ConnectionGate* connectionGate() const noexcept { return server_->gate(); }
    std::optional<std::string> tlsFingerprint() const;
    persistence::TlsMode tlsMode() const noexcept;
    bool devLoginEnabled() const noexcept { return devLogin_; }

private:
    MorganaServerRuntime() = default;

    std::unique_ptr<persistence::MorganaDataStore> dataStore_;
    std::unique_ptr<DevTickets> devTickets_;
    std::unique_ptr<ConnectionGate> gate_;
    std::unique_ptr<MorganaWorldCoordinator> coordinator_;
    std::unique_ptr<admin::CoordinatorAdminBackend> adminBackend_;
    std::unique_ptr<admin::AdminApi> adminApi_;
    std::unique_ptr<admin::AdminHttpServer> adminServer_;
    std::unique_ptr<MorganaTcpServer> server_;
    std::unique_ptr<ContentWatcher> watcher_;
    std::optional<std::filesystem::path> replayFile_;
    bool devLogin_ = false;
    bool closed_ = false;
};

} // namespace morgana::server
