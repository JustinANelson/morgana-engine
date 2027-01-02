#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace morgana::domain::systems {

namespace {

std::string lowerCopy(std::string_view s) {
    std::string out(s);
    for (auto& ch : out) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return out;
}

const game::TurnRulesDefinition* turnRules(const sim::WorldSimulation& sim) {
    const auto& t = sim.game.definition().turns;
    return (t.has_value() && t->enabled && !t->phases.empty()) ? &(*t) : nullptr;
}

class TurnSystemImpl final
    : public sim::TickParticipant,
      public sim::ActionGate,
      public sim::ChatCommandHandler,
      public sim::GameSystem {
public:
    std::string_view key() const noexcept override {
        return sim::optionalModuleKey(sim::OptionalModule::TURN_ENGINE);
    }
    sim::TickStage stage() const noexcept override { return sim::TickStage::AFTER_NPCS; }

    bool blocks(sim::WorldSimulation& sim, std::string_view characterId, sim::PlayerActivity activity) override {
        if (activity != sim::PlayerActivity::MOVE &&
            activity != sim::PlayerActivity::ATTACK &&
            activity != sim::PlayerActivity::CAST) {
            return false;
        }
        const auto* r = turnRules(sim);
        if (!r || !r->blockActionsOffTurn) return false;
        auto pit = sim.players.find(std::string(characterId));
        if (pit == sim.players.end()) return false;
        auto sit = sim.turnStates.find(pit->second.position.mapId);
        if (sit == sim.turnStates.end()) return false;
        const auto& state = sit->second;
        if (!state.activeParticipantId.empty()) {
            return state.activeParticipantId != characterId;
        }
        return state.phase != r->phases.front();
    }

    void onTick(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) override {
        if (sim.turnStates.empty()) return;
        const auto* r = turnRules(sim);
        if (!r) return;
        std::vector<int> mapIds;
        mapIds.reserve(sim.turnStates.size());
        for (const auto& [mid, _] : sim.turnStates) mapIds.push_back(mid);
        for (const int mapId : mapIds) {
            auto sit = sim.turnStates.find(mapId);
            if (sit == sim.turnStates.end()) continue;
            if (sit->second.ticksRemaining > 0) {
                sit->second.ticksRemaining -= 1;
                if (sit->second.ticksRemaining <= 0 && r->autoAdvance) {
                    (void)turnAdvance(sim, mapId, &out);
                }
            }
        }
    }

    bool handle(
        sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        const std::vector<std::string>& parts,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        if (parts.empty()) return false;
        const std::string cmd = lowerCopy(parts[0]);
        if (cmd != "turn" && cmd != "endturn") return false;
        if (!sim.systemOn(key())) return false;
        const auto* r = turnRules(sim);
        if (!r) {
            out.push_back(sim.tellPlayer(player, "Turns are not enabled in this game.", "WARNING"));
            return true;
        }
        const int mapId = player.position.mapId;
        auto sit = sim.turnStates.find(mapId);
        if (cmd == "turn") {
            if (sit == sim.turnStates.end()) {
                out.push_back(sim.tellPlayer(player, "No active turn sequence on this map."));
            } else {
                const auto& st = sit->second;
                const std::string& who = st.activeParticipantId.empty() ? st.phase : st.activeParticipantId;
                const int secs = (st.ticksRemaining + 19) / 20;
                out.push_back(sim.tellPlayer(
                    player,
                    "Round " + std::to_string(st.round) + " | Phase: " + st.phase +
                        " | Active: " + who + " (" + std::to_string(secs) + "s)"
                ));
            }
            return true;
        }
        if (sit == sim.turnStates.end()) {
            out.push_back(sim.tellPlayer(player, "No active turn sequence on this map.", "WARNING"));
            return true;
        }
        const auto& st = sit->second;
        const bool allowed = !st.activeParticipantId.empty()
            ? (st.activeParticipantId == player.id)
            : (st.phase == r->phases.front());
        if (!allowed) {
            out.push_back(sim.tellPlayer(player, "It is not your turn.", "WARNING"));
            return true;
        }
        (void)turnAdvance(sim, mapId, &out);
        return true;
    }
};

} // namespace

std::shared_ptr<sim::SystemObject> makeTurnSystem() {
    static auto inst = std::make_shared<TurnSystemImpl>();
    return inst;
}

std::optional<game::TurnState> turnStart(
    sim::WorldSimulation& sim,
    int mapId,
    const std::vector<std::string>& participants,
    std::string_view startPhase,
    std::vector<sim::WorldSimulationEvent>* out
) {
    if (!sim.systemOn(sim::optionalModuleKey(sim::OptionalModule::TURN_ENGINE))) return std::nullopt;
    const auto* r = turnRules(sim);
    if (!r) return std::nullopt;
    std::vector<std::string> clean;
    for (const auto& p : participants) {
        bool blank = true;
        for (char c : p) {
            if (!std::isspace(static_cast<unsigned char>(c))) { blank = false; break; }
        }
        if (blank) continue;
        if (std::find(clean.begin(), clean.end(), p) == clean.end()) clean.push_back(p);
    }
    int pIdx = 0;
    if (!startPhase.empty()) {
        auto it = std::find(r->phases.begin(), r->phases.end(), std::string(startPhase));
        if (it != r->phases.end()) pIdx = static_cast<int>(std::distance(r->phases.begin(), it));
    }
    game::TurnState state;
    state.mapId = mapId;
    state.round = 1;
    state.phaseIndex = pIdx;
    state.phase = r->phases[static_cast<size_t>(pIdx)];
    state.activeParticipantId = clean.empty() ? std::string{} : clean.front();
    state.participants = std::move(clean);
    state.ticksRemaining = std::max(10, r->turnDurationTicks);
    sim.turnStates[mapId] = state;
    if (out) out->push_back(sim::ev::TurnStateChanged{mapId, state});
    return state;
}

std::optional<game::TurnState> turnAdvance(
    sim::WorldSimulation& sim,
    int mapId,
    std::vector<sim::WorldSimulationEvent>* out
) {
    if (!sim.systemOn(sim::optionalModuleKey(sim::OptionalModule::TURN_ENGINE))) return std::nullopt;
    const auto* r = turnRules(sim);
    if (!r) return std::nullopt;
    auto sit = sim.turnStates.find(mapId);
    if (sit == sim.turnStates.end()) return std::nullopt;
    const auto cur = sit->second;
    int nextRound = cur.round;
    int nextPhaseIdx = cur.phaseIndex;
    std::string nextActive = cur.activeParticipantId;
    const int phaseCount = static_cast<int>(r->phases.size());

    if (!cur.participants.empty()) {
        auto it = std::find(cur.participants.begin(), cur.participants.end(), cur.activeParticipantId);
        if (it != cur.participants.end() && (it + 1) != cur.participants.end()) {
            nextActive = *(it + 1);
        } else {
            nextActive = cur.participants.front();
            nextPhaseIdx = (cur.phaseIndex + 1) % phaseCount;
            if (nextPhaseIdx == 0) nextRound += 1;
        }
    } else {
        nextActive.clear();
        nextPhaseIdx = (cur.phaseIndex + 1) % phaseCount;
        if (nextPhaseIdx == 0) nextRound += 1;
    }
    game::TurnState next = cur;
    next.round = nextRound;
    next.phaseIndex = nextPhaseIdx;
    next.phase = r->phases[static_cast<size_t>(nextPhaseIdx)];
    next.activeParticipantId = std::move(nextActive);
    next.ticksRemaining = std::max(10, r->turnDurationTicks);
    sim.turnStates[mapId] = next;
    if (out) out->push_back(sim::ev::TurnStateChanged{mapId, next});
    return next;
}

bool turnEnd(
    sim::WorldSimulation& sim,
    int mapId,
    std::vector<sim::WorldSimulationEvent>* out
) {
    auto sit = sim.turnStates.find(mapId);
    if (sit == sim.turnStates.end()) return false;
    const int removedMapId = sit->second.mapId;
    sim.turnStates.erase(sit);
    if (out) out->push_back(sim::ev::TurnStateChanged{removedMapId, std::nullopt});
    return true;
}

} // namespace morgana::domain::systems
