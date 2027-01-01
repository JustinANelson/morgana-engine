#pragma once

#include "morgana/domain/SchemaReflect.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace morgana::domain::game {

enum class ScheduleKind { DAILY, WEEKLY, INTERVAL, ONCE };

struct ScheduleDefinition {
    static constexpr const char* kDefaultWarningMessage = "{name} begins in {remaining}.";
    static constexpr const char* kDefaultFireMessage = "{name} begins now.";
    static constexpr const char* kDefaultMessageColor = "#FACC15";
    static constexpr int kDefaultLateGraceSeconds = 120;
    static constexpr int kMaxSchedules = 64;
    static constexpr int kMaxWarnings = 8;
    static constexpr int kMaxWarningSeconds = 2'592'000;
    static constexpr int kMaxLateGraceSeconds = 604'800;
    static constexpr int64_t kMaxIntervalSeconds = 31'536'000;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.ScheduleDefinition"; }

    std::string id;
    std::string name;
    ScheduleKind kind = ScheduleKind::WEEKLY;
    std::string timezone = "UTC";
    std::string dayOfWeek = "SATURDAY";
    std::string time = "00:00";
    int64_t intervalSeconds = 0;
    std::string at;
    std::vector<int> warningsSeconds;
    std::string warningMessage = kDefaultWarningMessage;
    std::string fireMessage = kDefaultFireMessage;
    std::string messageColorHex = kDefaultMessageColor;
    int lateGraceSeconds = kDefaultLateGraceSeconds;
    bool enabled = true;

    std::string displayName() const { return name.empty() ? id : name; }
    static bool isValidId(std::string_view id) noexcept;

    bool operator==(const ScheduleDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &ScheduleDefinition::id),
            schema::field("name", &ScheduleDefinition::name),
            schema::field("kind", &ScheduleDefinition::kind),
            schema::field("timezone", &ScheduleDefinition::timezone),
            schema::field("dayOfWeek", &ScheduleDefinition::dayOfWeek),
            schema::field("time", &ScheduleDefinition::time),
            schema::field("intervalSeconds", &ScheduleDefinition::intervalSeconds),
            schema::field("at", &ScheduleDefinition::at),
            schema::field("warningsSeconds", &ScheduleDefinition::warningsSeconds),
            schema::field("warningMessage", &ScheduleDefinition::warningMessage),
            schema::field("fireMessage", &ScheduleDefinition::fireMessage),
            schema::field("messageColorHex", &ScheduleDefinition::messageColorHex),
            schema::field("lateGraceSeconds", &ScheduleDefinition::lateGraceSeconds),
            schema::field("enabled", &ScheduleDefinition::enabled)
        );
    }
};

struct ScheduledOneShot {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.ScheduledOneShot"; }
    ScheduleDefinition def;
    std::map<std::string, std::string> data;
    bool operator==(const ScheduledOneShot&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("def", &ScheduledOneShot::def), schema::field("data", &ScheduledOneShot::data));
    }
};

struct ScheduleRules {
    static constexpr int kMaxOccurrences = 10'000;
    static std::optional<int64_t> parseTimeOfDayMillis(std::string_view text);
    static std::optional<int> parseDayOfWeekIndex(std::string_view text);
    static std::vector<std::pair<std::string, std::string>> structureProblems(const ScheduleDefinition& def);
    static std::string describeDuration(int64_t seconds);
};

class ScheduleCalendar {
public:
    virtual ~ScheduleCalendar() = default;
    virtual std::vector<std::pair<std::string, std::string>> problems(const ScheduleDefinition& def) const = 0;
    virtual std::vector<int64_t> occurrences(const ScheduleDefinition& def, int64_t afterMillis, int64_t upToMillis) const = 0;
    virtual std::string describeLocal(const ScheduleDefinition& def, int64_t millis) const = 0;
    std::optional<int64_t> next(const ScheduleDefinition& def, int64_t afterMillis, int horizonDays = 400) const;
};

class UtcScheduleCalendar final : public ScheduleCalendar {
public:
    static const UtcScheduleCalendar& instance() noexcept;
    static std::string formatIso(int64_t millis);
    static std::optional<int64_t> parseIso(std::string_view text);

    std::vector<std::pair<std::string, std::string>> problems(const ScheduleDefinition& def) const override;
    std::vector<int64_t> occurrences(const ScheduleDefinition& def, int64_t afterMillis, int64_t upToMillis) const override;
    std::string describeLocal(const ScheduleDefinition& def, int64_t millis) const override;
};

} // namespace morgana::domain::game

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::game::ScheduleKind> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.game.ScheduleKind"; }
    struct Entry { const char* name; morgana::domain::game::ScheduleKind value; };
    static constexpr std::array<Entry, 4> entries() noexcept {
        using K = morgana::domain::game::ScheduleKind;
        return {{{"DAILY", K::DAILY}, {"WEEKLY", K::WEEKLY}, {"INTERVAL", K::INTERVAL}, {"ONCE", K::ONCE}}};
    }
};

} // namespace morgana::domain::schema
