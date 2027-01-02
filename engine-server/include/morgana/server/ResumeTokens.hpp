#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace morgana::server {

// Exact port of server-app/.../ResumeTokens.kt.
class ResumeTokens {
public:
    static constexpr int64_t kDefaultGraceMs = 30LL * 60 * 1000;
    static constexpr int64_t kDefaultOverlapMs = 60LL * 1000;

    struct Redeemed {
        std::string accountId;
        std::optional<std::string> characterId = std::nullopt;
        bool operator==(const Redeemed&) const = default;
    };

    explicit ResumeTokens(
        int64_t graceMs = kDefaultGraceMs,
        int64_t overlapMs = kDefaultOverlapMs,
        std::function<int64_t()> clock = {},
        std::function<void(uint8_t*, size_t)> randomBytes = {}
    );

    std::string issue(
        const std::string& accountId,
        const std::string& sessionId,
        std::optional<std::string> characterId = std::nullopt
    );
    void sessionEnded(const std::string& sessionId);
    std::optional<std::string> redeem(std::string_view token);
    std::optional<Redeemed> redeemEntry(std::string_view token);
    size_t size() const;

private:
    struct Entry {
        std::string accountId;
        std::optional<std::string> characterId;
        std::optional<std::string> sessionId;
        int64_t expiresAtMs = 0;
        int64_t retiredAtMs = 0;
    };

    void purgeExpiredLocked();

    int64_t graceMs_;
    int64_t overlapMs_;
    std::function<int64_t()> clock_;
    std::function<void(uint8_t*, size_t)> randomBytes_;
    mutable std::mutex mu_;
    std::map<std::string, Entry> byToken_;
};

} // namespace morgana::server
