#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace morgana::server {

namespace admin {
class AdminBackend;
}
class MorganaServerRuntime;

// Exact port of server-app/.../gui/ServerGuiInfo.kt.
struct ServerGuiInfo {
    std::string gameName;
    int tcpPort = 7001;
    std::optional<int> webSocketPort = std::nullopt;
    std::optional<int> adminPort = std::nullopt;
    std::string tlsMode = "off";
    std::string gameDir;
    std::string dataDir;
    bool devLogin = false;
};

class ServerLifecycle {
public:
    virtual ~ServerLifecycle() = default;
    virtual bool isRunning() const = 0;
    virtual ServerGuiInfo currentInfo() const = 0;
    virtual admin::AdminBackend* currentBackend() const = 0;
    virtual bool saveWorld() = 0;
    virtual ServerGuiInfo startServer() = 0;
    virtual void stopServer() = 0;
    virtual void exitApplication() = 0;
};

ServerGuiInfo serverGuiInfoFromRuntime(
    const MorganaServerRuntime& runtime,
    std::optional<int> adminPortOverride = std::nullopt
);

std::string formatUptime(int64_t seconds);
std::string formatPortsSummary(const ServerGuiInfo& info);

} // namespace morgana::server
