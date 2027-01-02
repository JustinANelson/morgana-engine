#pragma once

#include "morgana/domain/replay/ReplayModels.hpp"
#include "morgana/domain/sim/WorldEvents.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"

#include <cstdint>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::domain::replay {

// Applies a single recorded SimInput to sim.
std::vector<sim::WorldSimulationEvent> applySimInput(sim::WorldSimulation& sim, const SimInput& input);

// Canonical, order-stable fingerprint of simulation state and content using 64-bit FNV-1a.
struct StateHasher {
    static std::string canonicalState(const sim::WorldSimulation& sim);
    static std::string hash(const sim::WorldSimulation& sim);
    static std::string contentFingerprint(const sim::WorldSimulation& sim);
    static std::string fnv1a64(std::string_view text);
};

// Wraps a simulation, applying and recording every input.
class InputRecorder {
public:
    InputRecorder(sim::WorldSimulation& sim, int64_t seed, int checkpointEveryTicks = 20);

    sim::WorldSimulation& sim;

    void markGap(std::string_view reason);
    std::vector<sim::WorldSimulationEvent> apply(const SimInput& input);
    ReplayLog finish() const;

private:
    int64_t seed_;
    int checkpointEveryTicks_;
    std::vector<SimInput> inputs_;
    std::vector<ReplayCheckpoint> checkpoints_;
    std::string contentFingerprint_;
    std::vector<std::string> gaps_;
    std::set<std::string> gapSet_;

    int64_t startEpochTicks_;
    std::map<std::string, bool> startSwitches_;
    std::map<std::string, int> startVariables_;
    std::map<std::string, std::string> startStringVariables_;
    int64_t startScheduleCursor_;
    std::map<std::string, int64_t> startScheduleLastFired_;
    std::map<std::string, game::ScheduledOneShot> startScheduleOneShots_;
    std::vector<entity::WorldObject> startWorldObjects_;
};

struct ReplayDivergence {
    int64_t tick = 0;
    std::string expected;
    std::string actual;
};

struct ReplayResult {
    int64_t finalTick = 0;
    std::string finalHash;
    bool contentMatches = true;
    std::vector<ReplayDivergence> divergences;

    bool ok() const noexcept { return contentMatches && divergences.empty(); }
};

struct ReplayPlayer {
    static ReplayResult replay(sim::WorldSimulation& sim, const ReplayLog& log);
};

} // namespace morgana::domain::replay
