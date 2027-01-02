#pragma once

#include "morgana/domain/sim/WorldSimulation.hpp"

#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::domain::sim {

// ScriptEffects.cpp
std::vector<WorldSimulationEvent> applyScriptEffectImpl(WorldSimulation& sim, const script::ScriptEffect& effect);

// WorldSimulationScriptView.cpp
std::unique_ptr<script::ScriptWorldView> buildScriptWorldView(WorldSimulation& sim);
std::vector<WorldSimulationEvent> handleActionImpl(
    WorldSimulation& sim,
    std::string_view characterId,
    std::string_view actionId,
    const std::map<std::string, std::string>& params = {}
);
std::vector<WorldSimulationEvent> scriptWindowActionImpl(
    WorldSimulation& sim,
    std::string_view characterId,
    std::string_view hook,
    std::string_view window,
    std::string_view button,
    const std::map<std::string, std::string>& values = {}
);

// Installs all Slice 8C2 delegates on sim.
void wireInventoryEventScriptDelegates(WorldSimulation& sim);

} // namespace morgana::domain::sim
