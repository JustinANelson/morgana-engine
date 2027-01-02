#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <ostream>
#include <string>
#include <vector>

namespace morgana::server::tools {

// Exact port of server-app/.../tools/ServerStressTool.kt.
enum class StressLayout { SPREAD, CLUMPED };
enum class StressWire { NONE, JSON, CBOR };

struct StressOptions {
    std::vector<int> counts = {25, 50, 100, 200, 400};
    int ticksPerStage = 400;
    StressLayout layout = StressLayout::SPREAD;
    bool aoi = false;
    bool sqlite = false;
    std::optional<std::filesystem::path> gameDir = std::nullopt;
    StressWire wire = StressWire::JSON;
    int maxVisiblePlayers = 0;
};

struct StressStageResult {
    int players = 0;
    double avgMs = 0.0;
    double p95Ms = 0.0;
    double maxMs = 0.0;
    int overBudgetTicks = 0;
    int64_t outboundPerTick = 0;
    int64_t bytesPerPlayerSecond = 0;

    std::string status() const {
        if (avgMs >= 50.0) return "OVER";
        if (avgMs >= 25.0 || p95Ms >= 50.0) return "WARN";
        return "OK";
    }
};

StressOptions parseStressArgs(const std::vector<std::string>& args);
StressStageResult runStressStage(int playerCount, const StressOptions& options, const std::filesystem::path& tempRoot);
std::string stressCapacityLine(const std::vector<StressStageResult>& results);
int runStressCli(const std::vector<std::string>& args, std::ostream& out);

} // namespace morgana::server::tools
