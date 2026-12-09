#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace morgana::state {

struct WatchdogAlert {
    std::string title;
    std::string text;
    std::string kind; // "WARNING" or "GOOD"
};

/**
 * Pure client-side heartbeat and interaction watchdog.
 *
 * Tracks:
 * 1. Ping/pong heartbeat timeouts and server tick stalls.
 * 2. Degraded server subsystems reported in PongPacket.
 * 3. Expected server responses after player interactions (NPCs, dialogue, plugin windows).
 */
class ClientWatchdog {
public:
    static constexpr std::uint64_t PING_TIMEOUT_MS = 10000;
    static constexpr std::uint64_t DEFAULT_ACTION_TIMEOUT_MS = 2500;
    static constexpr int STALL_CONSECUTIVE_PONGS = 2;

    void reset();

    void onPingSent(std::uint64_t nowMs);

    std::vector<WatchdogAlert> onPongReceived(
        std::uint64_t nowMs,
        long long serverTick,
        bool healthy,
        const std::vector<std::string>& degradedSystems
    );

    void expectResponse(
        std::uint64_t nowMs,
        std::string actionLabel,
        std::uint64_t timeoutMs = DEFAULT_ACTION_TIMEOUT_MS
    );

    void onResponseReceived();

    std::vector<WatchdogAlert> tick(std::uint64_t nowMs);

    bool hasPendingResponse() const { return pendingActionActive; }
    bool isServerHealthy() const { return lastServerHealthy; }

private:
    std::uint64_t awaitingPongSinceMs = 0;
    bool pingTimeoutAlerted = false;

    bool hasServerTick = false;
    long long lastServerTick = 0;
    int stalledPongCount = 0;
    bool stallAlerted = false;

    bool lastServerHealthy = true;
    std::string lastDegradedKey;

    bool pendingActionActive = false;
    std::string pendingActionLabel;
    std::uint64_t pendingActionDeadlineMs = 0;
};

} // namespace morgana::state
