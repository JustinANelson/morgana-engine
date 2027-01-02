#pragma once

#include "morgana/domain/replay/ReplayModels.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace morgana::domain::replay {

struct ReplayFieldDiff {
    std::string section;
    std::string expected;
    std::string actual;
};

struct ReplayDiffReport {
    bool ok = false;
    bool contentMatches = false;
    std::optional<int64_t> firstDivergentTick;
    std::optional<std::string> inputAtDivergence;
    std::optional<std::string> expectedHash;
    std::optional<std::string> actualHash;
    std::vector<ReplayFieldDiff> fieldDiffs;
};

struct ReplayDiff {
    static std::vector<ReplayFieldDiff> diffCanonicalStates(
        std::string_view expectedCanonical,
        std::string_view actualCanonical
    );
    static ReplayDiffReport compare(
        sim::WorldSimulation& simA,
        sim::WorldSimulation& simB,
        const ReplayLog& log
    );
    static ReplayDiffReport compareLogs(
        const ReplayLog& logA,
        const ReplayLog& logB,
        const std::function<sim::WorldSimulation()>& simFactory
    );
    static ReplayDiffReport verifyAgainstCheckpoints(
        const std::function<sim::WorldSimulation()>& simFactory,
        const ReplayLog& log
    );
};

} // namespace morgana::domain::replay
