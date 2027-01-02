#pragma once

#include "morgana/domain/entity/RuntimeEntities.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"
#include "morgana/protocol/ProtocolDtos.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace morgana::server {

// Exact port of server-app/.../SeamViews.kt.
class SeamViews {
public:
    static constexpr int kSeamTiles = 16;
    static constexpr int64_t kIntervalTicks = 2;

    using PublicSnapshotFn = std::function<protocol::PublicPlayerSnapshot(const domain::entity::CharacterState&)>;

    SeamViews(const domain::sim::WorldSimulation& simulation, PublicSnapshotFn toPublic);

    std::vector<protocol::NeighborMapEntities> compute(const domain::entity::CharacterState& player) const;
    bool changed(const std::string& characterId, const std::vector<protocol::NeighborMapEntities>& views);
    void forget(const std::string& characterId);

private:
    std::vector<protocol::NeighborMapEntities> computeInWorld(
        const domain::entity::CharacterState& player,
        const domain::map::MapDefinition& map
    ) const;

    const domain::sim::WorldSimulation& sim_;
    PublicSnapshotFn toPublic_;
    std::map<std::string, std::vector<protocol::NeighborMapEntities>> lastSent_;
};

} // namespace morgana::server
