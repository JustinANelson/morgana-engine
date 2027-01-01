#include "morgana/domain/social/SocialRules.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdio>

namespace morgana::domain::social {

namespace {

std::string toLowerAscii(std::string_view sv) {
    std::string out(sv);
    for (char& c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

} // namespace

NameListChange FriendRules::add(const std::set<std::string>& friends,
                                std::string_view selfName,
                                std::string_view friendName,
                                int maxFriends) {
    if (equalsIgnoreCase(friendName, selfName)) {
        return {false, {}, "You cannot add yourself as a friend."};
    }
    if (contains(friends, friendName)) {
        return {false, {}, std::string(friendName) + " is already on your friends list."};
    }
    if (static_cast<int>(friends.size()) >= maxFriends) {
        return {false, {}, "Your friends list is full (" + std::to_string(maxFriends) + ")."};
    }
    auto next = friends;
    next.emplace(friendName);
    return {true, std::move(next), ""};
}

NameListChange FriendRules::remove(const std::set<std::string>& friends, std::string_view name) {
    std::set<std::string> kept;
    for (const auto& f : friends) {
        if (!equalsIgnoreCase(f, name)) kept.insert(f);
    }
    if (kept.size() == friends.size()) {
        return {false, {}, std::string(name) + " is not on your friends list."};
    }
    return {true, std::move(kept), ""};
}

bool FriendRules::contains(const std::set<std::string>& friends, std::string_view name) {
    for (const auto& f : friends) {
        if (equalsIgnoreCase(f, name)) return true;
    }
    return false;
}

std::vector<std::string> FriendRules::sorted(const std::vector<std::string>& friends,
                                             const std::function<bool(const std::string&)>& isOnline) {
    std::vector<std::string> out = friends;
    std::sort(out.begin(), out.end(), [&](const std::string& a, const std::string& b) {
        const bool oa = isOnline(a);
        const bool ob = isOnline(b);
        if (oa != ob) return oa; // Online first.
        return toLowerAscii(a) < toLowerAscii(b);
    });
    return out;
}

NameListChange IgnoreRules::add(const std::set<std::string>& ignored,
                                std::string_view selfName,
                                std::string_view name,
                                int maxIgnored) {
    if (equalsIgnoreCase(name, selfName)) {
        return {false, {}, "You cannot ignore yourself."};
    }
    if (contains(ignored, name)) {
        return {false, {}, "You already ignore " + std::string(name) + "."};
    }
    if (static_cast<int>(ignored.size()) >= maxIgnored) {
        return {false, {}, "Your ignore list is full (" + std::to_string(maxIgnored) + ")."};
    }
    auto next = ignored;
    next.emplace(name);
    return {true, std::move(next), ""};
}

NameListChange IgnoreRules::remove(const std::set<std::string>& ignored, std::string_view name) {
    std::set<std::string> kept;
    for (const auto& n : ignored) {
        if (!equalsIgnoreCase(n, name)) kept.insert(n);
    }
    if (kept.size() == ignored.size()) {
        return {false, {}, "You are not ignoring " + std::string(name) + "."};
    }
    return {true, std::move(kept), ""};
}

bool IgnoreRules::contains(const std::set<std::string>& ignored, std::string_view name) {
    for (const auto& n : ignored) {
        if (equalsIgnoreCase(n, name)) return true;
    }
    return false;
}

std::string GuildBankLog::line(int64_t tick, std::string_view text) {
    return "@" + std::to_string(tick) + " " + std::string(text);
}

std::pair<std::optional<int64_t>, std::string> GuildBankLog::parse(std::string_view raw) {
    if (raw.empty() || raw[0] != '@') {
        return {std::nullopt, std::string(raw)};
    }
    const size_t space = raw.find(' ');
    if (space == std::string_view::npos || space <= 1) {
        return {std::nullopt, std::string(raw)};
    }
    int64_t tick = 0;
    const char* begin = raw.data() + 1;
    const char* end = raw.data() + space;
    const auto [ptr, ec] = std::from_chars(begin, end, tick);
    if (ec != std::errc{} || ptr != end) {
        return {std::nullopt, std::string(raw)};
    }
    return {tick, std::string(raw.substr(space + 1))};
}

std::string GuildBankLog::display(std::string_view raw, int64_t dayTicks) {
    const auto [tickOpt, text] = parse(raw);
    if (!tickOpt.has_value()) return text;
    const int64_t tick = *tickOpt;
    const int64_t day = tick / dayTicks + 1;
    const int64_t seconds = (tick % dayTicks) / kTicksPerSecond;
    const int64_t scaled = seconds * 86'400LL / (dayTicks / kTicksPerSecond);
    const int64_t hour = scaled / 3600;
    const int64_t minute = (scaled % 3600) / 60;
    char buf[64];
    std::snprintf(buf, sizeof(buf), "Day %lld %02lld:%02lld  ",
                  static_cast<long long>(day),
                  static_cast<long long>(hour),
                  static_cast<long long>(minute));
    return std::string(buf) + text;
}

} // namespace morgana::domain::social
