#pragma once

#include "morgana/domain/sim/WorldEvents.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"
#include "morgana/protocol/ClientPackets.hpp"
#include "morgana/protocol/ServerPackets.hpp"

#include <optional>
#include <string>
#include <vector>

namespace morgana::server {

// Exact port of server-app/.../TrainingPacketHandlers.kt.
struct TrainingPacketHandlers {
    static std::optional<std::vector<domain::sim::WorldSimulationEvent>> handle(
        domain::sim::WorldSimulation& sim,
        const std::string& charId,
        const protocol::ClientPacket& packet
    );

    static protocol::server_pkt::OfflineTrainingReport toPacket(
        const domain::sim::ev::OfflineTrainingCompleted& ev
    );
};

} // namespace morgana::server
