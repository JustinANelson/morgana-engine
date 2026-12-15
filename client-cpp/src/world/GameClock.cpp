#include "world/GameClock.hpp"

#include <algorithm>
#include <cstdio>

namespace morgana::world {

std::string ClockTime::clockText() const {
    const int minutes = timeOfDayPermille * 24 * 60 / 1000;
    char buf[8];
    std::snprintf(buf, sizeof(buf), "%02d:%02d", minutes / 60, minutes % 60);
    return buf;
}

namespace {

const char* phaseAt(const GameClockDef& d, int permille) {
    if (permille < d.dawnStartPermille) return "NIGHT";
    if (permille < d.dayStartPermille) return "DAWN";
    if (permille < d.duskStartPermille) return "DAY";
    if (permille < d.nightStartPermille) return "DUSK";
    return "NIGHT";
}

int lightAt(const GameClockDef& d, int permille) {
    const int night = d.nightLight;
    if (permille < d.dawnStartPermille) return night;
    if (permille < d.dayStartPermille) {
        return night + (1000 - night) * (permille - d.dawnStartPermille) / std::max(1, d.dayStartPermille - d.dawnStartPermille);
    }
    if (permille < d.duskStartPermille) return 1000;
    if (permille < d.nightStartPermille) {
        return 1000 - (1000 - night) * (permille - d.duskStartPermille) / std::max(1, d.nightStartPermille - d.duskStartPermille);
    }
    return night;
}

} // namespace

ClockTime GameClock::at(long long tick) const {
    ClockTime t;
    const long long dayLength = def.dayLengthTicks;
    const long long start = static_cast<long long>(def.startTimePermille) * dayLength / 1000LL;
    const long long shifted = std::max(0LL, tick) + start;
    t.day = shifted / dayLength;
    t.timeOfDayPermille = static_cast<int>((shifted % dayLength) * 1000LL / dayLength);
    const long long perSeason = def.daysPerSeason;
    const long long seasons = static_cast<long long>(def.seasons.size());
    const long long seasonNumber = t.day / perSeason;
    t.seasonIndex = static_cast<int>(seasonNumber % seasons);
    t.seasonName = def.seasons[static_cast<std::size_t>(t.seasonIndex)];
    t.dayOfSeason = static_cast<int>(t.day % perSeason) + 1;
    t.year = seasonNumber / seasons;
    t.phase = phaseAt(def, t.timeOfDayPermille);
    t.light = lightAt(def, t.timeOfDayPermille);
    return t;
}

GameClock parseGameClock(const nlohmann::json& j) {
    GameClock c;
    if (!j.is_object()) return c;
    auto& d = c.def;
    auto num = [&j](const char* key, int fallback) {
        return j.contains(key) && j[key].is_number_integer() ? j[key].get<int>() : fallback;
    };
    d.dayLengthTicks = num("dayLengthTicks", d.dayLengthTicks);
    d.daysPerSeason = num("daysPerSeason", d.daysPerSeason);
    if (j.contains("seasons") && j["seasons"].is_array()) {
        std::vector<std::string> names;
        for (const auto& s : j["seasons"]) {
            if (s.is_string()) names.push_back(s.get<std::string>());
        }
        d.seasons = std::move(names);
    }
    d.startTimePermille = num("startTimePermille", d.startTimePermille);
    if (j.contains("dayNight") && j["dayNight"].is_boolean()) d.dayNight = j["dayNight"].get<bool>();
    d.dawnStartPermille = num("dawnStartPermille", d.dawnStartPermille);
    d.dayStartPermille = num("dayStartPermille", d.dayStartPermille);
    d.duskStartPermille = num("duskStartPermille", d.duskStartPermille);
    d.nightStartPermille = num("nightStartPermille", d.nightStartPermille);
    d.nightLight = std::clamp(num("nightLight", d.nightLight), 0, 1000);
    c.present = d.dayLengthTicks > 0 && d.daysPerSeason > 0 && !d.seasons.empty();
    return c;
}

} // namespace morgana::world
