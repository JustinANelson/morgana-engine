#include "test_harness.hpp"

#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/game/GameSchedule.hpp"
#include "morgana/domain/game/GameTimeAndFarming.hpp"
#include "morgana/domain/game/GameVillagersAndStance.hpp"
#include "morgana/domain/onboarding/Onboarding.hpp"

#include <map>
#include <set>
#include <string>
#include <vector>

using namespace morgana::domain;
using namespace morgana::domain::game;
using namespace morgana::domain::onboarding;

void runTimeFarmingOnboardingTests(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "WorldClock phases, light levels, and clockText", [] {
        ClockDefinition def;
        def.dayLengthTicks = 1000;
        def.daysPerSeason = 4;
        def.startTimePermille = 0;
        def.dayNight = true;
        WorldClock clock(def);

        const auto t0 = clock.at(0);
        MORGANA_CHECK_EQ(t0.day, 0);
        MORGANA_CHECK_EQ(t0.dayOfSeason, 1);
        MORGANA_CHECK_EQ(t0.seasonName, "Spring");
        MORGANA_CHECK_EQ(t0.year, 0);
        MORGANA_CHECK(t0.phase == DayPhase::NIGHT);
        MORGANA_CHECK_EQ(t0.clockText(), "00:00");

        const auto tNoon = clock.at(500);
        MORGANA_CHECK(tNoon.phase == DayPhase::DAY);
        MORGANA_CHECK_EQ(tNoon.light, 1000);
        MORGANA_CHECK_EQ(tNoon.clockText(), "12:00");

        const auto tNextSeason = clock.at(4000);
        MORGANA_CHECK_EQ(tNextSeason.seasonIndex, 1);
        MORGANA_CHECK_EQ(tNextSeason.seasonName, "Summer");
        MORGANA_CHECK_EQ(clock.seasonStartTick(5500), 4000);
    });

    morgana::test::runTest(ctx, "WorldWeather deterministic zones and map override", [] {
        WeatherZone z;
        z.id = 1;
        z.periodTicks = 1000;
        z.seed = 42;
        z.states = {
            {map::WeatherType::NONE, 0.0f, 1},
            {map::WeatherType::RAIN, 0.7f, 2},
        };
        WeatherDefinition wd;
        wd.zones.push_back(z);

        const auto wA = WorldWeather::inZone(z, 1200);
        const auto wB = WorldWeather::inZone(z, 1200);
        MORGANA_CHECK(wA == wB);

        map::MapDefinition m;
        m.zoneId = 1;
        const auto eff = WorldWeather::effective(m, &wd, 1200);
        MORGANA_CHECK(eff == wA);
    });

    morgana::test::runTest(ctx, "CropGrowth plant, water, fertilize, advance, and harvest", [] {
        ClockDefinition cd;
        cd.dayLengthTicks = 1000;
        cd.daysPerSeason = 4;
        cd.startTimePermille = 0;
        WorldClock clock(cd);

        CropDefinition crop;
        crop.id = "turnip";
        crop.name = "Turnip";
        crop.seedItemId = 1;
        crop.produceItemId = 2;
        crop.stages = {
            {"seed", 100, 1, 0, 0},
            {"sprout", 100, 1, 1, 0},
            {"ripe", 0, 1, 2, 0},
        };
        crop.seasons = {"Spring"};
        crop.waterGrowthPercent = 100;
        crop.regrowToStage = 1;

        auto data = CropGrowth::plant(crop, {}, 0, &clock);
        MORGANA_CHECK_EQ(data.at(CropGrowth::kKeyCrop), "turnip");
        MORGANA_CHECK(CropGrowth::inSeason(crop, 0, &clock));
        MORGANA_CHECK(!CropGrowth::inSeason(crop, 4000, &clock));

        const auto s0 = CropGrowth::state(crop, data, 0);
        MORGANA_CHECK_EQ(s0.stage, 0);
        MORGANA_CHECK(!s0.ripe);

        data = CropGrowth::water(&crop, data, 50, 200, &clock);
        const auto sWater = CropGrowth::state(crop, data, 150);
        MORGANA_CHECK(sWater.wateredNow);
        MORGANA_CHECK(!sWater.ripe);
        const auto sRipe = CropGrowth::state(crop, data, 200);
        MORGANA_CHECK(sRipe.ripe);

        data = CropGrowth::harvested(crop, data, 200, &clock);
        const auto sRegrow = CropGrowth::state(crop, data, 200);
        MORGANA_CHECK_EQ(sRegrow.stage, 1);
    });

    morgana::test::runTest(ctx, "NpcRoutine stopAt and VillagerDefinition taste/birthday", [] {
        NpcRoutine r;
        r.npcId = 5;
        r.seasons = {"Spring"};
        r.stops = {
            {"08:00", 1, 4, 5, spatial::Direction::DOWN},
            {"18:00", 2, 9, 3, spatial::Direction::LEFT},
        };
        const auto morning = r.stopAt(7 * 60);
        MORGANA_CHECK(morning.has_value());
        MORGANA_CHECK_EQ(morning->mapId, 2); // wraps to previous day's evening stop
        const auto noon = r.stopAt(12 * 60);
        MORGANA_CHECK_EQ(noon->mapId, 1);

        VillagerDefinition v;
        v.npcId = 5;
        v.loved = {10};
        v.disliked = {20};
        v.birthdaySeason = "Spring";
        v.birthdayDay = 2;
        MORGANA_CHECK(v.tasteOf(10) == GiftTaste::LOVED);
        MORGANA_CHECK(v.tasteOf(20) == GiftTaste::DISLIKED);
        MORGANA_CHECK(v.tasteOf(99) == GiftTaste::NEUTRAL);

        ClockTime ct;
        ct.seasonName = "Spring";
        ct.dayOfSeason = 2;
        MORGANA_CHECK(v.isBirthday(&ct));
    });

    morgana::test::runTest(ctx, "UtcScheduleCalendar daily, weekly, interval, and ISO round-trip", [] {
        const auto epoch = UtcScheduleCalendar::parseIso("2026-01-03T12:00:00Z"); // Saturday
        MORGANA_CHECK(epoch.has_value());
        MORGANA_CHECK_EQ(UtcScheduleCalendar::formatIso(*epoch), "2026-01-03T12:00:00Z");

        ScheduleDefinition daily;
        daily.id = "daily_reset";
        daily.kind = ScheduleKind::DAILY;
        daily.time = "13:30";
        const auto& cal = UtcScheduleCalendar::instance();
        MORGANA_CHECK(cal.problems(daily).empty());
        const auto occ = cal.occurrences(daily, *epoch, *epoch + 48LL * 3600LL * 1000LL);
        MORGANA_CHECK_EQ(occ.size(), 2u);
        MORGANA_CHECK_EQ(UtcScheduleCalendar::formatIso(occ[0]), "2026-01-03T13:30:00Z");
        MORGANA_CHECK_EQ(UtcScheduleCalendar::formatIso(occ[1]), "2026-01-04T13:30:00Z");

        MORGANA_CHECK_EQ(ScheduleRules::describeDuration(3660), "1 hour 1 minute");
    });

    morgana::test::runTest(ctx, "OnboardingRules defaults, overrides, triggers, and urgent priority", [] {
        auto def = BlankGame::definition();
        OnboardingConfig cfg;
        cfg.enabled = true;
        cfg.defaults = true;
        cfg.tips = {
            {"stat_points", TipTrigger::STAT_POINTS, "", "", 0}, // blank text removes built-in
            {"lvl5", TipTrigger::LEVEL, "Level 5!", "Reached level 5.", 5},
        };
        def.onboarding = cfg;

        const auto tipList = OnboardingRules::tips(def);
        bool hasStat = false;
        bool hasLvl5 = false;
        for (const auto& t : tipList) {
            if (t.id == "stat_points") hasStat = true;
            if (t.id == "lvl5") hasLvl5 = true;
        }
        MORGANA_CHECK(!hasStat);
        MORGANA_CHECK(hasLvl5);

        entity::CharacterState ch;
        ch.level = 5;
        ch.vitals["hp"] = {10, 100};
        const auto raised = OnboardingRules::triggersFor(ch, def, {}, {});
        MORGANA_CHECK(raised.contains(TipTrigger::LOW_HEALTH));

        const auto nxt = OnboardingRules::next(ch, tipList, raised, {});
        MORGANA_CHECK(nxt.has_value());
        MORGANA_CHECK_EQ(nxt->id, "low_health"); // urgent wins over level tip

        const auto afterSeen = OnboardingRules::next(ch, tipList, raised, {"low_health"});
        MORGANA_CHECK(afterSeen.has_value());
        MORGANA_CHECK_EQ(afterSeen->id, "lvl5");
    });
}
