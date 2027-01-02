#include "morgana/domain/combat/CombatModule.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"

#include <cctype>
#include <stdexcept>
#include <string>

namespace morgana::domain::combat {

namespace {

std::string toLowerAscii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) out.push_back(static_cast<char>(std::tolower(c)));
    return out;
}

class NoOpCombatModule final : public CombatModule {
public:
    explicit NoOpCombatModule(std::string id = "noop") : id_(std::move(id)) {}
    std::string_view id() const noexcept override { return id_; }
    void tickProjectiles(sim::WorldSimulation&, std::vector<sim::WorldSimulationEvent>&) override {}
    void tickPlayers(sim::WorldSimulation&, std::vector<sim::WorldSimulationEvent>&) override {}
    std::vector<sim::WorldSimulationEvent> onPlayerAttack(sim::WorldSimulation&, std::string_view) override { return {}; }
    std::vector<sim::WorldSimulationEvent> onPlayerCastSpell(
        sim::WorldSimulation&, std::string_view, int, std::optional<std::string_view>, int, int
    ) override { return {}; }
private:
    std::string id_;
};

} // namespace

bool CombatModule::isCombatEnabled(std::string_view moduleId) noexcept {
    const std::string low = toLowerAscii(moduleId);
    return low != "noop" && low != "none";
}

std::unique_ptr<CombatModule> makeDefaultCombatModule(std::string_view moduleId) {
    const std::string low = toLowerAscii(moduleId);
    if (low == "noop" || low == "none") {
        return std::make_unique<NoOpCombatModule>(low);
    }
    if (low == "realtime" || low == "morgana_classic" || low == "classic" ||
        low == "lua_combat" || low == "lua" || low == "action" || low == "action_combat") {
        // Slice 8C replaces this stub with RealtimeCombatModule / LuaCombatModule / ActionCombatModule.
        return std::make_unique<NoOpCombatModule>(low);
    }
    throw std::invalid_argument("Unknown combat module '" + std::string(moduleId) + "'");
}

} // namespace morgana::domain::combat
