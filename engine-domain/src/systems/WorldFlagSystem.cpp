#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/sim/OptionalModules.hpp"

#include <string>
#include <vector>

namespace morgana::domain::systems {

namespace {

map::MapCell lockedLook(const map::MapCell& cell, const game::WorldFlagArea& area) {
    std::map<map::MapLayer, map::TilePlacement> layers;
    for (const auto& [layer, placement] : cell.layers) {
        const bool hideLayer = std::find(area.hideLayers.begin(), area.hideLayers.end(), layer) != area.hideLayers.end();
        const bool hideTs = std::find(area.hideTilesets.begin(), area.hideTilesets.end(), placement.tilesetId) != area.hideTilesets.end();
        if (!hideLayer && !hideTs) layers[layer] = placement;
    }
    if (area.cover.has_value()) {
        layers[area.cover->layer] = map::TilePlacement{area.cover->tilesetId, area.cover->srcTileX, area.cover->srcTileY};
    }
    if (area.blocked) return map::MapCell{std::move(layers), map::tile_attr::Blocked{}, {}};
    auto out = cell;
    out.layers = std::move(layers);
    return out;
}

bool isLocked(const sim::WorldSimulation& sim, const game::WorldFlagArea& area) {
    return worldFlagIsSet(sim, area.flag) == area.lockedWhenSet;
}

void applyFlags(sim::WorldSimulation& sim, const game::WorldFlagsDefinition& r, std::vector<sim::WorldSimulationEvent>& out) {
    for (const auto& area : r.areas) {
        auto mit = sim.maps.find(area.mapId);
        if (mit == sim.maps.end()) continue;
        const bool locked = isLocked(sim, area);
        for (int ty = area.y; ty < area.y + area.height; ++ty) {
            for (int tx = area.x; tx < area.x + area.width; ++tx) {
                if (!mit->second.isInBounds(tx, ty)) continue;
                const auto authored = sim.authoredCell(area.mapId, tx, ty);
                if (!authored.has_value()) continue;
                const auto lockedCell = lockedLook(*authored, area);
                if (lockedCell == *authored) continue;
                const auto& curMap = sim.maps.at(area.mapId);
                const auto& current = curMap.cells[static_cast<size_t>(curMap.cellIndex(tx, ty))];
                if (locked) {
                    if (current != lockedCell) (void)sim.setTileCell(area.mapId, tx, ty, lockedCell, &out);
                } else if (current == lockedCell) {
                    (void)sim.restoreTile(area.mapId, tx, ty, &out);
                }
            }
        }
    }
}

class WorldFlagSystemImpl final : public sim::TickParticipant, public sim::GameSystem {
public:
    std::string_view key() const noexcept override { return sim::optionalModuleKey(sim::OptionalModule::WORLD_FLAGS); }
    sim::TickStage stage() const noexcept override { return sim::TickStage::AFTER_EVENTS; }

    void onTick(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) override {
        const auto& wf = sim.game.definition().worldFlags;
        if (!wf.has_value() || wf->flags.empty()) return;
        applyFlags(sim, *wf, out);
    }
};

} // namespace

bool worldFlagIsSet(const sim::WorldSimulation& sim, std::string_view id) {
    auto it = sim.worldSwitches.find(std::string(id));
    return it != sim.worldSwitches.end() && it->second;
}

std::optional<bool> worldFlagState(const sim::WorldSimulation& sim, std::string_view id) {
    const auto& wf = sim.game.definition().worldFlags;
    if (!wf.has_value() || !wf->flag(id)) return std::nullopt;
    return worldFlagIsSet(sim, id);
}

bool worldFlagSet(sim::WorldSimulation& sim, std::string_view id, bool on, std::vector<sim::WorldSimulationEvent>& out) {
    const auto& wf = sim.game.definition().worldFlags;
    if (!wf.has_value() || wf->flags.empty() || !wf->flag(id)) return false;
    if (worldFlagIsSet(sim, id) == on) return false;
    sim.worldSwitches[std::string(id)] = on;
    applyFlags(sim, *wf, out);
    return true;
}

std::shared_ptr<sim::SystemObject> makeWorldFlagSystem() {
    static auto inst = std::make_shared<WorldFlagSystemImpl>();
    return inst;
}

} // namespace morgana::domain::systems
