#include "world/GameClock.hpp"

#include "morgana/domain/game/GameTimeAndFarming.hpp"

#include <algorithm>

namespace morgana::world {

namespace {

const char* phaseName(domain::game::DayPhase p) noexcept {
    switch (p) {
        case domain::game::DayPhase::NIGHT: return "NIGHT";
        case domain::game::DayPhase::DAWN: return "DAWN";
        case domain::game::DayPhase::DAY: return "DAY";
        case domain::game::DayPhase::DUSK: return "DUSK";
    }
    return "NIGHT";
}

} // namespace

std::string ClockTime::clockText() const {
    domain::game::ClockTime dt;
    dt.timeOfDayPermille = timeOfDayPermille;
    return dt.clockText();
}

ClockTime GameClock::at(long long tick) const {
    domain::game::ClockDefinition cd;
    cd.dayLengthTicks = def.dayLengthTicks;
    cd.daysPerSeason = def.daysPerSeason;
    cd.seasons = def.seasons;
    cd.startTimePermille = def.startTimePermille;
    cd.dayNight = def.dayNight;
    cd.dawnStartPermille = def.dawnStartPermille;
    cd.dayStartPermille = def.dayStartPermille;
    cd.duskStartPermille = def.duskStartPermille;
    cd.nightStartPermille = def.nightStartPermille;
    cd.nightLight = def.nightLight;

    const domain::game::WorldClock wc(std::move(cd));
    const auto dt = wc.at(static_cast<int64_t>(tick));

    ClockTime t;
    t.day = static_cast<long long>(dt.day);
    t.dayOfSeason = dt.dayOfSeason;
    t.seasonIndex = dt.seasonIndex;
    t.seasonName = dt.seasonName;
    t.year = static_cast<long long>(dt.year);
    t.timeOfDayPermille = dt.timeOfDayPermille;
    t.phase = phaseName(dt.phase);
    t.light = dt.light;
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
