#include "morgana/domain/systems/BuiltInSystems.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace morgana::domain::systems {

std::vector<sim::WorldSimulationEvent> initiateTradeImpl(
    sim::WorldSimulation& sim, std::string_view initiatorId, std::string_view partnerId
) {
    const std::string i1(initiatorId), i2(partnerId);
    auto p1It = sim.players.find(i1);
    auto p2It = sim.players.find(i2);
    if (p1It == sim.players.end() || p2It == sim.players.end()) return {};
    const auto& p1 = p1It->second;
    const auto& p2 = p2It->second;
    if (p1.position.mapId != p2.position.mapId && !sim.tileDistanceAcross(p1, p2).has_value()) return {};
    if (p1.isGhost || p2.isGhost || sim.actionBlocked(i1, sim::PlayerActivity::TRADE) || sim.actionBlocked(i2, sim::PlayerActivity::TRADE)) {
        return {};
    }
    entity::TradeSessionState session;
    session.sessionId = sim.nextId("trade");
    session.initiatorId = i1;
    session.partnerId = i2;
    sim.tradeSessions[session.sessionId] = session;
    return {sim::ev::TradeUpdated{{i1, i2}, session}};
}

std::vector<sim::WorldSimulationEvent> addTradeOfferItemImpl(
    sim::WorldSimulation& sim, std::string_view characterId, int inventorySlotIndex, int amount
) {
    const std::string cid(characterId);
    entity::TradeSessionState* session = nullptr;
    for (auto& [_, s] : sim.tradeSessions) {
        if (s.initiatorId == cid || s.partnerId == cid) { session = &s; break; }
    }
    if (!session || (session->initiatorLocked && session->partnerLocked)) return {};
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return {};
    auto& player = pit->second;
    const auto stackOpt = player.inventory.getSlot(inventorySlotIndex);
    if (!stackOpt.has_value()) return {};
    auto iit = sim.items.find(stackOpt->itemId);
    if (iit == sim.items.end() || iit->second.boundOnPickup) return {};

    const int actualQty = std::clamp(amount, 1, stackOpt->amount);
    auto rem = player.inventory.removeFromSlot(inventorySlotIndex, actualQty);
    if (!rem.has_value()) return {};
    player.inventory = std::move(rem->first);
    if (session->initiatorId == cid) session->initiatorOffer.push_back(rem->second);
    else session->partnerOffer.push_back(rem->second);
    session->initiatorLocked = false;
    session->partnerLocked = false;
    session->initiatorConfirmed = false;
    session->partnerConfirmed = false;
    return {
        sim::ev::CharacterUpdated{player},
        sim::ev::TradeUpdated{{session->initiatorId, session->partnerId}, *session}
    };
}

std::vector<sim::WorldSimulationEvent> lockAndConfirmTradeImpl(
    sim::WorldSimulation& sim, std::string_view characterId, bool confirmStage
) {
    const std::string cid(characterId);
    std::string sessionKey;
    for (const auto& [k, s] : sim.tradeSessions) {
        if (s.initiatorId == cid || s.partnerId == cid) { sessionKey = k; break; }
    }
    if (sessionKey.empty()) return {};
    auto& session = sim.tradeSessions.at(sessionKey);
    const bool bothLocked = session.initiatorLocked && session.partnerLocked;
    if (session.initiatorId == cid) {
        session.initiatorLocked = true;
        session.initiatorConfirmed = bothLocked ? confirmStage : false;
    } else {
        session.partnerLocked = true;
        session.partnerConfirmed = bothLocked ? confirmStage : false;
    }

    std::vector<sim::WorldSimulationEvent> out;
    const std::vector<std::string> ids = {session.initiatorId, session.partnerId};
    if (session.initiatorConfirmed && session.partnerConfirmed) {
        auto p1It = sim.players.find(session.initiatorId);
        auto p2It = sim.players.find(session.partnerId);
        if (p1It != sim.players.end() && p2It != sim.players.end()) {
            for (const auto& st : session.partnerOffer) {
                auto iit = sim.items.find(st.itemId);
                if (iit != sim.items.end()) p1It->second.inventory = p1It->second.inventory.addStack(iit->second, st).updatedInventory;
            }
            for (const auto& st : session.initiatorOffer) {
                auto iit = sim.items.find(st.itemId);
                if (iit != sim.items.end()) p2It->second.inventory = p2It->second.inventory.addStack(iit->second, st).updatedInventory;
            }
            out.push_back(sim::ev::CharacterUpdated{p1It->second});
            out.push_back(sim::ev::CharacterUpdated{p2It->second});
        }
        sim.tradeSessions.erase(sessionKey);
        out.push_back(sim::ev::TradeUpdated{ids, std::nullopt});
    } else {
        out.push_back(sim::ev::TradeUpdated{ids, session});
    }
    return out;
}

} // namespace morgana::domain::systems
