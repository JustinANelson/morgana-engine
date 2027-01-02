#include "morgana/server/ConnectionGate.hpp"
#include "morgana/persistence/DocumentStore.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>

namespace morgana::server {

namespace {

int64_t systemNowMillis() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()
    ).count();
}

std::string formatIpv4(const std::vector<uint8_t>& b) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
    return std::string(buf);
}

std::string formatIpv6Uncompressed(const std::vector<uint8_t>& b) {
    char buf[64];
    std::snprintf(
        buf, sizeof(buf), "%x:%x:%x:%x:%x:%x:%x:%x",
        static_cast<unsigned>((b[0] << 8) | b[1]),
        static_cast<unsigned>((b[2] << 8) | b[3]),
        static_cast<unsigned>((b[4] << 8) | b[5]),
        static_cast<unsigned>((b[6] << 8) | b[7]),
        static_cast<unsigned>((b[8] << 8) | b[9]),
        static_cast<unsigned>((b[10] << 8) | b[11]),
        static_cast<unsigned>((b[12] << 8) | b[13]),
        static_cast<unsigned>((b[14] << 8) | b[15])
    );
    return std::string(buf);
}

} // namespace

ConnectionGateSettings ConnectionGateSettings::from(const std::optional<persistence::ConnectionsConfig>& config) {
    const persistence::ConnectionsConfig c = config.value_or(persistence::ConnectionsConfig{});
    ConnectionGateSettings out;
    out.enabled = c.enabled;
    out.maxPerIp = c.maxPerIp;
    out.maxTotal = c.maxTotal;
    out.burst = c.burst;
    out.newPerMinute = c.newPerMinute;
    out.strikesToBan = c.strikesToBan;
    out.banMinutes = c.banMinutes;
    out.maxBanMinutes = c.maxBanMinutes;
    out.preLoginSeconds = c.preLoginSeconds;
    for (const auto& entry : c.allow) {
        if (auto r = persistence::AddressRange::parse(entry); r.has_value()) {
            out.allow.push_back(std::move(*r));
        }
    }
    return out;
}

ConnectionGate::ConnectionGate(
    ConnectionGateSettings settings,
    std::function<int64_t()> nowMillis,
    std::optional<std::filesystem::path> banFile
) : settings_(std::move(settings)),
    nowMillis_(nowMillis ? std::move(nowMillis) : std::function<int64_t()>(systemNowMillis)),
    banFile_(std::move(banFile)) {
    std::lock_guard<std::mutex> lock(mu_);
    loadBansLocked();
}

void ConnectionGate::setOnBan(std::function<void(const std::string&)> cb) {
    std::lock_guard<std::mutex> lock(mu_);
    onBan_ = std::move(cb);
}

bool ConnectionGate::isLoopback(std::string_view address) {
    const auto bytes = persistence::AddressRange::parseLiteralBytes(address);
    if (!bytes.has_value()) return false;
    if (bytes->size() == 4) return (*bytes)[0] == 127;
    if (bytes->size() == 16) {
        for (size_t i = 0; i < 15; ++i) {
            if ((*bytes)[i] != 0) return false;
        }
        return (*bytes)[15] == 1;
    }
    return false;
}

std::string ConnectionGate::keyOf(std::string_view address) {
    const auto bytes = persistence::AddressRange::parseLiteralBytes(address);
    if (!bytes.has_value()) return std::string(address);
    if (bytes->size() == 4) return formatIpv4(*bytes);
    if (bytes->size() == 16) {
        std::vector<uint8_t> block(16, 0);
        for (size_t i = 0; i < 8; ++i) block[i] = (*bytes)[i];
        return formatIpv6Uncompressed(block) + "/64";
    }
    return std::string(address);
}

bool ConnectionGate::isExempt(std::string_view address) const {
    if (isLoopback(address)) return true;
    const auto bytes = persistence::AddressRange::parseLiteralBytes(address);
    if (!bytes.has_value()) return false;
    for (const auto& range : settings_.allow) {
        if (range.contains(*bytes)) return true;
    }
    return false;
}

GateVerdict ConnectionGate::admit(std::string_view address) {
    std::optional<std::string> newlyBanned;
    std::function<void(const std::string&)> cb;
    GateVerdict verdict;
    {
        std::lock_guard<std::mutex> lock(mu_);
        verdict = admitLocked(address, newlyBanned);
        if (newlyBanned.has_value()) cb = onBan_;
    }
    if (newlyBanned.has_value() && cb) cb(*newlyBanned);
    return verdict;
}

GateVerdict ConnectionGate::admitLocked(std::string_view address, std::optional<std::string>& newlyBanned) {
    if (!settings_.enabled || isExempt(address)) {
        ++total_;
        return GateVerdict::ALLOW;
    }
    const int64_t now = nowMillis_();
    maybePruneLocked(now);
    const std::string key = keyOf(address);
    if (activeBanLocked(key, now).has_value()) return refuseLocked(GateVerdict::BANNED);
    if (total_ >= settings_.maxTotal) return refuseLocked(GateVerdict::SERVER_FULL);

    auto& entry = entries_.try_emplace(key, Entry{static_cast<double>(settings_.burst), now, 0, {}, 0, -4'611'686'018'427'387'904LL, now}).first->second;
    entry.touched = now;
    if (entry.connections >= settings_.maxPerIp) return refuseLocked(GateVerdict::TOO_MANY_FROM_ADDRESS);

    const int64_t elapsed = std::max<int64_t>(0, now - entry.lastRefill);
    entry.lastRefill = now;
    entry.tokens = std::min(
        static_cast<double>(settings_.burst),
        entry.tokens + static_cast<double>(elapsed) * static_cast<double>(settings_.newPerMinute) / 60000.0
    );
    if (entry.tokens < 1.0) {
        newlyBanned = strikeLocked(key, entry, now, "connection flood");
        return refuseLocked(GateVerdict::TOO_FAST);
    }
    entry.tokens -= 1.0;
    entry.connections += 1;
    ++total_;
    return GateVerdict::ALLOW;
}

bool ConnectionGate::isBanned(std::string_view address) {
    std::lock_guard<std::mutex> lock(mu_);
    return settings_.enabled && !isExempt(address) && activeBanLocked(keyOf(address), nowMillis_()).has_value();
}

void ConnectionGate::release(std::string_view address) {
    std::lock_guard<std::mutex> lock(mu_);
    total_ = std::max(0, total_ - 1);
    if (!settings_.enabled || isExempt(address)) return;
    if (auto it = entries_.find(keyOf(address)); it != entries_.end()) {
        it->second.connections = std::max(0, it->second.connections - 1);
    }
}

GateVerdict ConnectionGate::refuseLocked(GateVerdict verdict) {
    refused_[verdict] += 1;
    return verdict;
}

void ConnectionGate::strike(std::string_view address, std::string_view reason) {
    if (!settings_.enabled) return;
    std::optional<std::string> bannedKey;
    std::function<void(const std::string&)> cb;
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (isExempt(address)) return;
        const int64_t now = nowMillis_();
        const std::string key = keyOf(address);
        auto& entry = entries_.try_emplace(key, Entry{static_cast<double>(settings_.burst), now, 0, {}, 0, -4'611'686'018'427'387'904LL, now}).first->second;
        entry.touched = now;
        bannedKey = strikeLocked(key, entry, now, reason);
        if (bannedKey.has_value()) cb = onBan_;
    }
    if (bannedKey.has_value() && cb) cb(*bannedKey);
}

std::optional<IpBan> ConnectionGate::ban(std::string_view address, int64_t minutes, std::string_view reason) {
    IpBan result;
    std::function<void(const std::string&)> cb;
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (isExempt(address)) return std::nullopt;
        const int64_t now = nowMillis_();
        const std::string key = keyOf(address);
        const int64_t clamped = std::clamp<int64_t>(minutes, 1, kMaxManualMinutes);
        result = IpBan{key, now + clamped * 60'000LL, std::string(reason)};
        bans_[key] = result;
        saveBansLocked();
        cb = onBan_;
    }
    if (cb) cb(result.key);
    return result;
}

bool ConnectionGate::unban(std::string_view address) {
    std::lock_guard<std::mutex> lock(mu_);
    const std::string key = keyOf(address);
    if (auto it = entries_.find(key); it != entries_.end()) {
        it->second.strikes.clear();
        it->second.banLevel = 0;
    }
    const bool removed = bans_.erase(key) > 0;
    if (removed) saveBansLocked();
    return removed;
}

std::vector<IpBan> ConnectionGate::bans() {
    std::lock_guard<std::mutex> lock(mu_);
    const int64_t now = nowMillis_();
    bool changed = false;
    for (auto it = bans_.begin(); it != bans_.end();) {
        if (it->second.untilMillis <= now) {
            it = bans_.erase(it);
            changed = true;
        } else {
            ++it;
        }
    }
    if (changed) saveBansLocked();
    std::vector<IpBan> out;
    out.reserve(bans_.size());
    for (const auto& [_, b] : bans_) out.push_back(b);
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
        return a.untilMillis < b.untilMillis;
    });
    return out;
}

std::optional<std::string> ConnectionGate::strikeLocked(
    const std::string& key,
    Entry& entry,
    int64_t now,
    std::string_view reason
) {
    while (!entry.strikes.empty() && now - entry.strikes.front() > kStrikeWindowMs) {
        entry.strikes.pop_front();
    }
    entry.strikes.push_back(now);
    if (static_cast<int>(entry.strikes.size()) < settings_.strikesToBan) return std::nullopt;

    if (now - entry.lastBanAt > kLevelDecayMs) entry.banLevel = 0;
    const int shift = std::min(entry.banLevel, 20);
    const int64_t minutes = std::min<int64_t>(
        static_cast<int64_t>(settings_.banMinutes) << shift,
        static_cast<int64_t>(settings_.maxBanMinutes)
    );
    entry.banLevel += 1;
    entry.lastBanAt = now;
    entry.strikes.clear();
    bans_[key] = IpBan{key, now + minutes * 60'000LL, std::string(reason)};
    saveBansLocked();
    return key;
}

std::optional<IpBan> ConnectionGate::activeBanLocked(const std::string& key, int64_t now) {
    auto it = bans_.find(key);
    if (it == bans_.end()) return std::nullopt;
    if (it->second.untilMillis > now) return it->second;
    bans_.erase(it);
    saveBansLocked();
    return std::nullopt;
}

int ConnectionGate::trackedAddresses() const {
    std::lock_guard<std::mutex> lock(mu_);
    return static_cast<int>(entries_.size());
}

std::map<GateVerdict, int64_t> ConnectionGate::refusedCounts() const {
    std::lock_guard<std::mutex> lock(mu_);
    return refused_;
}

int ConnectionGate::activeConnections() const {
    std::lock_guard<std::mutex> lock(mu_);
    return total_;
}

void ConnectionGate::maybePruneLocked(int64_t now) {
    if ((++calls_ % kPruneEvery) != 0 && entries_.size() < kMaxTracked) return;
    for (auto it = entries_.begin(); it != entries_.end();) {
        if (it->second.connections == 0 && now - it->second.touched > kIdleForgetMs && !bans_.contains(it->first)) {
            it = entries_.erase(it);
        } else {
            ++it;
        }
    }
    if (entries_.size() >= kMaxTracked) {
        std::vector<std::pair<int64_t, std::string>> idle;
        for (const auto& [k, e] : entries_) {
            if (e.connections == 0 && !bans_.contains(k)) idle.emplace_back(e.touched, k);
        }
        std::sort(idle.begin(), idle.end());
        const size_t dropCount = entries_.size() - kMaxTracked / 2;
        for (size_t i = 0; i < dropCount && i < idle.size(); ++i) {
            entries_.erase(idle[i].second);
        }
    }
    bool changed = false;
    for (auto it = bans_.begin(); it != bans_.end();) {
        if (it->second.untilMillis <= now) {
            it = bans_.erase(it);
            changed = true;
        } else {
            ++it;
        }
    }
    if (changed) saveBansLocked();
}

void ConnectionGate::loadBansLocked() {
    if (!banFile_.has_value() || !std::filesystem::is_regular_file(*banFile_)) return;
    try {
        const int64_t now = nowMillis_();
        const auto list = domain::schema::fromJson<std::vector<IpBan>>(
            nlohmann::json::parse(persistence::detail::readAllText(*banFile_))
        );
        for (const auto& b : list) {
            if (b.untilMillis > now) bans_[b.key] = b;
        }
    } catch (...) {
        // Ignore unreadable ban file.
    }
}

void ConnectionGate::saveBansLocked() {
    if (!banFile_.has_value()) return;
    try {
        std::vector<IpBan> list;
        list.reserve(bans_.size());
        for (const auto& [_, b] : bans_) list.push_back(b);
        persistence::detail::atomicWriteText(*banFile_, domain::schema::toJson(list).dump(2));
    } catch (...) {
        // Keep gate usable even if disk write fails.
    }
}

} // namespace morgana::server
