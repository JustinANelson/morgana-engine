#pragma once

#include "morgana/protocol/ClientPackets.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace morgana::server {

// Exact port of server-app/.../PacketLimits.kt.
enum class PacketClass {
    AUTH,
    PRE_AUTH,
    PING,
    CHAT,
    MOVE,
    ACTION,
    ECONOMY,
    COMMAND,
    EDIT,
};

struct PacketClassInfo {
    std::string_view label;
    int burst;
    int perMinute;
    int kickAfterDrops;
};

PacketClassInfo packetClassInfo(PacketClass cls) noexcept;

struct PacketLimitSettings {
    bool enabled = true;
    double scale = 1.0;
};

enum class LimitVerdict { ALLOW, DROP, KICK };

struct LimitDecision {
    LimitVerdict verdict = LimitVerdict::ALLOW;
    PacketClass packetClass = PacketClass::ACTION;
    std::optional<std::string> notice = std::nullopt;

    bool allowed() const noexcept { return verdict == LimitVerdict::ALLOW; }
};

class PacketLimiter {
public:
    static constexpr int64_t kWindowMs = 10'000;
    static constexpr int64_t kNoticeEveryMs = 5'000;

    PacketLimiter(
        PacketLimitSettings settings,
        double moveRateMultiplier,
        std::function<int64_t()> timeMillis
    );

    LimitDecision admit(const std::string& sessionId, bool authenticated, const protocol::ClientPacket& packet);
    void forget(const std::string& sessionId);
    std::map<PacketClass, int64_t> droppedCounts() const;
    int64_t kickCount() const;

    static PacketClass classify(const protocol::ClientPacket& packet, bool authenticated) noexcept;

private:
    struct Bucket {
        double tokens = 0.0;
        int64_t lastMillis = 0;
    };
    struct SessionState {
        std::map<PacketClass, Bucket> buckets;
        int64_t windowStart = 0;
        int windowDrops = 0;
        int64_t lastNotice = -4'611'686'018'427'387'904LL; // INT64_MIN / 2
        bool kicked = false;
    };

    double capacity(PacketClass cls) const noexcept;
    double refillPerMs(PacketClass cls) const noexcept;

    bool enabled_;
    double scale_;
    double moveScale_;
    std::function<int64_t()> timeMillis_;
    mutable std::mutex mu_;
    std::map<std::string, SessionState> sessions_;
    std::map<PacketClass, int64_t> dropped_;
    int64_t kicks_ = 0;
};

struct InputLimits {
    static constexpr size_t kMaxPassword = 128;
    static constexpr size_t kMaxChat = 300;
    static constexpr size_t kMaxCommand = 300;
    static constexpr size_t kMaxPlayerNameArg = 32;
    static constexpr size_t kMaxGuildText = 200;
    static constexpr size_t kMaxGuildTag = 8;

    static std::optional<std::string> violation(const protocol::ClientPacket& packet);
};

} // namespace morgana::server
