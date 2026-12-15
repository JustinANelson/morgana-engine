#pragma once

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace morgana::world {

/**
 * A game's calendar (`clock` in `game.json`), the same maths as the server's `WorldClock` / `ClockDefinition`
 * (core-domain `WorldClock.kt`): the client reads it from the server's world tick to show the day, season and time and to
 * light the world when the game turns `dayNight` on.
 */
struct GameClockDef {
    int dayLengthTicks = 1200;
    int daysPerSeason = 7;
    std::vector<std::string> seasons{"Spring", "Summer", "Autumn", "Winter"};
    int startTimePermille = 350;
    bool dayNight = false;
    int dawnStartPermille = 230;
    int dayStartPermille = 300;
    int duskStartPermille = 700;
    int nightStartPermille = 770;
    int nightLight = 150;
};

/** One moment on the calendar, as `ClockTime`. `day` counts from 0; `dayOfSeason` from 1. */
struct ClockTime {
    long long day = 0;
    int dayOfSeason = 1;
    int seasonIndex = 0;
    std::string seasonName;
    long long year = 0;
    int timeOfDayPermille = 0;
    std::string phase; // NIGHT, DAWN, DAY or DUSK
    int light = 1000;  // 0 (darkest) to 1000

    /** 24-hour text such as "07:30". */
    std::string clockText() const;
};

/** The `clock` section, or nullopt-like `present == false` when the game has none. */
struct GameClock {
    bool present = false;
    GameClockDef def;

    ClockTime at(long long tick) const;
};

/** Reads a `clock` object with the server's defaults for anything missing; an unusable section (no seasons, a zero day) reads as absent. */
GameClock parseGameClock(const nlohmann::json& clock);

} // namespace morgana::world
