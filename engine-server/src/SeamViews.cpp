#include "morgana/server/SeamViews.hpp"

#include <algorithm>
#include <cstdlib>

namespace morgana::server {

using namespace morgana::domain;

SeamViews::SeamViews(const sim::WorldSimulation& simulation, PublicSnapshotFn toPublic)
    : sim_(simulation), toPublic_(std::move(toPublic)) {}

std::vector<protocol::NeighborMapEntities> SeamViews::compute(const entity::CharacterState& player) const {
    auto mapIt = sim_.maps.find(player.position.mapId);
    if (mapIt == sim_.maps.end()) return {};
    const auto& map = mapIt->second;
    if (sim_.layout.isPlaced(map.id)) {
        return computeInWorld(player, map);
    }

    const int x = player.position.tileX;
    const int y = player.position.tileY;
    std::vector<protocol::NeighborMapEntities> result;

    auto addNeighbor = [&](int neighborId, auto&& inRange) {
        if (neighborId <= 0) return;
        for (const auto& existing : result) {
            if (existing.mapId == neighborId) return;
        }
        auto nmIt = sim_.maps.find(neighborId);
        if (nmIt == sim_.maps.end()) return;
        const auto& nm = nmIt->second;

        protocol::NeighborMapEntities entry;
        entry.mapId = neighborId;

        if (auto it = sim_.mapNpcs.find(neighborId); it != sim_.mapNpcs.end()) {
            for (const auto& npc : it->second) {
                if (npc.isAlive() && inRange(npc.tileX, npc.tileY, nm.width, nm.height)) {
                    entry.npcs.push_back(npc);
                }
            }
            std::sort(entry.npcs.begin(), entry.npcs.end(), [](const auto& a, const auto& b) {
                return a.instanceId < b.instanceId;
            });
        }

        std::vector<const entity::CharacterState*> playersHere;
        for (const auto& [_, p] : sim_.players) {
            if (p.position.mapId == neighborId && inRange(p.position.tileX, p.position.tileY, nm.width, nm.height)) {
                playersHere.push_back(&p);
            }
        }
        std::sort(playersHere.begin(), playersHere.end(), [](const auto* a, const auto* b) {
            return a->id < b->id;
        });
        for (const auto* p : playersHere) entry.players.push_back(toPublic_(*p));

        if (auto it = sim_.mapGroundItems.find(neighborId); it != sim_.mapGroundItems.end()) {
            for (const auto& gi : it->second) {
                if (inRange(gi.tileX, gi.tileY, nm.width, nm.height)) entry.groundItems.push_back(gi);
            }
            std::sort(entry.groundItems.begin(), entry.groundItems.end(), [](const auto& a, const auto& b) {
                return a.instanceId < b.instanceId;
            });
        }

        if (auto it = sim_.mapResources.find(neighborId); it != sim_.mapResources.end()) {
            for (const auto& [_, r] : it->second) {
                if (inRange(r.tileX, r.tileY, nm.width, nm.height)) entry.resources.push_back(r);
            }
            std::sort(entry.resources.begin(), entry.resources.end(), [](const auto& a, const auto& b) {
                if (a.tileY != b.tileY) return a.tileY < b.tileY;
                return a.tileX < b.tileX;
            });
        }

        if (!entry.npcs.empty() || !entry.players.empty() || !entry.groundItems.empty() || !entry.resources.empty()) {
            result.push_back(std::move(entry));
        }
    };

    const auto& n = map.neighbors;
    if (map.width - 1 - x < kSeamTiles) {
        addNeighbor(n.eastMapId, [](int tx, int, int, int) { return tx < kSeamTiles; });
    }
    if (x < kSeamTiles) {
        addNeighbor(n.westMapId, [](int tx, int, int w, int) { return tx >= w - kSeamTiles; });
    }
    if (y < kSeamTiles) {
        addNeighbor(n.northMapId, [](int, int ty, int, int h) { return ty >= h - kSeamTiles; });
    }
    if (map.height - 1 - y < kSeamTiles) {
        addNeighbor(n.southMapId, [](int, int ty, int, int) { return ty < kSeamTiles; });
    }
    return result;
}

std::vector<protocol::NeighborMapEntities> SeamViews::computeInWorld(
    const entity::CharacterState& player,
    const map::MapDefinition& map
) const {
    const auto& layout = sim_.layout;
    const auto& def = sim_.game.definition();
    const int view = def.worldLayout.has_value()
        ? def.worldLayout->seamViewTiles
        : map::WorldLayoutDefinition::kDefaultSeamView;
    const auto here = layout.toWorld(map.id, player.position.tileX, player.position.tileY);
    if (!here.has_value()) return {};

    std::vector<protocol::NeighborMapEntities> result;
    for (const auto& [other, offset] : layout.around(map.id, view)) {
        if (!other) continue;
        const auto origin = layout.toWorld(other->id, 0, 0);
        if (!origin.has_value()) continue;
        auto near = [&](int tx, int ty) {
            return std::abs(origin->x + tx - here->x) <= view &&
                   std::abs(origin->y + ty - here->y) <= view;
        };

        protocol::NeighborMapEntities entry;
        entry.mapId = other->id;

        if (auto it = sim_.mapNpcs.find(other->id); it != sim_.mapNpcs.end()) {
            for (const auto& npc : it->second) {
                if (npc.isAlive() && near(npc.tileX, npc.tileY)) entry.npcs.push_back(npc);
            }
            std::sort(entry.npcs.begin(), entry.npcs.end(), [](const auto& a, const auto& b) {
                return a.instanceId < b.instanceId;
            });
        }

        std::vector<const entity::CharacterState*> playersHere;
        for (const auto& [_, p] : sim_.players) {
            if (p.position.mapId == other->id && near(p.position.tileX, p.position.tileY)) {
                playersHere.push_back(&p);
            }
        }
        std::sort(playersHere.begin(), playersHere.end(), [](const auto* a, const auto* b) {
            return a->id < b->id;
        });
        for (const auto* p : playersHere) entry.players.push_back(toPublic_(*p));

        if (auto it = sim_.mapGroundItems.find(other->id); it != sim_.mapGroundItems.end()) {
            for (const auto& gi : it->second) {
                if (near(gi.tileX, gi.tileY)) entry.groundItems.push_back(gi);
            }
            std::sort(entry.groundItems.begin(), entry.groundItems.end(), [](const auto& a, const auto& b) {
                return a.instanceId < b.instanceId;
            });
        }

        if (auto it = sim_.mapResources.find(other->id); it != sim_.mapResources.end()) {
            for (const auto& [_, r] : it->second) {
                if (near(r.tileX, r.tileY)) entry.resources.push_back(r);
            }
            std::sort(entry.resources.begin(), entry.resources.end(), [](const auto& a, const auto& b) {
                if (a.tileY != b.tileY) return a.tileY < b.tileY;
                return a.tileX < b.tileX;
            });
        }

        if (!entry.npcs.empty() || !entry.players.empty() || !entry.groundItems.empty() || !entry.resources.empty()) {
            result.push_back(std::move(entry));
        }
    }
    return result;
}

bool SeamViews::changed(const std::string& characterId, const std::vector<protocol::NeighborMapEntities>& views) {
    auto it = lastSent_.find(characterId);
    if (it != lastSent_.end()) {
        if (it->second == views) return false;
    } else if (views.empty()) {
        return false;
    }
    if (views.empty()) {
        lastSent_.erase(characterId);
    } else {
        lastSent_[characterId] = views;
    }
    return true;
}

void SeamViews::forget(const std::string& characterId) {
    lastSent_.erase(characterId);
}

} // namespace morgana::server
