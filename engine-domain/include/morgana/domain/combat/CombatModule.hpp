#pragma once

#include "morgana/domain/sim/WorldEvents.hpp"

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::domain::sim {
class WorldSimulation;
}

namespace morgana::domain::combat {

struct CombatActionResult {
    bool handled = false;
    std::vector<sim::WorldSimulationEvent> events;
};

class CombatModule {
public:
    static constexpr std::string_view kDefaultId = "realtime";

    virtual ~CombatModule() = default;
    virtual std::string_view id() const noexcept = 0;

    virtual void tickProjectiles(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) = 0;
    virtual void tickPlayers(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) = 0;
    virtual std::vector<sim::WorldSimulationEvent> onPlayerAttack(sim::WorldSimulation& sim, std::string_view characterId) = 0;
    virtual std::vector<sim::WorldSimulationEvent> onPlayerCastSpell(
        sim::WorldSimulation& sim,
        std::string_view characterId,
        int spellId,
        std::optional<std::string_view> targetEntityId,
        int targetTileX,
        int targetTileY
    ) = 0;
    virtual CombatActionResult handleAction(
        sim::WorldSimulation& /*sim*/,
        std::string_view /*characterId*/,
        std::string_view /*actionId*/,
        const std::map<std::string, std::string>& /*params*/
    ) { return CombatActionResult{false, {}}; }

    static bool isCombatEnabled(std::string_view moduleId) noexcept;
};

std::unique_ptr<CombatModule> makeDefaultCombatModule(std::string_view moduleId);

} // namespace morgana::domain::combat
