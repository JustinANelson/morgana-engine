#include "morgana/domain/replay/ReplayDiff.hpp"

#include "morgana/domain/replay/ReplayEngine.hpp"

#include <algorithm>
#include <map>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace morgana::domain::replay {

namespace {

void seedSimulation(sim::WorldSimulation& sim, const ReplayLog& log) {
    sim.worldEpochTicks = log.startingEpochTicks;
    for (const auto& [k, v] : log.startingWorldSwitches) sim.worldSwitches[k] = v;
    for (const auto& [k, v] : log.startingWorldVariables) sim.worldVariables[k] = v;
    for (const auto& [k, v] : log.startingWorldStringVariables) sim.worldStringVariables[k] = v;
    sim.scheduleCursorMillis = log.startingScheduleCursorMillis;
    for (const auto& [k, v] : log.startingScheduleLastFired) sim.scheduleLastFired[k] = v;
    for (const auto& [k, v] : log.startingScheduleOneShots) sim.scheduleOneShots[k] = v;
    sim.loadWorldObjects(log.startingWorldObjects);
}

std::pair<std::vector<std::string>, std::map<std::string, std::string>> parseSections(std::string_view canonical) {
    std::vector<std::string> order;
    std::map<std::string, std::string> out;
    size_t start = 0;
    while (start <= canonical.size()) {
        size_t nl = canonical.find('\n', start);
        if (nl == std::string_view::npos) nl = canonical.size();
        const std::string_view line = canonical.substr(start, nl - start);
        if (!line.empty()) {
            const size_t eq = line.find('=');
            if (eq != std::string_view::npos && eq > 0) {
                std::string k(line.substr(0, eq));
                std::string v(line.substr(eq + 1));
                if (!out.contains(k)) order.push_back(k);
                out[std::move(k)] = std::move(v);
            }
        }
        if (nl == canonical.size()) break;
        start = nl + 1;
    }
    return {std::move(order), std::move(out)};
}

} // namespace

std::vector<ReplayFieldDiff> ReplayDiff::diffCanonicalStates(
    std::string_view expectedCanonical,
    std::string_view actualCanonical
) {
    auto [leftOrder, left] = parseSections(expectedCanonical);
    auto [rightOrder, right] = parseSections(actualCanonical);
    std::vector<std::string> keys = leftOrder;
    for (const auto& k : rightOrder) {
        if (!left.contains(k)) keys.push_back(k);
    }
    std::vector<ReplayFieldDiff> diffs;
    for (const auto& k : keys) {
        const auto lit = left.find(k);
        const auto rit = right.find(k);
        const std::string l = lit != left.end() ? lit->second : "<missing>";
        const std::string r = rit != right.end() ? rit->second : "<missing>";
        if (l != r) diffs.push_back(ReplayFieldDiff{k, l, r});
    }
    return diffs;
}

ReplayDiffReport ReplayDiff::compare(
    sim::WorldSimulation& simA,
    sim::WorldSimulation& simB,
    const ReplayLog& log
) {
    if (log.formatVersion != ReplayLog::kFormatVersion) {
        throw std::invalid_argument("Unsupported replay format " + std::to_string(log.formatVersion));
    }
    seedSimulation(simA, log);
    seedSimulation(simB, log);
    const bool contentMatches = StateHasher::contentFingerprint(simA) == StateHasher::contentFingerprint(simB);
    for (const auto& input : log.inputs) {
        (void)applySimInput(simA, input);
        (void)applySimInput(simB, input);
        const std::string hA = StateHasher::hash(simA);
        const std::string hB = StateHasher::hash(simB);
        if (hA != hB) {
            return ReplayDiffReport{
                false, contentMatches, simA.currentTick, std::string(input.typeName()),
                hA, hB, diffCanonicalStates(StateHasher::canonicalState(simA), StateHasher::canonicalState(simB))
            };
        }
    }
    return ReplayDiffReport{
        contentMatches, contentMatches, std::nullopt, std::nullopt,
        StateHasher::hash(simA), StateHasher::hash(simB), {}
    };
}

ReplayDiffReport ReplayDiff::compareLogs(
    const ReplayLog& logA,
    const ReplayLog& logB,
    const std::function<sim::WorldSimulation()>& simFactory
) {
    auto simA = simFactory();
    auto simB = simFactory();
    seedSimulation(simA, logA);
    seedSimulation(simB, logB);
    const bool contentMatches = logA.contentFingerprint == logB.contentFingerprint;
    const size_t steps = std::max(logA.inputs.size(), logB.inputs.size());
    for (size_t i = 0; i < steps; ++i) {
        const SimInput* inA = i < logA.inputs.size() ? &logA.inputs[i] : nullptr;
        const SimInput* inB = i < logB.inputs.size() ? &logB.inputs[i] : nullptr;
        if (inA) (void)applySimInput(simA, *inA);
        if (inB) (void)applySimInput(simB, *inB);
        const std::string hA = StateHasher::hash(simA);
        const std::string hB = StateHasher::hash(simB);
        const bool sameInput = (inA == nullptr && inB == nullptr) || (inA != nullptr && inB != nullptr && *inA == *inB);
        if (hA != hB || !sameInput) {
            std::string desc = "A=" + std::string(inA ? inA->typeName() : "<eof>") +
                               " | B=" + std::string(inB ? inB->typeName() : "<eof>");
            return ReplayDiffReport{
                false, contentMatches, simA.currentTick, std::move(desc),
                hA, hB, diffCanonicalStates(StateHasher::canonicalState(simA), StateHasher::canonicalState(simB))
            };
        }
    }
    return ReplayDiffReport{
        contentMatches && logA.finalHash == logB.finalHash,
        contentMatches, std::nullopt, std::nullopt,
        logA.finalHash, logB.finalHash, {}
    };
}

ReplayDiffReport ReplayDiff::verifyAgainstCheckpoints(
    const std::function<sim::WorldSimulation()>& simFactory,
    const ReplayLog& log
) {
    auto sim = simFactory();
    seedSimulation(sim, log);
    const bool contentMatches = log.contentFingerprint.empty() ||
                                log.contentFingerprint == StateHasher::contentFingerprint(sim);
    std::map<int64_t, std::string> expected;
    for (const auto& cp : log.checkpoints) expected[cp.tick] = cp.hash;
    std::string lastInput;
    for (const auto& input : log.inputs) {
        lastInput = input.typeName();
        (void)applySimInput(sim, input);
        if (std::holds_alternative<input::Tick>(input.data)) {
            auto eit = expected.find(sim.currentTick);
            if (eit != expected.end()) {
                const std::string actual = StateHasher::hash(sim);
                if (actual != eit->second) {
                    auto [order, sections] = parseSections(StateHasher::canonicalState(sim));
                    std::vector<ReplayFieldDiff> snapshot;
                    snapshot.reserve(order.size());
                    for (const auto& k : order) {
                        snapshot.push_back(ReplayFieldDiff{k, "<checkpoint:" + eit->second + ">", sections[k]});
                    }
                    return ReplayDiffReport{
                        false, contentMatches, sim.currentTick, lastInput,
                        eit->second, actual, std::move(snapshot)
                    };
                }
            }
        }
    }
    const std::string finalHash = StateHasher::hash(sim);
    if (sim.currentTick != log.finalTick || finalHash != log.finalHash) {
        auto [order, sections] = parseSections(StateHasher::canonicalState(sim));
        std::vector<ReplayFieldDiff> snapshot;
        snapshot.reserve(order.size());
        for (const auto& k : order) {
            snapshot.push_back(ReplayFieldDiff{k, "<final:" + log.finalHash + ">", sections[k]});
        }
        return ReplayDiffReport{
            false, contentMatches, sim.currentTick,
            lastInput.empty() ? std::nullopt : std::optional<std::string>(lastInput),
            log.finalHash, finalHash, std::move(snapshot)
        };
    }
    return ReplayDiffReport{
        contentMatches, contentMatches, std::nullopt, std::nullopt,
        log.finalHash, finalHash, {}
    };
}

} // namespace morgana::domain::replay
