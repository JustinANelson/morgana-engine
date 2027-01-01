#pragma once

#include <optional>
#include <string>

namespace morgana::domain::script {

struct ScriptFriendship {
    int npcId = 0;
    int points = 0;
    int hearts = 0;
    int maxHearts = 0;
    int pointsPerHeart = 0;
    bool talkedToday = false;
    int giftsToday = 0;
    int giftsThisWeek = 0;
    std::optional<std::string> giftRefusal = std::nullopt;
    bool birthdayToday = false;

    bool operator==(const ScriptFriendship&) const = default;
};

struct ScriptGiftPreview {
    bool allowed = false;
    std::string reason;
    std::string taste;
    int points = 0;
    bool birthday = false;
    int heartsBefore = 0;
    int heartsAfter = 0;

    bool operator==(const ScriptGiftPreview&) const = default;
};

struct ScriptNpcSchedule {
    int npcId = 0;
    std::string stopAt;
    int stopMapId = 0;
    int stopX = 0;
    int stopY = 0;
    std::optional<std::string> instanceId = std::nullopt;
    std::optional<int> mapId = std::nullopt;
    std::optional<int> x = std::nullopt;
    std::optional<int> y = std::nullopt;

    bool operator==(const ScriptNpcSchedule&) const = default;
};

} // namespace morgana::domain::script
