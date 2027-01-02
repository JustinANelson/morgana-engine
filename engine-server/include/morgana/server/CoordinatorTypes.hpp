#pragma once

#include "morgana/domain/validation/ContentValidation.hpp"
#include "morgana/protocol/PacketCodec.hpp"
#include "morgana/protocol/ServerPackets.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::server {

// Exact port of server-app/.../CoordinatorTypes.kt.
// One broadcast packet and its wire forms, encoded lazily at most once (tick thread only).
class SharedFrame {
public:
    explicit SharedFrame(protocol::ServerPacket packet) : packet_(std::move(packet)) {}

    const protocol::ServerPacket& packet() const noexcept { return packet_; }

    const std::string& json() {
        if (!json_.has_value()) {
            json_ = protocol::PacketCodec::encodeServerJson(packet_);
        }
        return *json_;
    }

    const std::vector<uint8_t>& cbor() {
        if (!cbor_.has_value()) {
            cbor_ = protocol::PacketCodec::cborFrameOf(json());
        }
        return *cbor_;
    }

private:
    protocol::ServerPacket packet_;
    std::optional<std::string> json_;
    std::optional<std::vector<uint8_t>> cbor_;
};

// Transport-agnostic active client connection managed by the coordinator.
class ClientSession {
public:
    virtual ~ClientSession() = default;

    virtual const std::string& sessionId() const = 0;
    virtual std::optional<std::string> characterId() const = 0;
    virtual void setCharacterId(std::optional<std::string> id) = 0;

    virtual bool isLoopback() const noexcept { return false; }
    virtual std::optional<std::string> remoteAddress() const { return std::nullopt; }
    virtual bool isEncrypted() const noexcept { return false; }

    virtual void send(const protocol::ServerPacket& packet) = 0;
    virtual void sendEncoded(const protocol::ServerPacket& packet, const std::function<std::string()>& /*encoded*/) {
        send(packet);
    }
    virtual void sendFrame(SharedFrame& frame) {
        sendEncoded(frame.packet(), [&frame]() { return frame.json(); });
    }
    virtual void useBinaryFrames(bool /*on*/) {}
    virtual void close(std::string_view reason = "") = 0;
};

struct CoordinatorConstants {
    static constexpr std::string_view kScriptWindowPrefix = "script:";
    static constexpr int kMaxMetricSamples = 180;
    static constexpr int kMaxMapPatchUndo = 32;
    static constexpr int kMaxMapPatchOps = 500;
    static constexpr int64_t kMoveBatchTicks = 2;
    static constexpr int kTicksPerSecond = 20;
    static constexpr int64_t kWallClockIntervalTicks = 20;
    static constexpr int64_t kScriptHeartbeatIntervalTicks = 100;
    static constexpr int kMaxAuthFailures = 5;

    static const std::set<std::string>& moderationCommands() {
        static const std::set<std::string> kSet = {
            "kick", "mute", "unmute", "mutes", "ban", "unban", "bans", "report", "reports", "modlog"
        };
        return kSet;
    }

    static const std::map<std::string, std::string>& moderationUsage() {
        static const std::map<std::string, std::string> kMap = {
            {"kick", "/kick <player> [reason]"},
            {"mute", "/mute <player> <30m|12h|7d|perm> [reason]"},
            {"unmute", "/unmute <player>"},
            {"ban", "/ban <player> [30m|12h|7d|perm] [reason]"},
            {"unban", "/unban <player>"},
            {"mutes", "/mutes"},
            {"bans", "/bans"},
            {"report", "/report <player> <what happened>"},
            {"reports", "/reports"},
            {"modlog", "/modlog [player]"}
        };
        return kMap;
    }
};

struct ContentReloadResult {
    bool applied = false;
    std::vector<std::string> changed;
    domain::validation::ContentReport report;
    std::string summary;
};

} // namespace morgana::server
