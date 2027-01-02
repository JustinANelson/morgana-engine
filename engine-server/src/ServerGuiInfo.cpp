#include "morgana/server/ServerGuiInfo.hpp"

#include <algorithm>

namespace morgana::server {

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
