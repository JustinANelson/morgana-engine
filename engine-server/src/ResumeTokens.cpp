#include "morgana/server/ResumeTokens.hpp"
#include "morgana/protocol/CryptoSha256.hpp"

#include <array>
#include <chrono>
#include <limits>
#include <stdexcept>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>
#else
#include <fstream>
#endif

namespace morgana::server {

namespace {

int64_t defaultNowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()
    ).count();
}

void defaultRandomBytes(uint8_t* out, size_t len) {
#ifdef _WIN32
    if (BCryptGenRandom(nullptr, out, static_cast<ULONG>(len), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        throw std::runtime_error("BCryptGenRandom failed");
    }
#else
    std::ifstream urandom("/dev/urandom", std::ios::binary);
    if (!urandom.read(reinterpret_cast<char*>(out), static_cast<std::streamsize>(len))) {
        throw std::runtime_error("Failed to read /dev/urandom");
    }
#endif
}

} // namespace

ResumeTokens::ResumeTokens(
    int64_t graceMs,
    int64_t overlapMs,
    std::function<int64_t()> clock,
    std::function<void(uint8_t*, size_t)> randomBytes
) : graceMs_(graceMs),
    overlapMs_(overlapMs),
    clock_(clock ? std::move(clock) : std::function<int64_t()>(defaultNowMs)),
    randomBytes_(randomBytes ? std::move(randomBytes) : std::function<void(uint8_t*, size_t)>(defaultRandomBytes)) {}

std::string ResumeTokens::issue(
    const std::string& accountId,
    const std::string& sessionId,
    std::optional<std::string> characterId
) {
    std::lock_guard<std::mutex> lock(mu_);
    purgeExpiredLocked();
    for (auto it = byToken_.begin(); it != byToken_.end();) {
        if (it->second.accountId == accountId && it->second.retiredAtMs == 0) {
            it = byToken_.erase(it);
        } else {
            ++it;
        }
    }
    std::array<uint8_t, 24> bytes{};
    randomBytes_(bytes.data(), bytes.size());
    const std::string token = protocol::CryptoSha256::base64UrlEncode(bytes.data(), bytes.size());
    byToken_[token] = Entry{
        accountId, std::move(characterId), sessionId, std::numeric_limits<int64_t>::max(), 0
    };
    return token;
}

void ResumeTokens::sessionEnded(const std::string& sessionId) {
    std::lock_guard<std::mutex> lock(mu_);
    const int64_t now = clock_();
    for (auto& [_, entry] : byToken_) {
        if (entry.sessionId.has_value() && *entry.sessionId == sessionId) {
            entry.sessionId = std::nullopt;
            entry.expiresAtMs = now + graceMs_;
        }
    }
}

std::optional<std::string> ResumeTokens::redeem(std::string_view token) {
    auto r = redeemEntry(token);
    return r.has_value() ? std::optional<std::string>(r->accountId) : std::nullopt;
}

std::optional<ResumeTokens::Redeemed> ResumeTokens::redeemEntry(std::string_view token) {
    std::lock_guard<std::mutex> lock(mu_);
    const int64_t now = clock_();
    auto it = byToken_.find(std::string(token));
    if (it == byToken_.end()) return std::nullopt;
    Entry& entry = it->second;

    if (entry.retiredAtMs != 0) {
        for (const auto& [_, other] : byToken_) {
            if (other.accountId == entry.accountId && other.retiredAtMs == 0 && other.sessionId.has_value()) {
                return std::nullopt;
            }
        }
        const Redeemed res{entry.accountId, entry.characterId};
        const bool ok = entry.expiresAtMs >= now;
        byToken_.erase(it);
        return ok ? std::optional<Redeemed>(res) : std::nullopt;
    }

    if (entry.expiresAtMs < now) {
        byToken_.erase(it);
        return std::nullopt;
    }

    const std::string acct = entry.accountId;
    const auto charId = entry.characterId;
    for (auto oit = byToken_.begin(); oit != byToken_.end();) {
        if (oit->second.accountId == acct && oit->second.retiredAtMs != 0) {
            oit = byToken_.erase(oit);
        } else {
            ++oit;
        }
    }
    auto cur = byToken_.find(std::string(token));
    if (cur != byToken_.end()) {
        cur->second.retiredAtMs = now;
        cur->second.sessionId = std::nullopt;
        cur->second.expiresAtMs = now + overlapMs_;
    }
    return Redeemed{acct, charId};
}

void ResumeTokens::purgeExpiredLocked() {
    const int64_t now = clock_();
    for (auto it = byToken_.begin(); it != byToken_.end();) {
        if (it->second.expiresAtMs < now) {
            it = byToken_.erase(it);
        } else {
            ++it;
        }
    }
}

size_t ResumeTokens::size() const {
    std::lock_guard<std::mutex> lock(mu_);
    return byToken_.size();
}

} // namespace morgana::server
