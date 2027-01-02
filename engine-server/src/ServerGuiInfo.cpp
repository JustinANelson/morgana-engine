#include "morgana/server/ServerGuiInfo.hpp"
#include "morgana/server/MorganaServerRuntime.hpp"

#include <algorithm>

namespace morgana::server {

ServerGuiInfo serverGuiInfoFromRuntime(
    const MorganaServerRuntime& runtime,
    std::optional<int> adminPortOverride
) {
    ServerGuiInfo info;
    info.gameName = runtime.coordinator().simulation().game.definition().name;
    info.tcpPort = runtime.port();
    info.webSocketPort = runtime.webSocketPort();
    info.adminPort = adminPortOverride.has_value() ? adminPortOverride : runtime.adminPort();
    info.tlsMode = std::string(persistence::tlsModeKey(runtime.tlsMode()));
    info.gameDir = runtime.coordinator().dataStore().gameDir().string();
    info.dataDir = runtime.coordinator().dataStore().rootDir().string();
    info.devLogin = runtime.devLoginEnabled();
    return info;
}

std::string formatUptime(int64_t seconds) {
    const int64_t safe = std::max<int64_t>(0, seconds);
    const int64_t days = safe / 86400;
    const int64_t hours = (safe % 86400) / 3600;
    const int64_t mins = (safe % 3600) / 60;
    const int64_t secs = safe % 60;
    std::string out;
    if (days > 0) out += std::to_string(days) + "d ";
    if (days > 0 || hours > 0) out += std::to_string(hours) + "h ";
    if (days > 0 || hours > 0 || mins > 0) out += std::to_string(mins) + "m ";
    out += std::to_string(secs) + "s";
    return out;
}

std::string formatPortsSummary(const ServerGuiInfo& info) {
    std::string out = "TCP " + std::to_string(info.tcpPort);
    if (info.webSocketPort.has_value()) out += " | WS " + std::to_string(*info.webSocketPort);
    if (info.adminPort.has_value()) out += " | Admin " + std::to_string(*info.adminPort);
    return out;
}

} // namespace morgana::server
