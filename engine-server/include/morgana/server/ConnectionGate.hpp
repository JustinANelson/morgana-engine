#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/persistence/AddressRange.hpp"
#include "morgana/persistence/ServerConfig.hpp"

#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace morgana::server {

// Exact port of server-app/.../ConnectionGate.kt.
class AbuseReporter {
public:
    virtual ~AbuseReporter() = default;
    virtual void strike(std::string_view address, std::string_view reason) = 0;
};

enum class GateVerdict {
    ALLOW,
    BANNED,
    TOO_MANY_FROM_ADDRESS,
    TOO_FAST,
    SERVER_FULL,
};

struct IpBan {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.IpBan"; }
    std::string key;
    int64_t untilMillis = 0;
    std::string reason;
    bool operator==(const IpBan&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("key", &IpBan::key),
            domain::schema::field("untilMillis", &IpBan::untilMillis),
            domain::schema::field("reason", &IpBan::reason)
        );
    }
};

struct ConnectionGateSettings {
    bool enabled = true;
    int maxPerIp = 8;
    int maxTotal = 1000;
    int burst = 10;
    int newPerMinute = 30;
    int strikesToBan = 5;
    int banMinutes = 10;
    int maxBanMinutes = 1440;
    int preLoginSeconds = 30;
    std::vector<persistence::AddressRange> allow;

    static ConnectionGateSettings from(const std::optional<persistence::ConnectionsConfig>& config);
};

class ConnectionGate final : public AbuseReporter {
public:
    static constexpr int64_t kStrikeWindowMs = 10LL * 60 * 1000;
    static constexpr int64_t kLevelDecayMs = 24LL * 3600 * 1000;
    static constexpr int64_t kIdleForgetMs = 15LL * 60 * 1000;
    static constexpr int64_t kMaxManualMinutes = 43'200;

    explicit ConnectionGate(
        ConnectionGateSettings settings = {},
        std::function<int64_t()> nowMillis = {},
        std::optional<std::filesystem::path> banFile = std::nullopt
    );

    void setOnBan(std::function<void(const std::string&)> cb);

    GateVerdict admit(std::string_view address);
    bool isBanned(std::string_view address);
    void release(std::string_view address);

    void strike(std::string_view address, std::string_view reason) override;
    std::optional<IpBan> ban(std::string_view address, int64_t minutes, std::string_view reason);
    bool unban(std::string_view address);
    std::vector<IpBan> bans();

    int preLoginSeconds() const noexcept { return settings_.preLoginSeconds; }
    bool isExempt(std::string_view address) const;
    int trackedAddresses() const;
    std::map<GateVerdict, int64_t> refusedCounts() const;
    int activeConnections() const;

    // Matches JVM InetAddress key: dotted IPv4 for IPv4/IPv4-mapped, uncompressed 8-group /64 for IPv6.
    static std::string keyOf(std::string_view address);
    static bool isLoopback(std::string_view address);

private:
    struct Entry {
        double tokens = 0.0;
        int64_t lastRefill = 0;
        int connections = 0;
        std::deque<int64_t> strikes;
        int banLevel = 0;
        int64_t lastBanAt = -4'611'686'018'427'387'904LL;
        int64_t touched = 0;
    };

    GateVerdict admitLocked(std::string_view address, std::optional<std::string>& newlyBanned);
    GateVerdict refuseLocked(GateVerdict verdict);
    std::optional<std::string> strikeLocked(const std::string& key, Entry& entry, int64_t now, std::string_view reason);
    std::optional<IpBan> activeBanLocked(const std::string& key, int64_t now);
    void maybePruneLocked(int64_t now);
    void loadBansLocked();
    void saveBansLocked();

    static constexpr int kPruneEvery = 256;
    static constexpr size_t kMaxTracked = 50'000;

    ConnectionGateSettings settings_;
    std::function<int64_t()> nowMillis_;
    std::optional<std::filesystem::path> banFile_;
    mutable std::mutex mu_;
    std::function<void(const std::string&)> onBan_;
    std::map<std::string, Entry> entries_;
    std::map<std::string, IpBan> bans_;
    int total_ = 0;
    int calls_ = 0;
    std::map<GateVerdict, int64_t> refused_;
};

} // namespace morgana::server
