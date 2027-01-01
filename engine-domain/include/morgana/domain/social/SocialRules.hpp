#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace morgana::domain::social {

struct NameListChange {
    bool updated = false;
    std::set<std::string> names;
    std::string reason;
};

// Pure rules for the friends list matching FriendRules.kt.
struct FriendRules {
    static constexpr int kMaxFriends = 100;

    static NameListChange add(const std::set<std::string>& friends,
                              std::string_view selfName,
                              std::string_view friendName,
                              int maxFriends = kMaxFriends);

    static NameListChange remove(const std::set<std::string>& friends, std::string_view name);

    static bool contains(const std::set<std::string>& friends, std::string_view name);

    static std::vector<std::string> sorted(const std::vector<std::string>& friends,
                                           const std::function<bool(const std::string&)>& isOnline);
};

// Pure rules for the ignore list matching IgnoreRules.kt.
struct IgnoreRules {
    static constexpr int kMaxIgnored = 100;

    static NameListChange add(const std::set<std::string>& ignored,
                              std::string_view selfName,
                              std::string_view name,
                              int maxIgnored = kMaxIgnored);

    static NameListChange remove(const std::set<std::string>& ignored, std::string_view name);

    static bool contains(const std::set<std::string>& ignored, std::string_view name);
};

// Guild vault log line formatting/parsing matching GuildBankLog.kt.
struct GuildBankLog {
    static constexpr int64_t kTicksPerSecond = 20;
    static constexpr int64_t kDefaultDayTicks = 1'728'000;

    static std::string line(int64_t tick, std::string_view text);
    static std::pair<std::optional<int64_t>, std::string> parse(std::string_view line);
    static std::string display(std::string_view line, int64_t dayTicks = kDefaultDayTicks);
};

} // namespace morgana::domain::social
