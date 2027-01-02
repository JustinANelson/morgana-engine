#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/game/GameSchedule.hpp"

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <tuple>

namespace morgana::persistence {

// Exact port of server-persistence/.../ServerState.kt.
struct ServerState {
    static constexpr int kCurrentSchemaVersion = 1;
    static constexpr const char* kFileName = "server-state.json";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.persistence.ServerState"; }

    int schemaVersion = kCurrentSchemaVersion;
    int64_t worldEpochTicks = 0;
    std::map<std::string, bool> worldSwitches;
    std::map<std::string, int> worldVariables;
    std::map<std::string, std::string> worldStringVariables;
    int64_t scheduleCursorMillis = 0;
    std::map<std::string, int64_t> scheduleLastFired;
    std::map<std::string, domain::game::ScheduledOneShot> scheduleOneShots;

    bool operator==(const ServerState&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("schemaVersion", &ServerState::schemaVersion),
            domain::schema::field("worldEpochTicks", &ServerState::worldEpochTicks),
            domain::schema::field("worldSwitches", &ServerState::worldSwitches),
            domain::schema::field("worldVariables", &ServerState::worldVariables),
            domain::schema::field("worldStringVariables", &ServerState::worldStringVariables),
            domain::schema::field("scheduleCursorMillis", &ServerState::scheduleCursorMillis),
            domain::schema::field("scheduleLastFired", &ServerState::scheduleLastFired),
            domain::schema::field("scheduleOneShots", &ServerState::scheduleOneShots)
        );
    }

    static ServerState load(const std::filesystem::path& rootDir);
    static void save(const std::filesystem::path& rootDir, const ServerState& state);
};

} // namespace morgana::persistence
