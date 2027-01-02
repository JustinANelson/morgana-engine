#include "morgana/persistence/SystemScheduleCalendar.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>

namespace morgana::persistence {

namespace {

using namespace std::chrono;
using domain::game::ScheduleDefinition;
using domain::game::ScheduleKind;
using domain::game::ScheduleRules;
using domain::game::UtcScheduleCalendar;

const time_zone* locateZoneSafe(std::string_view name) {
    if (name.empty()) return nullptr;
    try {
        return locate_zone(name);
    } catch (...) {
        return nullptr;
    }
}

int64_t floorDiv(int64_t a, int64_t b) noexcept {
    int64_t q = a / b;
    int64_t r = a % b;
    if (r != 0 && ((r < 0) != (b < 0))) --q;
    return q;
}

bool parseDigits(std::string_view s, int& out) noexcept {
    if (s.empty()) return false;
    int v = 0;
    const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec != std::errc{} || ptr != s.data() + s.size()) return false;
    out = v;
    return true;
}

// Resolves local_time in zone using Java ZonedDateTime.of() rules:
// - nonexistent (spring forward): shift forward by gap duration
// - ambiguous (fall back): choose earliest offset
int64_t resolveLocalToEpochMillis(local_time<milliseconds> lt, const time_zone* zone) {
    const local_info info = zone->get_info(lt);
    if (info.result == local_info::unique) {
        return duration_cast<milliseconds>((lt - info.first.offset).time_since_epoch()).count();
    }
    if (info.result == local_info::ambiguous) {
        return duration_cast<milliseconds>((lt - info.first.offset).time_since_epoch()).count();
    }
    // nonexistent: advance by gap (second.offset - first.offset), then subtract second.offset => lt - first.offset
    return duration_cast<milliseconds>((lt - info.first.offset).time_since_epoch()).count();
}

std::optional<int64_t> parseInstantInZone(std::string_view text, const time_zone* zone) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.remove_suffix(1);
    if (text.empty()) return std::nullopt;

    // Try ISO with explicit offset / 'Z' first via UtcScheduleCalendar::parseIso.
    if (text.back() == 'Z' || text.back() == 'z') {
        return UtcScheduleCalendar::parseIso(text);
    }
    const size_t tPos = text.find('T');
    if (tPos == std::string_view::npos || tPos != 10) return std::nullopt;
    const std::string_view timeAndOff = text.substr(tPos + 1);
    const size_t plusPos = timeAndOff.find('+');
    const size_t minusPos = timeAndOff.find('-');
    if (plusPos != std::string_view::npos || minusPos != std::string_view::npos) {
        return UtcScheduleCalendar::parseIso(text);
    }

    // Parse LocalDateTime YYYY-MM-DDTHH:MM[:SS[.mmm]]
    int y = 0, mo = 0, d = 0, h = 0, mi = 0, sec = 0, ms = 0;
    if (text[4] != '-' || text[7] != '-') return std::nullopt;
    if (!parseDigits(text.substr(0, 4), y) ||
        !parseDigits(text.substr(5, 2), mo) ||
        !parseDigits(text.substr(8, 2), d)) return std::nullopt;
    year_month_day ymd{year{y}, month{static_cast<unsigned>(mo)}, day{static_cast<unsigned>(d)}};
    if (!ymd.ok()) return std::nullopt;

    if (timeAndOff.size() < 5 || timeAndOff[2] != ':') return std::nullopt;
    if (!parseDigits(timeAndOff.substr(0, 2), h) ||
        !parseDigits(timeAndOff.substr(3, 2), mi)) return std::nullopt;
    if (timeAndOff.size() > 5) {
        if (timeAndOff[5] != ':' || timeAndOff.size() < 8) return std::nullopt;
        if (!parseDigits(timeAndOff.substr(6, 2), sec)) return std::nullopt;
        if (timeAndOff.size() > 8) {
            if (timeAndOff[8] != '.') return std::nullopt;
            std::string_view frac = timeAndOff.substr(9);
            if (frac.empty() || frac.size() > 9) return std::nullopt;
            int mult = 100;
            for (size_t i = 0; i < frac.size(); ++i) {
                if (frac[i] < '0' || frac[i] > '9') return std::nullopt;
                if (i < 3) { ms += (frac[i] - '0') * mult; mult /= 10; }
            }
        }
    }
    if (h < 0 || h > 23 || mi < 0 || mi > 59 || sec < 0 || sec > 59) return std::nullopt;
    const local_days ld = local_days{ymd};
    const local_time<milliseconds> lt = ld + hours{h} + minutes{mi} + seconds{sec} + milliseconds{ms};
    return resolveLocalToEpochMillis(lt, zone);
}

int isoDayOfWeekIndex(sys_days sd) noexcept {
    // std::chrono::weekday: Sun=0..Sat=6; Kotlin DayOfWeek.of(it+1): Mon=0..Sun=6
    const unsigned c = weekday{sd}.c_encoding();
    return (c == 0) ? 6 : static_cast<int>(c - 1);
}

} // namespace

const SystemScheduleCalendar& SystemScheduleCalendar::instance() noexcept {
    static const SystemScheduleCalendar inst{};
    return inst;
}

std::vector<std::pair<std::string, std::string>> SystemScheduleCalendar::problems(const ScheduleDefinition& def) const {
    std::vector<std::pair<std::string, std::string>> out;
    const time_zone* zone = locateZoneSafe(def.timezone);
    if (!zone) {
        out.emplace_back("timezone", "'" + def.timezone + "' is not a time-zone id (try UTC or America/New_York)");
    } else {
        const bool needsAt = def.kind == ScheduleKind::ONCE || (def.kind == ScheduleKind::INTERVAL && !def.at.empty());
        if (needsAt && !parseInstantInZone(def.at, zone).has_value()) {
            out.emplace_back("at", "must be an ISO date-time such as 2026-12-05T10:00");
        }
    }
    return out;
}

std::vector<int64_t> SystemScheduleCalendar::occurrences(
    const ScheduleDefinition& def,
    int64_t afterMillis,
    int64_t upToMillis
) const {
    if (upToMillis <= afterMillis || !ScheduleRules::structureProblems(def).empty() || !problems(def).empty()) {
        return {};
    }
    const time_zone* zone = locateZoneSafe(def.timezone);
    if (!zone) return {};

    if (def.kind == ScheduleKind::ONCE) {
        auto t = parseInstantInZone(def.at, zone);
        if (t.has_value() && *t > afterMillis && *t <= upToMillis) return {*t};
        return {};
    }

    if (def.kind == ScheduleKind::INTERVAL) {
        const int64_t interval = def.intervalSeconds * 1000LL;
        int64_t anchor = 0;
        if (!def.at.empty()) {
            auto a = parseInstantInZone(def.at, zone);
            if (!a.has_value()) return {};
            anchor = *a;
        }
        const int64_t first = (afterMillis < anchor) ? 0LL : (floorDiv(afterMillis - anchor, interval) + 1);
        std::vector<int64_t> out;
        for (int64_t k = first; static_cast<int>(out.size()) < ScheduleRules::kMaxOccurrences; ++k) {
            const int64_t t = anchor + k * interval;
            if (t > upToMillis) break;
            out.push_back(t);
        }
        return out;
    }

    const auto tod = ScheduleRules::parseTimeOfDayMillis(def.time);
    if (!tod.has_value()) return {};
    std::optional<int> targetDow;
    if (def.kind == ScheduleKind::WEEKLY) {
        targetDow = ScheduleRules::parseDayOfWeekIndex(def.dayOfWeek);
        if (!targetDow.has_value()) return {};
    }

    const sys_time<milliseconds> afterTp{milliseconds{afterMillis}};
    const sys_time<milliseconds> upToTp{milliseconds{upToMillis}};
    const local_days startDay = floor<days>(zone->to_local(afterTp)) - days{1};
    const local_days endDay = floor<days>(zone->to_local(upToTp)) + days{1};

    std::vector<int64_t> out;
    for (local_days d = startDay; d <= endDay && static_cast<int>(out.size()) < ScheduleRules::kMaxOccurrences; d += days{1}) {
        const sys_days sd{d.time_since_epoch()};
        if (targetDow.has_value() && isoDayOfWeekIndex(sd) != *targetDow) continue;
        const local_time<milliseconds> lt = d + milliseconds{*tod};
        const int64_t t = resolveLocalToEpochMillis(lt, zone);
        if (t > afterMillis && t <= upToMillis) {
            out.push_back(t);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::string SystemScheduleCalendar::describeLocal(const ScheduleDefinition& def, int64_t millis) const {
    static constexpr std::array<const char*, 7> kDay = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    static constexpr std::array<const char*, 12> kMon = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    const time_zone* zone = locateZoneSafe(def.timezone);
    if (!zone) zone = locateZoneSafe("UTC");
    const sys_time<milliseconds> tp{milliseconds{millis}};
    const sys_info info = zone->get_info(tp);
    const local_time<milliseconds> lt = zone->to_local(tp);
    const local_days ld = floor<days>(lt);
    const year_month_day ymd{sys_days{ld.time_since_epoch()}};
    const hh_mm_ss<milliseconds> hms{lt - ld};
    const unsigned wd = weekday{sys_days{ld.time_since_epoch()}}.c_encoding();
    char buf[128];
    std::snprintf(buf, sizeof(buf), "%s %u %s %04d %02d:%02d %s",
                  kDay[wd % 7],
                  static_cast<unsigned>(ymd.day()),
                  kMon[(static_cast<unsigned>(ymd.month()) - 1) % 12],
                  static_cast<int>(ymd.year()),
                  static_cast<int>(hms.hours().count()),
                  static_cast<int>(hms.minutes().count()),
                  info.abbrev.c_str());
    return std::string(buf);
}

} // namespace morgana::persistence
