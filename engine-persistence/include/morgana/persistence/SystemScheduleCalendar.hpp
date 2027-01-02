#pragma once

#include "morgana/domain/game/GameSchedule.hpp"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace morgana::persistence {

// Exact port of server-persistence/.../JavaTimeScheduleCalendar.kt using C++20 <chrono> tzdb.
// Agrees exactly with UtcScheduleCalendar for UTC and resolves DST spring-forward/fall-back
// using the same wall-clock rules as java.time.ZonedDateTime.of(date, time, zone).
class SystemScheduleCalendar final : public domain::game::ScheduleCalendar {
public:
    static const SystemScheduleCalendar& instance() noexcept;

    std::vector<std::pair<std::string, std::string>> problems(
        const domain::game::ScheduleDefinition& def
    ) const override;

    std::vector<int64_t> occurrences(
        const domain::game::ScheduleDefinition& def,
        int64_t afterMillis,
        int64_t upToMillis
    ) const override;

    std::string describeLocal(
        const domain::game::ScheduleDefinition& def,
        int64_t millis
    ) const override;
};

} // namespace morgana::persistence
