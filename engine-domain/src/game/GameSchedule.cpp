#include "morgana/domain/game/GameSchedule.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <set>
#include <sstream>

namespace morgana::domain::game {

namespace {

constexpr int64_t kDayMs = 86'400'000LL;
constexpr std::array<const char*, 7> kDaysOfWeek = {
    "MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY", "SUNDAY"
};
constexpr std::array<const char*, 12> kMonths = {
    "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
};
constexpr std::array<const char*, 7> kWeekdays = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};

int64_t floorDiv(int64_t a, int64_t b) noexcept {
    int64_t q = a / b;
    int64_t r = a % b;
    if (r != 0 && ((r < 0) != (b < 0))) --q;
    return q;
}

int64_t floorMod(int64_t a, int64_t b) noexcept {
    int64_t r = a % b;
    if (r != 0 && ((r < 0) != (b < 0))) r += b;
    return r;
}

int64_t daysFromCivil(int year, int month, int day) noexcept {
    const int y = (month <= 2) ? (year - 1) : year;
    const int64_t era = floorDiv(y, 400);
    const int64_t yoe = y - era * 400;
    const int64_t mp = (month + 9) % 12;
    const int64_t doy = (153 * mp + 2) / 5 + day - 1;
    const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146'097LL + doe - 719'468LL;
}

std::tuple<int, int, int> civilFromDays(int64_t days) noexcept {
    const int64_t z = days + 719'468LL;
    const int64_t era = floorDiv(z, 146'097LL);
    const int doe = static_cast<int>(z - era * 146'097LL);
    const int yoe = (doe - doe / 1460 + doe / 36'524 - doe / 146'096) / 365;
    const int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int mp = (5 * doy + 2) / 153;
    const int d = doy - (153 * mp + 2) / 5 + 1;
    const int m = (mp < 10) ? (mp + 3) : (mp - 9);
    const int y = static_cast<int>(yoe + era * 400) + ((m <= 2) ? 1 : 0);
    return {y, m, d};
}

int weekdayIndex(int64_t days) noexcept {
    return static_cast<int>(floorMod(days + 3, 7));
}

std::string_view trimSv(std::string_view sv) noexcept {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1);
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1);
    return sv;
}

std::string toUpperAscii(std::string_view sv) {
    std::string out(sv);
    for (char& ch : out) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return out;
}

bool parseDigits(std::string_view sv, int& out) noexcept {
    if (sv.empty()) return false;
    for (char ch : sv) if (!std::isdigit(static_cast<unsigned char>(ch))) return false;
    const auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), out);
    return ec == std::errc{} && ptr == sv.data() + sv.size();
}

bool isHexColor6(std::string_view s) noexcept {
    if (s.size() != 7 || s[0] != '#') return false;
    for (size_t i = 1; i < 7; ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}

bool isZoneSyntax(std::string_view s) noexcept {
    if (s.empty() || s.size() > 64) return false;
    for (char ch : s) {
        const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                        (ch >= '0' && ch <= '9') || ch == '_' || ch == '+' || ch == ':' || ch == '/' || ch == '-';
        if (!ok) return false;
    }
    return true;
}

bool isUtcName(std::string_view zone) {
    const std::string u = toUpperAscii(trimSv(zone));
    return u == "UTC" || u == "Z" || u == "GMT" || u == "ETC/UTC" || u == "ETC/GMT";
}

std::string twoDigits(int n) {
    std::string s(2, '0');
    s[0] = static_cast<char>('0' + (n / 10) % 10);
    s[1] = static_cast<char>('0' + n % 10);
    return s;
}

std::string fourDigits(int n) {
    std::string s = std::to_string(n);
    while (s.size() < 4) s.insert(s.begin(), '0');
    return s;
}

} // namespace

bool ScheduleDefinition::isValidId(std::string_view id) noexcept {
    if (id.empty() || id.size() > 40) return false;
    for (char ch : id) {
        const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-';
        if (!ok) return false;
    }
    return true;
}

std::optional<int64_t> ScheduleRules::parseTimeOfDayMillis(std::string_view text) {
    const auto s = trimSv(text);
    const size_t c1 = s.find(':');
    if (c1 == std::string_view::npos || c1 < 1 || c1 > 2) return std::nullopt;
    const size_t c2 = s.find(':', c1 + 1);
    int h = 0, min = 0, sec = 0;
    if (!parseDigits(s.substr(0, c1), h)) return std::nullopt;
    if (c2 == std::string_view::npos) {
        if (s.size() - c1 - 1 != 2 || !parseDigits(s.substr(c1 + 1), min)) return std::nullopt;
    } else {
        if (c2 - c1 - 1 != 2 || s.size() - c2 - 1 != 2) return std::nullopt;
        if (!parseDigits(s.substr(c1 + 1, 2), min) || !parseDigits(s.substr(c2 + 1, 2), sec)) return std::nullopt;
    }
    if (h < 0 || h > 23 || min < 0 || min > 59 || sec < 0 || sec > 59) return std::nullopt;
    return (static_cast<int64_t>(h) * 3600LL + static_cast<int64_t>(min) * 60LL + static_cast<int64_t>(sec)) * 1000LL;
}

std::optional<int> ScheduleRules::parseDayOfWeekIndex(std::string_view text) {
    const std::string u = toUpperAscii(trimSv(text));
    for (size_t i = 0; i < kDaysOfWeek.size(); ++i) {
        if (u == kDaysOfWeek[i]) return static_cast<int>(i);
    }
    return std::nullopt;
}

std::vector<std::pair<std::string, std::string>> ScheduleRules::structureProblems(const ScheduleDefinition& def) {
    std::vector<std::pair<std::string, std::string>> out;
    if (!ScheduleDefinition::isValidId(def.id)) out.emplace_back("id", "invalid schedule id");
    if (def.name.size() > 60) out.emplace_back("name", "must be at most 60 characters");
    if (!isZoneSyntax(def.timezone)) out.emplace_back("timezone", "invalid time-zone id");
    switch (def.kind) {
        case ScheduleKind::DAILY:
            if (!parseTimeOfDayMillis(def.time).has_value()) out.emplace_back("time", "must be HH:mm[:ss]");
            break;
        case ScheduleKind::WEEKLY:
            if (!parseTimeOfDayMillis(def.time).has_value()) out.emplace_back("time", "must be HH:mm[:ss]");
            if (!parseDayOfWeekIndex(def.dayOfWeek).has_value()) out.emplace_back("dayOfWeek", "must be MONDAY to SUNDAY");
            break;
        case ScheduleKind::INTERVAL:
            if (def.intervalSeconds < 1 || def.intervalSeconds > ScheduleDefinition::kMaxIntervalSeconds) {
                out.emplace_back("intervalSeconds", "out of range");
            }
            break;
        case ScheduleKind::ONCE:
            if (trimSv(def.at).empty()) out.emplace_back("at", "is required for ONCE schedules");
            break;
    }
    if (static_cast<int>(def.warningsSeconds.size()) > ScheduleDefinition::kMaxWarnings) {
        out.emplace_back("warningsSeconds", "too many warnings");
    }
    std::set<int> uniq;
    for (int w : def.warningsSeconds) {
        if (w < 1 || w > ScheduleDefinition::kMaxWarningSeconds) out.emplace_back("warningsSeconds", "warning out of range");
        uniq.insert(w);
    }
    if (uniq.size() != def.warningsSeconds.size()) out.emplace_back("warningsSeconds", "duplicate warnings");
    if (def.lateGraceSeconds < 0 || def.lateGraceSeconds > ScheduleDefinition::kMaxLateGraceSeconds) {
        out.emplace_back("lateGraceSeconds", "out of range");
    }
    if (def.warningMessage.size() > 200) out.emplace_back("warningMessage", "too long");
    if (def.fireMessage.size() > 200) out.emplace_back("fireMessage", "too long");
    if (!isHexColor6(def.messageColorHex)) out.emplace_back("messageColorHex", "must be #rrggbb");
    return out;
}

std::string ScheduleRules::describeDuration(int64_t seconds) {
    if (seconds <= 0) return "0 seconds";
    const int64_t d = seconds / 86'400;
    const int64_t h = (seconds % 86'400) / 3600;
    const int64_t m = (seconds % 3600) / 60;
    const int64_t s = seconds % 60;
    std::vector<std::string> parts;
    auto add = [&](int64_t n, const char* unit) {
        if (n > 0) parts.push_back(std::to_string(n) + " " + unit + (n == 1 ? "" : "s"));
    };
    add(d, "day");
    add(h, "hour");
    add(m, "minute");
    add(s, "second");
    if (parts.size() == 1) return parts[0];
    return parts[0] + " " + parts[1];
}

std::optional<int64_t> ScheduleCalendar::next(const ScheduleDefinition& def, int64_t afterMillis, int horizonDays) const {
    int64_t from = afterMillis;
    const int64_t step = 40LL * kDayMs;
    const int64_t limit = afterMillis + static_cast<int64_t>(horizonDays) * kDayMs;
    while (from < limit) {
        const int64_t to = std::min(from + step, limit);
        const auto occ = occurrences(def, from, to);
        if (!occ.empty()) return occ.front();
        from = to;
    }
    return std::nullopt;
}

const UtcScheduleCalendar& UtcScheduleCalendar::instance() noexcept {
    static const UtcScheduleCalendar kInst{};
    return kInst;
}

std::string UtcScheduleCalendar::formatIso(int64_t millis) {
    const int64_t seconds = floorDiv(millis, 1000);
    const int64_t days = floorDiv(seconds, 86'400);
    const int secOfDay = static_cast<int>(floorMod(seconds, 86'400));
    const auto [y, m, d] = civilFromDays(days);
    return fourDigits(y) + "-" + twoDigits(m) + "-" + twoDigits(d) + "T" +
           twoDigits(secOfDay / 3600) + ":" + twoDigits((secOfDay % 3600) / 60) + ":" + twoDigits(secOfDay % 60) + "Z";
}

std::optional<int64_t> UtcScheduleCalendar::parseIso(std::string_view text) {
    const auto s = trimSv(text);
    if (s.size() < 16 || s[4] != '-' || s[7] != '-' || s[10] != 'T' || s[13] != ':') return std::nullopt;
    int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
    if (!parseDigits(s.substr(0, 4), year) || !parseDigits(s.substr(5, 2), month) ||
        !parseDigits(s.substr(8, 2), day) || !parseDigits(s.substr(11, 2), hour) ||
        !parseDigits(s.substr(14, 2), minute)) {
        return std::nullopt;
    }
    size_t pos = 16;
    if (pos < s.size() && s[pos] == ':') {
        if (pos + 3 > s.size() || !parseDigits(s.substr(pos + 1, 2), second)) return std::nullopt;
        pos += 3;
    }
    int64_t offsetSec = 0;
    if (pos < s.size()) {
        const auto tz = s.substr(pos);
        if (tz == "Z") {
            offsetSec = 0;
        } else if (tz.size() == 6 && (tz[0] == '+' || tz[0] == '-') && tz[3] == ':') {
            int oh = 0, om = 0;
            if (!parseDigits(tz.substr(1, 2), oh) || !parseDigits(tz.substr(4, 2), om)) return std::nullopt;
            const int sign = (tz[0] == '-') ? -1 : 1;
            offsetSec = static_cast<int64_t>(oh * 3600 + om * 60) * sign;
        } else {
            return std::nullopt;
        }
    }
    if (month < 1 || month > 12 || day < 1 || day > 31 || hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 59) {
        return std::nullopt;
    }
    const int64_t days = daysFromCivil(year, month, day);
    const auto [ry, rm, rd] = civilFromDays(days);
    (void)ry;
    if (rm != month || rd != day) return std::nullopt;
    int64_t millis = (days * 86'400LL + hour * 3600LL + minute * 60LL + second) * 1000LL;
    millis -= offsetSec * 1000LL;
    return millis;
}

std::vector<std::pair<std::string, std::string>> UtcScheduleCalendar::problems(const ScheduleDefinition& def) const {
    std::vector<std::pair<std::string, std::string>> out;
    if (!isUtcName(def.timezone)) out.emplace_back("timezone", "non-UTC timezone needs server calendar");
    const bool needsAt = (def.kind == ScheduleKind::ONCE) || (def.kind == ScheduleKind::INTERVAL && !trimSv(def.at).empty());
    if (needsAt && !parseIso(def.at).has_value()) out.emplace_back("at", "must be an ISO date-time");
    return out;
}

std::vector<int64_t> UtcScheduleCalendar::occurrences(const ScheduleDefinition& def, int64_t afterMillis, int64_t upToMillis) const {
    if (upToMillis <= afterMillis || !ScheduleRules::structureProblems(def).empty() || !problems(def).empty()) return {};
    std::vector<int64_t> out;
    if (def.kind == ScheduleKind::ONCE) {
        const auto t = parseIso(def.at);
        if (t.has_value() && *t > afterMillis && *t <= upToMillis) out.push_back(*t);
        return out;
    }
    if (def.kind == ScheduleKind::INTERVAL) {
        const int64_t step = def.intervalSeconds * 1000LL;
        int64_t anchor = 0;
        if (!trimSv(def.at).empty()) {
            const auto a = parseIso(def.at);
            if (!a.has_value()) return {};
            anchor = *a;
        }
        int64_t k = (afterMillis < anchor) ? 0 : (floorDiv(afterMillis - anchor, step) + 1);
        while (static_cast<int>(out.size()) < ScheduleRules::kMaxOccurrences) {
            const int64_t t = anchor + k * step;
            if (t > upToMillis) break;
            out.push_back(t);
            ++k;
        }
        return out;
    }
    const auto tod = ScheduleRules::parseTimeOfDayMillis(def.time);
    if (!tod.has_value()) return {};
    const std::optional<int> weekday = (def.kind == ScheduleKind::WEEKLY) ? ScheduleRules::parseDayOfWeekIndex(def.dayOfWeek) : std::nullopt;
    int64_t day = floorDiv(afterMillis, kDayMs) - 1;
    const int64_t last = floorDiv(upToMillis, kDayMs) + 1;
    while (day <= last && static_cast<int>(out.size()) < ScheduleRules::kMaxOccurrences) {
        if (!weekday.has_value() || weekdayIndex(day) == *weekday) {
            const int64_t t = day * kDayMs + *tod;
            if (t > afterMillis && t <= upToMillis) out.push_back(t);
        }
        ++day;
    }
    return out;
}

std::string UtcScheduleCalendar::describeLocal(const ScheduleDefinition& /*def*/, int64_t millis) const {
    const int64_t days = floorDiv(millis, kDayMs);
    const int minutes = static_cast<int>(floorMod(millis, kDayMs) / 60'000LL);
    const auto [y, m, d] = civilFromDays(days);
    return std::string(kWeekdays[static_cast<size_t>(weekdayIndex(days))]) + " " + std::to_string(d) + " " +
           kMonths[static_cast<size_t>(m - 1)] + " " + std::to_string(y) + " " +
           twoDigits(minutes / 60) + ":" + twoDigits(minutes % 60) + " UTC";
}

} // namespace morgana::domain::game
