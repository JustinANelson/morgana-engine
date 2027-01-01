#include "morgana/domain/game/GameVillagersAndStance.hpp"
#include "morgana/domain/game/GameTimeAndFarming.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <climits>

namespace morgana::domain::game {

const WorldObjectKindLook* WorldObjectKind::look(std::string_view lookId) const noexcept {
    for (const auto& l : looks) {
        if (l.id == lookId) return &l;
    }
    return nullptr;
}

std::vector<spatial::TileCoord> WorldObjectKind::footprintTiles(int anchorX, int anchorY) const {
    const int w = std::clamp(widthTiles, 1, kMaxFootprintTiles);
    const int h = std::clamp(heightTiles, 1, kMaxFootprintTiles);
    std::vector<spatial::TileCoord> out;
    out.reserve(static_cast<size_t>(w * h));
    for (int dy = 0; dy < h; ++dy) {
        for (int dx = 0; dx < w; ++dx) out.push_back(spatial::TileCoord{anchorX + dx, anchorY + dy});
    }
    return out;
}

std::string WorldObjectKind::lookIdAt(const std::map<std::string, std::string>& data, int64_t tick) {
    std::string id;
    if (auto it = data.find(kLookKey); it != data.end()) id = it->second;
    auto atIt = data.find(kLookAtKey);
    if (atIt == data.end()) return id;
    int64_t best = LLONG_MIN;
    std::string_view sv = atIt->second;
    size_t pos = 0;
    while (true) {
        const size_t comma = sv.find(',', pos);
        const std::string_view part = (comma == std::string_view::npos) ? sv.substr(pos) : sv.substr(pos, comma - pos);
        const size_t colon = part.find(':');
        if (colon != std::string_view::npos && colon > 0) {
            std::string_view lhs = part.substr(0, colon);
            while (!lhs.empty() && std::isspace(static_cast<unsigned char>(lhs.front()))) lhs.remove_prefix(1);
            while (!lhs.empty() && std::isspace(static_cast<unsigned char>(lhs.back()))) lhs.remove_suffix(1);
            int64_t at = 0;
            const auto [ptr, ec] = std::from_chars(lhs.data(), lhs.data() + lhs.size(), at);
            if (ec == std::errc{} && ptr == lhs.data() + lhs.size() && at <= tick && at >= best) {
                best = at;
                std::string_view rhs = part.substr(colon + 1);
                while (!rhs.empty() && std::isspace(static_cast<unsigned char>(rhs.front()))) rhs.remove_prefix(1);
                while (!rhs.empty() && std::isspace(static_cast<unsigned char>(rhs.back()))) rhs.remove_suffix(1);
                id.assign(rhs);
            }
        }
        if (comma == std::string_view::npos) break;
        pos = comma + 1;
    }
    return id;
}

const WorldObjectKind* WorldObjectsDefinition::kind(std::string_view id) const noexcept {
    for (const auto& k : kinds) {
        if (k.id == id) return &k;
    }
    return nullptr;
}

StancePermission CombatStanceDefinition::permissionOn(int mapId) const noexcept {
    for (const auto& r : maps) {
        for (int id : r.mapIds) {
            if (id == mapId) return r.permission;
        }
    }
    return defaultPermission;
}

int NpcStop::minuteOfDay() const noexcept {
    const size_t colon = at.find(':');
    if (colon == std::string::npos || colon == 0 || colon > 2 || at.size() - colon - 1 != 2) return -1;
    for (size_t i = 0; i < at.size(); ++i) {
        if (i == colon) continue;
        if (!std::isdigit(static_cast<unsigned char>(at[i]))) return -1;
    }
    int h = 0, m = 0;
    std::from_chars(at.data(), at.data() + colon, h);
    std::from_chars(at.data() + colon + 1, at.data() + at.size(), m);
    if (h < 0 || h > 23 || m < 0 || m > 59) return -1;
    return h * 60 + m;
}

int NpcStop::minuteAt(int timeOfDayPermille) noexcept {
    return std::clamp(timeOfDayPermille, 0, 999) * 1440 / 1000;
}

int NpcRoutine::weekdayOf(const ClockTime& time) noexcept {
    return (time.dayOfSeason - 1) % 7 + 1;
}

bool NpcRoutine::appliesOn(const ClockTime& time) const {
    const bool seasonOk = seasons.empty() ||
        std::find(seasons.begin(), seasons.end(), time.seasonName) != seasons.end();
    const bool dayOk = weekdays.empty() ||
        std::find(weekdays.begin(), weekdays.end(), weekdayOf(time)) != weekdays.end();
    return seasonOk && dayOk;
}

std::optional<NpcStop> NpcRoutine::stopAt(int minuteOfDayVal) const {
    if (stops.empty()) return std::nullopt;
    std::vector<NpcStop> sorted = stops;
    std::stable_sort(sorted.begin(), sorted.end(), [](const NpcStop& a, const NpcStop& b) {
        return a.minuteOfDay() < b.minuteOfDay();
    });
    std::optional<NpcStop> best;
    for (const auto& s : sorted) {
        if (s.minuteOfDay() <= minuteOfDayVal) best = s;
    }
    return best.has_value() ? best : std::optional<NpcStop>(sorted.back());
}

std::set<int> NpcSchedulesDefinition::npcIds() const {
    std::set<int> out;
    for (const auto& r : routines) out.insert(r.npcId);
    return out;
}

const NpcRoutine* NpcSchedulesDefinition::routineFor(int npcId,
                                                     const ClockTime& time,
                                                     const std::function<bool(std::string_view)>& isFlagSet) const {
    for (const auto& r : routines) {
        if (r.npcId != npcId || !r.appliesOn(time)) continue;
        const bool blank = r.requiresFlag.find_first_not_of(" \t\r\n") == std::string::npos;
        if (blank || !isFlagSet || isFlagSet(r.requiresFlag)) return &r;
    }
    return nullptr;
}

int GiftTastePoints::of(GiftTaste taste) const noexcept {
    switch (taste) {
        case GiftTaste::LOVED: return loved;
        case GiftTaste::LIKED: return liked;
        case GiftTaste::NEUTRAL: return neutral;
        case GiftTaste::DISLIKED: return disliked;
        case GiftTaste::HATED: return hated;
    }
    return neutral;
}

GiftTaste VillagerDefinition::tasteOf(int itemId) const noexcept {
    if (std::find(loved.begin(), loved.end(), itemId) != loved.end()) return GiftTaste::LOVED;
    if (std::find(liked.begin(), liked.end(), itemId) != liked.end()) return GiftTaste::LIKED;
    if (std::find(hated.begin(), hated.end(), itemId) != hated.end()) return GiftTaste::HATED;
    if (std::find(disliked.begin(), disliked.end(), itemId) != disliked.end()) return GiftTaste::DISLIKED;
    return otherwise;
}

bool VillagerDefinition::isBirthday(const ClockTime* time) const noexcept {
    return time != nullptr && birthdayDay > 0 && birthdaySeason == time->seasonName && birthdayDay == time->dayOfSeason;
}

const VillagerDefinition* RelationshipsDefinition::villager(int npcId) const noexcept {
    for (const auto& v : villagers) {
        if (v.npcId == npcId) return &v;
    }
    return nullptr;
}

int RelationshipsDefinition::heartsFor(int points) const noexcept {
    if (pointsPerHeart <= 0) return 0;
    return std::clamp(points / pointsPerHeart, 0, maxHearts);
}

} // namespace morgana::domain::game
