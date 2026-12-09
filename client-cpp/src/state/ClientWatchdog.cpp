#include "state/ClientWatchdog.hpp"

#include <utility>

namespace morgana::state {

namespace {
std::string joinSystems(const std::vector<std::string>& systems) {
    std::string out;
    for (std::size_t i = 0; i < systems.size(); ++i) {
        if (i > 0) out += ", ";
        out += systems[i];
    }
    return out;
}
} // namespace

void ClientWatchdog::reset() {
    awaitingPongSinceMs = 0;
    pingTimeoutAlerted = false;
    hasServerTick = false;
    lastServerTick = 0;
    stalledPongCount = 0;
    stallAlerted = false;
    lastServerHealthy = true;
    lastDegradedKey.clear();
    pendingActionActive = false;
    pendingActionLabel.clear();
    pendingActionDeadlineMs = 0;
}

void ClientWatchdog::onPingSent(std::uint64_t nowMs) {
    if (awaitingPongSinceMs == 0) {
        awaitingPongSinceMs = (nowMs == 0) ? 1 : nowMs;
    }
}

std::vector<WatchdogAlert> ClientWatchdog::onPongReceived(
    std::uint64_t /*nowMs*/,
    long long serverTick,
    bool healthy,
    const std::vector<std::string>& degradedSystems
) {
    std::vector<WatchdogAlert> alerts;

    awaitingPongSinceMs = 0;
    if (pingTimeoutAlerted) {
        pingTimeoutAlerted = false;
        alerts.push_back(WatchdogAlert{
            "Connection Restored",
            "Server heartbeat resumed.",
            "GOOD"
        });
    }

    if (hasServerTick && serverTick == lastServerTick) {
        ++stalledPongCount;
        if (stalledPongCount >= STALL_CONSECUTIVE_PONGS && !stallAlerted) {
            stallAlerted = true;
            alerts.push_back(WatchdogAlert{
                "Server Stalled",
                "Server simulation tick is not advancing.",
                "WARNING"
            });
        }
    } else {
        if (hasServerTick && serverTick > lastServerTick && stallAlerted) {
            alerts.push_back(WatchdogAlert{
                "Server Resumed",
                "Server simulation tick is advancing again.",
                "GOOD"
            });
        }
        stalledPongCount = 0;
        stallAlerted = false;
    }
    hasServerTick = true;
    lastServerTick = serverTick;

    const std::string degradedKey = joinSystems(degradedSystems);
    if (!healthy) {
        if (lastServerHealthy || lastDegradedKey != degradedKey) {
            const std::string detail = degradedKey.empty()
                ? "Server reported a degraded system. Some interactions may fail."
                : "Server systems degraded (" + degradedKey + "). Some interactions may fail.";
            alerts.push_back(WatchdogAlert{
                "Server Degraded",
                detail,
                "WARNING"
            });
        }
        lastServerHealthy = false;
        lastDegradedKey = degradedKey;
    } else {
        if (!lastServerHealthy) {
            alerts.push_back(WatchdogAlert{
                "Server Recovered",
                "Server systems are healthy again.",
                "GOOD"
            });
        }
        lastServerHealthy = true;
        lastDegradedKey.clear();
    }

    return alerts;
}

void ClientWatchdog::expectResponse(
    std::uint64_t nowMs,
    std::string actionLabel,
    std::uint64_t timeoutMs
) {
    pendingActionActive = true;
    pendingActionLabel = std::move(actionLabel);
    pendingActionDeadlineMs = nowMs + timeoutMs;
}

void ClientWatchdog::onResponseReceived() {
    pendingActionActive = false;
    pendingActionLabel.clear();
    pendingActionDeadlineMs = 0;
}

std::vector<WatchdogAlert> ClientWatchdog::tick(std::uint64_t nowMs) {
    std::vector<WatchdogAlert> alerts;

    if (pendingActionActive && nowMs >= pendingActionDeadlineMs) {
        const std::string label = pendingActionLabel.empty() ? "interaction" : pendingActionLabel;
        pendingActionActive = false;
        pendingActionLabel.clear();
        pendingActionDeadlineMs = 0;
        alerts.push_back(WatchdogAlert{
            "Interaction Error",
            "No response from server for " + label + ". A server system may have failed.",
            "WARNING"
        });
    }

    if (awaitingPongSinceMs != 0 && nowMs >= awaitingPongSinceMs &&
        (nowMs - awaitingPongSinceMs) >= PING_TIMEOUT_MS && !pingTimeoutAlerted) {
        pingTimeoutAlerted = true;
        alerts.push_back(WatchdogAlert{
            "Server Unresponsive",
            "No heartbeat response from server. Connection or server may be stalled.",
            "WARNING"
        });
    }

    return alerts;
}

} // namespace morgana::state
