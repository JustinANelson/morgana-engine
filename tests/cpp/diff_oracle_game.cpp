#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/game/GameDefinitionValidator.hpp"
#include "morgana/domain/game/GameSchedule.hpp"

#include <algorithm>
#include <vector>
#include "morgana/domain/game/GameTimeAndFarming.hpp"
#include "morgana/domain/game/GameVillagersAndStance.hpp"
#include "morgana/domain/onboarding/Onboarding.hpp"

#include <nlohmann/json.hpp>
#include <string>

using nlohmann::json;
using namespace morgana::domain;
using namespace morgana::domain::game;
using namespace morgana::domain::onboarding;

json runGameSlice5aOracle(const json& req) {
    json out = json::object();

    if (req.contains("clock")) {
        const auto& c = req["clock"];
        const auto def = schema::fromJson<ClockDefinition>(c.at("def"));
        WorldClock clock(def);
        json arr = json::array();
        for (const auto& tVal : c.at("ticks")) {
            const auto t = clock.at(tVal.get<int64_t>());
            arr.push_back(json{
                {"day", t.day},
                {"dayOfSeason", t.dayOfSeason},
                {"seasonIndex", t.seasonIndex},
                {"seasonName", t.seasonName},
                {"year", t.year},
                {"permille", t.timeOfDayPermille},
                {"phase", static_cast<int>(t.phase)},
                {"light", t.light},
                {"text", t.clockText()},
            });
        }
        out["clock"] = std::move(arr);
    }

    if (req.contains("weather")) {
        const auto& w = req["weather"];
        const auto zone = schema::fromJson<WeatherZone>(w.at("zone"));
        json arr = json::array();
        for (const auto& tVal : w.at("ticks")) {
            const auto now = WorldWeather::inZone(zone, tVal.get<int64_t>());
            std::string typeName;
            for (const auto& e : schema::EnumTraits<map::WeatherType>::entries()) {
                if (e.value == now.type) {
                    typeName = e.name;
                    break;
                }
            }
            arr.push_back(json{{"type", typeName}, {"intensity", now.intensity}});
        }
        out["weather"] = std::move(arr);
    }

    if (req.contains("crop")) {
        const auto& cr = req["crop"];
        const auto clockDef = schema::fromJson<ClockDefinition>(cr.at("clock"));
        const auto cropDef = schema::fromJson<CropDefinition>(cr.at("crop"));
        WorldClock clock(clockDef);
        auto data = CropGrowth::plant(cropDef, {}, 0, &clock);
        const auto s1 = CropGrowth::state(cropDef, data, 150);
        data = CropGrowth::water(&cropDef, data, 100, 200, &clock);
        const auto s2 = CropGrowth::state(cropDef, data, 160);
        const auto s3 = CropGrowth::state(cropDef, data, 400);
        out["crop"] = json{
            {"inSeason0", CropGrowth::inSeason(cropDef, 0, &clock)},
            {"inSeasonLate", CropGrowth::inSeason(cropDef, cr.at("lateTick").get<int64_t>(), &clock)},
            {"s1Stage", s1.stage},
            {"s1Ripe", s1.ripe},
            {"s2Stage", s2.stage},
            {"s2Watered", s2.wateredNow},
            {"s3Stage", s3.stage},
            {"s3Ripe", s3.ripe},
            {"s3Withered", s3.withered},
        };
    }

    if (req.contains("schedule")) {
        const auto& s = req["schedule"];
        const auto def = schema::fromJson<ScheduleDefinition>(s.at("def"));
        const int64_t after = UtcScheduleCalendar::parseIso(s.at("after").get<std::string>()).value();
        const int64_t upTo = UtcScheduleCalendar::parseIso(s.at("upTo").get<std::string>()).value();
        const auto occ = UtcScheduleCalendar::instance().occurrences(def, after, upTo);
        json arr = json::array();
        for (int64_t ms : occ) arr.push_back(UtcScheduleCalendar::formatIso(ms));
        out["schedule"] = std::move(arr);
    }

    if (req.contains("mastery")) {
        const auto& m = req["mastery"];
        const auto sm = schema::fromJson<SkillMasteryConfig>(m.at("skill"));
        json toNext = json::array();
        json bonus = json::array();
        for (int lv : {1, 2, 3, 5, 10}) {
            toNext.push_back(sm.toNext(lv));
            bonus.push_back(sm.bonusPermille(lv));
        }
        out["mastery"] = json{
            {"toNext", std::move(toNext)},
            {"bonus", std::move(bonus)},
            {"dmgProgress", sm.damageProgress(m.at("dmg").get<int>(), m.at("maxHp").get<int>(),
                                              m.at("pLv").get<int>(), m.at("tLv").get<int>())},
            {"gapPct", sm.levelGapPercent(m.at("pLv").get<int>(), m.at("tLv").get<int>())},
        };
    }

    if (req.contains("villager")) {
        const auto& v = req["villager"];
        const auto routine = schema::fromJson<NpcRoutine>(v.at("routine"));
        const auto villager = schema::fromJson<VillagerDefinition>(v.at("villager"));
        const auto stop = routine.stopAt(v.at("minute").get<int>());
        std::string tasteStr;
        const auto taste = villager.tasteOf(v.at("giftItemId").get<int>());
        for (const auto& e : schema::EnumTraits<GiftTaste>::entries()) {
            if (e.value == taste) tasteStr = e.name;
        }
        out["villager"] = json{
            {"stopMap", stop.has_value() ? stop->mapId : -1},
            {"taste", tasteStr},
        };
    }

    if (req.contains("onboarding")) {
        auto def = BlankGame::definition();
        def.onboarding = schema::fromJson<OnboardingConfig>(req["onboarding"].at("config"));
        entity::CharacterState ch;
        ch.level = req["onboarding"].at("level").get<int>();
        ch.vitals["hp"] = {req["onboarding"].at("hp").get<int>(), 100};
        const auto tips = OnboardingRules::tips(def);
        const auto raised = OnboardingRules::triggersFor(ch, def, {}, {});
        const auto nxt = OnboardingRules::next(ch, tips, raised, {});
        json ids = json::array();
        for (const auto& t : tips) ids.push_back(t.id);
        out["onboarding"] = json{
            {"tipIds", std::move(ids)},
            {"nextId", nxt.has_value() ? json(nxt->id) : json(nullptr)},
        };
    }

    return out;
}

json runGameSlice5bOracle(const json& req) {
    json results = json::array();
    for (const auto& defJson : req) {
        const auto def = schema::fromJson<GameDefinition>(defJson);
        const auto issues = GameDefinitionValidator::validate(def);
        std::vector<std::string> ptrs;
        ptrs.reserve(issues.size());
        for (const auto& issue : issues) ptrs.push_back(issue.pointer);
        std::sort(ptrs.begin(), ptrs.end());
        results.push_back(ptrs);
    }
    return results;
}
