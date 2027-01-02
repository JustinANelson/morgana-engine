#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace morgana::server {

// Exact port of server-app/.../gui/ServerGuiInfo.kt (runtime bridge deferred to Slice 4B).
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

std::string formatUptime(int64_t seconds);
std::string formatPortsSummary(const ServerGuiInfo& info);

} // namespace morgana::server
