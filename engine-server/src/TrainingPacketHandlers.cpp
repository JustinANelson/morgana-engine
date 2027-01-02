#include "morgana/server/TrainingPacketHandlers.hpp"
#include "morgana/domain/sim/MasteryPhysicsSwarmOps.hpp"

#include <cctype>
#include <variant>

namespace morgana::server {

namespace {

std::string toUpper(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

} // namespace

std::optional<std::vector<domain::sim::WorldSimulationEvent>> TrainingPacketHandlers::handle(
    domain::sim::WorldSimulation& sim,
    const std::string& charId,
    const protocol::ClientPacket& packet
) {
    namespace cp = protocol::client_pkt;
    using namespace domain::sim;
    if (const auto* p = std::get_if<cp::SetTrainingFocus>(&packet)) {
        return setTrainingFocus(sim, charId, p->focusKind, p->focusId);
    }
    if (const auto* p = std::get_if<cp::FuelOfflineTraining>(&packet)) {
        return fuelOfflineTraining(sim, charId, p->slotIndex, p->amount);
    }
    if (std::holds_alternative<cp::ClearOfflineTrainingFuel>(packet)) {
        return clearOfflineTrainingFuel(sim, charId);
    }
    if (const auto* p = std::get_if<cp::ToggleAfkTraining>(&packet)) {
        return toggleAfkTraining(sim, charId, p->active);
    }
    if (const auto* p = std::get_if<cp::LifeskillAction>(&packet)) {
        const std::string act = toUpper(p->action);
        if (act == "UNLOCK_JOURNEYMAN") return unlockLifeskillBranch(sim, charId, p->branchId);
        if (act == "PROMOTE_GRANDMASTER") return promoteLifeskillGrandmaster(sim, charId, p->branchId);
        if (act == "STEP_DOWN") return stepDownLifeskillBranch(sim, charId, p->branchId);
        return std::vector<WorldSimulationEvent>{};
    }
    return std::nullopt;
}

protocol::server_pkt::OfflineTrainingReport TrainingPacketHandlers::toPacket(
    const domain::sim::ev::OfflineTrainingCompleted& ev
) {
    protocol::server_pkt::OfflineTrainingReport r;
    r.minutesTrained = ev.minutesTrained;
    r.focusKind = ev.focusKind;
    r.focusId = ev.focusId;
    r.focusName = ev.focusName;
    r.hitsAwarded = ev.hitsAwarded;
    r.startLevel = ev.startLevel;
    r.endLevel = ev.endLevel;
    r.remainingFuelSeconds = ev.remainingFuelSeconds;
    return r;
}

} // namespace morgana::server
